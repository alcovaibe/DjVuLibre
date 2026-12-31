// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise both bitmap representations and the encoder paths that depend on them.
#include "config.h"
#include "BSByteStream.h"
#include "DjVuPalette.h"
#include "GBitmap.h"
#include "GContainer.h"
#include "GPixmap.h"
#include "GRect.h"
#include "GScaler.h"
#include "IW44Image.h"
#include "JB2Image.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <type_traits>

namespace {
void require(bool ok, const char *why)
{
  if (!ok)
    G_THROW(why);
}

void bitmap_ownership()
{
  GP<GBitmap> bm = GBitmap::create();
  unsigned char *pixels = static_cast<unsigned char *>(::operator new(8));
  const unsigned char expected[] = {0, 1, 0, 1, 1, 0, 1, 0};
  std::memcpy(pixels, expected, sizeof(expected));
  bm->donate_data(pixels, 4, 2);
  unsigned int size = 0;
  const unsigned char *runs = bm->get_rle(size);
  require(runs && size, "compress donated pixels");
  unsigned char *copy = static_cast<unsigned char *>(::operator new(size));
  std::memcpy(copy, runs, size);
  bm->donate_rle(copy, size, 4, 2);
  bm->minborder(3);
  require(!std::memcmp((*bm)[0], expected, 4) &&
          !std::memcmp((*bm)[1], expected+4, 4), "restore donated runs and border");
  bm->init(*bm, GRect(1, 0, 2, 2), 3);
  require((*bm)[0][0] == 1 && (*bm)[1][1] == 1, "crop own pixel buffer");
}

void blits()
{
  GP<GBitmap> bits = GBitmap::create(13, 23, 3);
  for (int y = 0; y < 13; ++y)
    for (int x = 0; x < 23; ++x)
      (*bits)[y][x] = (x + 3 * y) % 8 < 4;
  GP<GBitmap> packed = GBitmap::create(*bits);
  packed->compress();
  const int offsets[][2] = {{0, 0}, {-7, -3}, {6, 3}, {-23, 1}, {40, 0}};
  for (int factor = 1; factor <= 4; ++factor)
    for (const auto &offset : offsets)
      {
        GP<GBitmap> raw = GBitmap::create(8, 10, 2);
        GP<GBitmap> rle = GBitmap::create(8, 10, 2);
        raw->blit(bits, offset[0], offset[1], factor);
        rle->blit(packed, offset[0], offset[1], factor);
        int expected[8][10] = {};
        for (int y = 0; y < 13; ++y)
          for (int x = 0; x < 23; ++x)
            {
              int u = x + offset[0], v = y + offset[1];
              if (u >= 0 && v >= 0 && u < 10 * factor && v < 8 * factor)
                expected[v / factor][u / factor] += (*bits)[y][x];
            }
        for (int y = 0; y < 8; ++y)
          for (int x = 0; x < 10; ++x)
            require((*raw)[y][x] == expected[y][x] && (*rle)[y][x] == expected[y][x],
                    "clipped bitmap and RLE accumulation");
      }
}

void resize_array()
{
  GArray<GUTF8String> a(-2, 2);
  a[-1] = "negative";
  a[1] = "positive";
  a.resize(-17, 200);
  a.resize(-1, 1);
  a.resize(-4, 8);
  require(a.size() == 13 && a[-1] == "negative" && a[1] == "positive" &&
          !a[-2].length() && !a[8].length(), "array overlap and initialization");
  a.empty();
  require(a.size() == 0, "array destruction");
}

void nested_containers()
{
  typedef GMap<GUTF8String, GP<GBitmap> > Images;
  const GUTF8String name("mask");
  GP<GBitmap> mask = GBitmap::create(1, 1);
  Images images;
  images[name] = mask;
  GList<Images> pages;
  pages.append(images);
  images.empty();
  GList<Images> copy(pages);
  pages[pages.firstpos()].del(name);
  const Images &kept = copy[copy.firstpos()];
  GPosition pos = kept.contains(name);
  require(pos && kept.key(pos) == name && kept[pos] == mask && kept[name] == mask,
          "copied list owns independent map entries");
  require(mask->get_count() == 2, "map copy retains one bitmap reference");
  copy.empty();
  require(mask->get_count() == 1, "list destruction releases nested map");
  GPList<GBitmap> source, assigned;
  source.append(mask);
  assigned.append(GBitmap::create());
  assigned = source;
  source.empty();
  require(assigned.size() == 1 && assigned[assigned.firstpos()] == mask &&
          mask->get_count() == 2, "smart pointer list assignment");
}

template<class Map> void map_copies()
{
  const GUTF8String key("mask");
  GP<GBitmap> value = GBitmap::create(1, 1);
  Map source, assigned;
  source[key] = value;
  Map copy(source);
  assigned = copy;
  require(value->get_count() == 4, "each map copy holds one reference");
  GPosition original = source.firstpos();
  copy.del(original);
  require(original && copy.size() == 1, "foreign position cannot erase a copied entry");
  GPosition pos = copy;
  require(pos && copy.key(pos) == key && copy[pos] == value, "copied map iterator");
  copy.del(pos);
  source.empty();
  require(!pos && copy.isempty() && source.isempty() && value->get_count() == 2,
          "independent map ownership after erase and clear");
  const Map &view = assigned;
  require(view.contains(key) && view[key] == value, "assigned map retains its entry");
}

void map_buckets()
{
  // Keep the addressable methods on the public wrapper for legacy clients.
  typedef GMapTemplate<int,int,int> Map;
  static_assert(std::is_same<decltype(&Map::size), int (Map::*)() const>::value,
                "map size member pointer");
  static_assert(std::is_same<decltype(&Map::firstpos), GPosition (Map::*)() const>::value,
                "map iterator member pointer");
  static_assert(std::is_same<decltype(&Map::empty), void (Map::*)()>::value,
                "map clear member pointer");
  map_copies<GMap<GUTF8String, GP<GBitmap> > >();
  map_copies<GPMap<GUTF8String, GBitmap> >();
  GMap<int,int> map;
  // The initial 17 buckets and the first resize to 33 both collide.
  const int stride = 17 * 33;
  for (int i = 0; i < 20; ++i)
    {
      int &value = map[i * stride];
      require(value == 0, "new map entry is value initialized");
      value = i + 1;
    }
  GPosition middle = map.contains(5 * stride);
  require(middle && map[middle] == 6, "lookup after rehash");
  map.del(middle);
  map.del(19 * stride);
  require(!middle && !map.contains(5 * stride) && map.size() == 18,
          "remove collided entries by position and key");
  const GMap<int,int> &view = map;
  for (int i = 0; i < 19; ++i)
    if (i != 5)
      require(view[i * stride] == i + 1, "lookup through remaining hash chain");
#if GCONTAINER_BOUNDS_CHECK
  bool rejected = false;
  G_TRY { (void)view[5 * stride]; }
  G_CATCH(ex) { rejected = std::strstr(ex.get_cause(), "GContainer.cannot_add") != 0; }
  G_ENDCATCH;
  require(rejected && map.size() == 18, "missing const key cannot insert");
#endif
}

void sort_ranges()
{
  GTArray<int> values(-3, 70);
  values[-3] = 99;
  values[70] = -99;
  for (int i = 0; i < 72; ++i)
    values[i-2] = (71-i) % 9;
  values.sort(-2, 69);
  require(values[-3] == 99 && values[70] == -99, "sort range boundaries");
  for (int i = 0; i < 72; ++i)
    require(values[i-2] == i/8, "partition and insertion sort with equal keys");
  values.sort();
  require(values[-3] == -99 && values[70] == 99, "whole array sort");
}

void check_crop(const GPixmap &full, const GPixmap &part, const GRect &rect)
{
  require((int)part.columns() == rect.width() && (int)part.rows() == rect.height(),
          "scaled rectangle dimensions");
  for (int y = 0; y < rect.height(); ++y)
    for (int x = 0; x < rect.width(); ++x)
      require(part[y][x] == full[y+rect.ymin][x+rect.xmin], "scaled rectangle pixel");
}

void scale_regions()
{
  GP<GPixmap> src = GPixmap::create(13, 17);
  for (int y = 0; y < 13; ++y)
    {
      GPixel *row = (*src)[y];
      require(row && src->columns() == 17, "source row for scaling");
      for (int x = 0; x < 17; ++x)
        {
          row[x].r = 13*x;
          row[x].g = 17*y;
          row[x].b = 8*(x+y);
        }
    }
  GP<GPixmap> full = GPixmap::create(), part = GPixmap::create();
  // Partial source tiles and a crop starting inside a destination tile.
  const GRect down(1, 2, 12, 8), up(2, 1, 24, 19);
  full->downsample43(src);
  part->downsample43(src, &down);
  check_crop(*full, *part, down);
  full->upsample23(src);
  part->upsample23(src, &up);
  check_crop(*full, *part, up);

  const GRect input(0, 0, 17, 13), output(0, 0, 7, 5), tile(1, 2, 5, 3);
  GP<GPixmapScaler> scaler = GPixmapScaler::create(17, 13, 7, 5);
  scaler->scale(input, *src, output, *full);
  GRect needed;
  scaler->get_input_rect(tile, needed);
  GP<GPixmap> cropped = GPixmap::create(*src, needed);
  scaler->scale(needed, *cropped, tile, *part);
  check_crop(*full, *part, tile);

  GP<GBitmap> mask = GBitmap::create(3, 4);
  mask->set_grays(3);
  for (int y = 0; y < 3; ++y)
    for (int x = 0; x < 4; ++x)
      (*mask)[y][x] = x % 3;
  const GRect foreground(1, 3, 4, 3);
  GP<GPixmap> dst = GPixmap::create(3, 4, &GPixel::BLACK);
  dst->stencil(mask, src, 2, &foreground, 1.0, GPixel::WHITE);
  require((*dst)[0][0] == GPixel::BLACK && (*dst)[0][2] == (*src)[1][1] &&
          (*dst)[1][2] == (*src)[2][1] && (*dst)[0][1].r == 7,
          "transparent, opaque and half-tone stencil samples");
}

void palette()
{
  GP<DjVuPalette> pal = DjVuPalette::create();
  pal->histogram_clear();
  pal->histogram_add(GPixel::RED, 3);
  pal->histogram_add(GPixel::BLUE, 1);
  int dominant = pal->compute_palette(4, 255);
  GPixel color;
  pal->index_to_color(dominant, color);
  require(pal->size() == 1 && color.r == 191 && color.b == 63 && !color.g,
          "weighted representative when splitting stops");
  dominant = pal->compute_palette(2);
  pal->index_to_color(dominant, color);
  require(pal->size() == 2 && color == GPixel::RED, "dominant color after splitting");
}

void dictionary()
{
  GP<JB2Dict> dict = JB2Dict::create();
  dict->comment = "direct and refined";
  JB2Shape shape = {};
  shape.bits = GBitmap::create(12, 16, 5);
  for (int y = 1; y < 9; ++y)
    for (int x = 2; x < 11; ++x)
      (*shape.bits)[y][x] = (x + y) % 2;
  shape.parent = -1;
  dict->add_shape(shape);
  shape.bits = GBitmap::create(*shape.bits);
  (*shape.bits)[2][3] = 0;
  shape.parent = 0;
  dict->add_shape(shape);
  GP<ByteStream> stream = ByteStream::create();
  dict->encode(stream);
  stream->seek(0);
  GP<JB2Dict> copy = JB2Dict::create();
  copy->decode(stream);
  require(copy->get_shape_count() == 2 && copy->get_shape(1).parent == 0 &&
          copy->comment == dict->comment, "dictionary metadata");
  for (int i = 0; i < 2; ++i)
    {
      GP<GBitmap> bm = copy->get_shape(i).bits;
      require(bm->rows() == 12 && bm->columns() == 16, "dictionary dimensions");
      for (int y = 0; y < 12; ++y)
        require(!std::memcmp((*bm)[y], (*dict->get_shape(i).bits)[y], 16),
                "dictionary shape pixels");
    }
}

void masked_wavelets()
{
  GP<GBitmap> bm = GBitmap::create(67, 99), mask = GBitmap::create(67, 99);
  bm->set_grays(256);
  for (int y = 0; y < 67; ++y)
    for (int x = 0; x < 99; ++x)
      {
        (*bm)[y][x] = (x * 11 + y * 17) & 255;
        (*mask)[y][x] = (x / 13 + y / 11) % 3 == 0;
      }
  GP<IW44Image> encoder = IW44Image::create_encode(*bm, mask);
  encoder->parm_dbfrac(0.5f);
  IWEncoderParms params;
  params.decibels = 32;
  GP<ByteStream> data = ByteStream::create();
  encoder->encode_chunk(data, params);
  data->seek(0);
  GP<IW44Image> image = IW44Image::create_decode(IW44Image::GRAY);
  image->decode_chunk(data);
  GP<GBitmap> region = image->get_bitmap(2, GRect(13, 7, 24, 21));
  require(region->columns() == 24 && region->rows() == 21, "subsampled dimensions");
  // Reference samples from master2 at 4333771. Allow slight rounding differences.
  require(std::abs((*region)[0][0] - 119) <= 2 && std::abs((*region)[8][10] - 195) <= 2 &&
          std::abs((*region)[11][4] - 214) <= 2 && std::abs((*region)[20][23] - 186) <= 2,
          "masked wavelet reconstruction at the decibel cutoff");
}

void bzz()
{
  // Repeated prefixes force a rank sort. Include all move-to-front ranges.
  unsigned char data[4096], decoded[sizeof(data)];
  for (unsigned i = 0; i < sizeof(data); ++i)
    data[i] = i % 16 == 15 ? i / 16 : i % 4;
  GP<ByteStream> stream = ByteStream::create();
  {
    GP<ByteStream> out = BSByteStream::create(stream, 10);
    out->writall(data, sizeof(data));
  }
  require(stream->size() == 308, "BZZ repeated-prefix encoded length");
  stream->seek(0);
  GP<ByteStream> in = BSByteStream::create(stream);
  require(in->readall(decoded, sizeof(decoded)) == sizeof(decoded) &&
          !std::memcmp(data, decoded, sizeof(data)), "BZZ repeated-prefix round trip");
}
}

int main()
{
  G_TRY {
    resize_array();
    nested_containers();
    map_buckets();
    sort_ranges();
    scale_regions();
    bitmap_ownership();
    blits();
    palette();
    dictionary();
    masked_wavelets();
    bzz();
  } G_CATCH(ex) {
    ex.perror();
    return 1;
  } G_ENDCATCH;
  std::puts("PASS arrays, nested lists, map collisions, scaled crops, stencil, blits, palette, JB2, IW44 and BZZ");
  return 0;
}

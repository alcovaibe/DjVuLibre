// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the codecs directly, independently of CLI format conversion.
#include "config.h"
#include "BSByteStream.h"
#include "DjVuPalette.h"
#include "GBitmap.h"
#include "GPixmap.h"
#include "GRect.h"
#include "IFFByteStream.h"
#include "IW44Image.h"
#include "JB2Image.h"
#include "MMRDecoder.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
void check(bool ok, const char *reason)
{
  if (!ok)
    G_THROW(reason);
}

GP<ByteStream> encode_bzz(int kib, const unsigned char *data, size_t length)
{
  GP<ByteStream> stream = ByteStream::create();
  {
    GP<ByteStream> out = BSByteStream::create(stream, kib);
    out->writall(data, length);
  }
  stream->seek(0);
  return stream;
}

void bzz()
{
  // More than three minimum-size blocks, with zeroes and all byte values.
  unsigned char source[32771], decoded[sizeof(source)];
  for (size_t i=0; i<sizeof(source); ++i)
    source[i] = static_cast<unsigned char>((i * 73) ^ (i >> 8));
  GP<ByteStream> stream = encode_bzz(BSByteStream::MINBLOCK, source, sizeof(source));
  GP<ByteStream> small = encode_bzz(1, source, sizeof(source));
  check(stream->size() > 0 && stream->size() == small->size(), "BZZ minimum length");
  std::vector<unsigned char> expected(stream->size()), actual(small->size());
  check(stream->readall(expected.data(), expected.size()) == expected.size() &&
        small->readall(actual.data(), actual.size()) == actual.size() &&
        expected == actual, "BZZ minimum block size");
  stream->seek(0);
  GP<ByteStream> in = BSByteStream::create(stream);
  in->readall(decoded, sizeof(decoded));
  check(!memcmp(source, decoded, sizeof(source)), "BZZ block data");
  check(in->read(decoded, 1) == 0, "BZZ end marker");

  // Opening the maximum block size does not allocate the block until a write.
  GP<ByteStream> output = ByteStream::create();
  check(BSByteStream::create(output, BSByteStream::MAXBLOCK) != 0, "BZZ maximum block size");
  bool rejected = false;
  G_TRY
    {
      BSByteStream::create(ByteStream::create(), BSByteStream::MAXBLOCK+1);
    }
  G_CATCH(ex)
    if (!strstr(ex.get_cause(), "ByteStream.blocksize"))
      G_RETHROW;
    rejected = true;
  G_ENDCATCH
  check(rejected, "BZZ oversized block");
}

template<size_t N>
GP<GPixmap> read_pnm(const char (&bytes)[N])
{
  GP<ByteStream> stream = ByteStream::create(bytes, N-1);
  return GPixmap::create(*stream);
}

void pixmap()
{
  GP<GPixmap> image = read_pnm("P3\n# RGB\n3 2\n15\n15 0 0  0 15 0  0 0 15\n"
                               "0 0 0  15 15 15  1 2 3\n");
  check(image->columns() == 3 && image->rows() == 2 &&
        (*image)[1][0] == GPixel::RED && (*image)[1][1] == GPixel::GREEN &&
        (*image)[1][2] == GPixel::BLUE && (*image)[0][0] == GPixel::BLACK &&
        (*image)[0][1] == GPixel::WHITE && (*image)[0][2].b == 51,
        "ASCII pixmap row and channel order");
  for (int raw = 0; raw <= 1; ++raw)
    {
      GP<ByteStream> stream = ByteStream::create();
      image->save_ppm(*stream, raw);
      stream->seek(0);
      const char text[] = "P3\n3 2\n255\n255 0 0  0 255 0  0 0 255  \n"
                          "0 0 0  255 255 255  17 34 51  \n";
      const char binary[] = "P6\n3 2\n255\n\xff\0\0\0\xff\0\0\0\xff"
                            "\0\0\0\xff\xff\xff\x11\x22\x33";
      const size_t size = (raw ? sizeof(binary) : sizeof(text)) - 1;
      char bytes[sizeof(text)];
      check(stream->size() == (long)size && stream->readall(bytes, size) == size &&
            !std::memcmp(bytes, raw ? binary : text, size), "PPM encoded bytes");
      stream->seek(0);
      GP<GPixmap> copy = GPixmap::create(*stream);
      check(copy->rows() == 2 && copy->columns() == 3, "PPM dimensions");
      for (int y=0; y<2; ++y)
        for (int x=0; x<3; ++x)
          check((*copy)[y][x] == (*image)[y][x], "PPM round trip");
    }
  GP<GPixmap> wide = read_pnm("P6\n1 1\n65535\n\xff\xff\x80\x00\x00\x00");
  check((*wide)[0][0].r == 255 && (*wide)[0][0].g == 128 && !(*wide)[0][0].b,
        "16-bit PPM samples");
  GP<GPixmap> gray = read_pnm("P2\n2 1\n2\n1 2\n");
  GP<GPixmap> gray8 = read_pnm("P5\n2 1\n255\n\x80\xff");
  GP<GPixmap> gray16 = read_pnm("P5\n2 1\n65535\n\x80\x00\xff\xff");
  check((*gray)[0][0].g == 128 && (*gray)[0][0] == (*gray8)[0][0] &&
        (*gray)[0][0] == (*gray16)[0][0] && (*gray16)[0][1] == GPixel::WHITE,
        "Gray depth scaling");
  GP<GPixmap> mono = read_pnm("P1\n2 1\n0 1\n");
  GP<GPixmap> bits = read_pnm("P4\n2 1\n\x40");
  check((*mono)[0][0] == GPixel::WHITE && (*mono)[0][1] == GPixel::BLACK &&
        (*bits)[0][0] == GPixel::WHITE && (*bits)[0][1] == GPixel::BLACK,
        "Bitmap polarity");
  GP<GBitmap> mask = GBitmap::create(1, 2);
  (*mask)[0][0] = 0;
  (*mask)[0][1] = 1;
  const GPixel palette[] = {GPixel::BLUE, GPixel::RED};
  mono->init(*mask, GRect(-1, 0, 3, 1), palette);
  check(mono->columns() == 3 && (*mono)[0][1] == GPixel::BLUE &&
        (*mono)[0][2] == GPixel::RED, "Clipped bitmap palette");

  GP<GPixmap> one = image->rotate(1);
  GP<GPixmap> two = image->rotate(2);
  GP<GPixmap> three = image->rotate(-1);
  check(image->rotate(4) == image && one->rows() == 3 && one->columns() == 2 &&
        two->rows() == 2 && two->columns() == 3 && three->rows() == 3 &&
        three->columns() == 2, "Rotation geometry");
  for (int y=0; y<2; ++y)
    for (int x=0; x<3; ++x)
      check((*image)[y][x] == (*one)[x][1-y] && (*image)[y][x] == (*two)[1-y][2-x] &&
            (*image)[y][x] == (*three)[2-x][y], "Rotation samples");

  bool truncated = false;
  try { read_pnm("P6\n1 1\n255\n\x00\xff"); }
  catch (const GException &ex)
    {
      if (std::strcmp(ex.get_cause(), ByteStream::EndOfFile))
        throw;
      truncated = true;
    }
  check(truncated, "Short PPM scanline");
}

template<size_t N>
void check_stream(const GP<ByteStream> &stream, const char (&expected)[N], const char *why)
{
  char data[N];
  stream->seek(0);
  check(stream->size() == N-1 && stream->readall(data, N-1) == N-1 &&
        !std::memcmp(data, expected, N-1), why);
}

void bitmap_formats()
{
  const char ascii[] = "P2\n3 2\n65535\n0 32768 65535\n65535 0 32768\n";
  const char binary[] = "P5\n3 2\n65535\n\0\0\x80\0\xff\xff\xff\xff\0\0\x80\0";
  GP<GBitmap> text = GBitmap::create(*ByteStream::create(ascii, sizeof(ascii)-1), 3);
  GP<GBitmap> raw = GBitmap::create(*ByteStream::create(binary, sizeof(binary)-1), 2);
  for (int row = 0; row < 2; ++row)
    check(!std::memcmp((*text)[row], (*raw)[row], 3), "16-bit bitmap input");
  GP<ByteStream> out = ByteStream::create();
  text->save_pgm(*out, 1);
  check_stream(out, "P5\n3 2\n255\n\0\x80\xff\xff\0\x80", "PGM binary output");
  out = ByteStream::create();
  raw->save_pgm(*out, 0);
  check_stream(out, "P2\n3 2\n255\n0 128 255 \n255 0 128 \n", "PGM text output");

  const char eight[] = "P5\n3 1\n15\n\0\x07\xff";
  GP<GBitmap> low = GBitmap::create(*ByteStream::create(eight, sizeof(eight)-1));
  check(low->get_grays() == 16 && (*low)[0][0] == 15 && (*low)[0][1] == 8 &&
        (*low)[0][2] == 0, "Binary PGM sample range");
  raw->binarize_grays(128);
  out = ByteStream::create();
  raw->save_pbm(*out, 1);
  check_stream(out, "P4\n3 2\n\x80\x40", "PBM output");
  out = ByteStream::create();
  raw->save_rle(*out);
  check_stream(out, "R4\n3 2\n\0\1\2\1\1\1", "RLE output");
}

void palette_indices()
{
  GP<DjVuPalette> pal = DjVuPalette::create();
  pal->histogram_add(GPixel::RED, 7);
  pal->histogram_add(GPixel::BLUE, 3);
  pal->histogram_add(GPixel::GREEN, 2);
  check(pal->compute_palette(3) == 1, "Dominant red after luminance sort");
  GP<ByteStream> rgb = ByteStream::create();
  pal->encode_rgb_entries(*rgb);
  check_stream(rgb, "\0\0\xff\xff\0\0\0\xff\0", "Palette RGB order");
  pal->colordata.resize(0, 3);
  for (int i = 0; i < 4; ++i)
    pal->colordata[i] = (i+1) % 3;
  GP<ByteStream> encoded = ByteStream::create();
  pal->encode(encoded);
  encoded->seek(0);
  GP<DjVuPalette> copy = DjVuPalette::create();
  copy->decode(encoded);
  check(copy->size() == 3 && copy->colordata.size() == 4, "Palette sizes");
  const GPixel expected[] = {GPixel::RED, GPixel::GREEN, GPixel::BLUE, GPixel::RED};
  for (int i = 0; i < 4; ++i)
    {
      GPixel pixel;
      copy->get_color(i, pixel);
      check(pixel == expected[i], "Palette index stream");
    }
  const unsigned char midtones[] = {41, 98, 147, 54, 203, 61};
  copy->decode_rgb_entries(*ByteStream::create(midtones, sizeof(midtones)), 2);
  GPixel corrected[2];
  copy->index_to_color(0, corrected[0]);
  copy->index_to_color(1, corrected[1]);
  GPixmap::color_correct(2.0, corrected, 2);
  copy->color_correct(2.0);
  for (int i = 0; i < 2; ++i)
    {
      GPixel actual;
      copy->index_to_color(i, actual);
      check(actual == corrected[i], "Palette gamma and channel order");
    }
}

void palette_reuse()
{
  // Exercise the same lookup key across replacement, correction and assignment.
  const unsigned char original[] = {255,255,255, 0,0,0};
  const unsigned char tones[] = {64,64,64, 196,196,196};
  GP<DjVuPalette> pal = DjVuPalette::create();
  pal->decode_rgb_entries(*ByteStream::create(original, sizeof(original)), 2);
  check(pal->color_to_index(GPixel::BLACK) == 1, "Initial palette lookup");
  pal->decode_rgb_entries(*ByteStream::create(tones, sizeof(tones)), 2);
  check(pal->color_to_index(GPixel::BLACK) == 0, "Lookup after RGB replacement");
  const unsigned char gray[] = {148,148,148};
  check(pal->color_to_index(gray) == 1, "Initial gray lookup");
  pal->color_correct(2.0);
  check(pal->color_to_index(gray) == 0, "Lookup after gamma correction");

  GP<DjVuPalette> other = DjVuPalette::create();
  other->decode_rgb_entries(*ByteStream::create(original, sizeof(original)), 2);
  GP<ByteStream> colors = ByteStream::create();
  other->encode(colors);
  colors->seek(0);
  pal->colordata.resize(0, 0);
  pal->colordata[0] = 0;
  pal->decode(colors);
  check(!pal->colordata.size(), "Full decode without indices resets old sequence");

  pal->histogram_add(GPixel::GREEN, 7);
  check(pal->color_to_index(GPixel::BLACK) == 1, "Repopulate color cache");
  other->decode_rgb_entries(*ByteStream::create(tones, sizeof(tones)), 2);
  *pal = *other;
  check(pal->color_to_index(GPixel::BLACK) == 0, "Lookup after assignment");
  pal->histogram_add(GPixel::RED, 2);
  pal->compute_palette(2);
  GPixel actual;
  pal->index_to_color(0, actual);
  check(pal->size() == 1 && actual == GPixel::RED, "Fresh histogram after assignment");

  bool truncated = false;
  try { pal->decode_rgb_entries(*ByteStream::create(tones, sizeof(tones)-1), 2); }
  catch (const GException &) { truncated = true; }
  check(truncated, "Short RGB palette entry");
  pal->index_to_color(0, actual);
  check(pal->size() == 1 && actual == GPixel::RED, "Incomplete RGB input keeps palette");

  // Exactly 16K distinct colors trigger coarsening on the next insertion.
  // The merged bins retain every sample weight and set the low bit of each channel.
  pal->histogram_clear();
  for (int i = 0; i < 0x4000; ++i)
    {
      const unsigned char color[] = {0, static_cast<unsigned char>(i >> 8),
                                     static_cast<unsigned char>(i)};
      pal->histogram_add(color, 1);
    }
  pal->histogram_add(GPixel::RED, 0x8000);
  pal->compute_palette(1);
  pal->index_to_color(0, actual);
  check(actual.b == 1 && actual.g == 11 && actual.r == 212, "Merged histogram weights");

  // A fresh histogram must not inherit the low-bit mask of the reduced one.
  pal->histogram_clear();
  const int sums[] = {2, 4, 6};
  pal->histogram_norm_and_add(sums, 2);
  pal->compute_palette(1);
  pal->index_to_color(0, actual);
  check(actual.b == 1 && actual.g == 2 && actual.r == 3, "Reset merged histogram mask");
}

void palette_lookup()
{
  const unsigned char rgb[] = {0,0,0, 20,0,0, 20,0,0, 40,0,0};
  GP<DjVuPalette> pal = DjVuPalette::create();
  pal->decode_rgb_entries(*ByteStream::create(rgb, sizeof(rgb)), 4);
  const unsigned char exact[] = {0,0,20}, halfway[] = {0,0,30};
  check(pal->color_to_index(exact) == 1, "First duplicate color wins");
  check(pal->color_to_index(halfway) == 1, "First equally close color wins");
  check(pal->color_to_index(exact) == 1, "Cached exact palette match");

  // A complete set of replacement colors followed by an invalid BZZ
  // index must not discard the old entries, indices or histogram.
  pal->histogram_add(GPixel::GREEN, 4);
  pal->colordata.resize(0, 0);
  pal->colordata[0] = 3;
  GP<ByteStream> replacement = ByteStream::create();
  replacement->write8(0x80);
  replacement->write16(1);
  replacement->write24(0xffffff);
  replacement->write24(1);
  BSByteStream::create(replacement, 50)->write16(1);
  replacement->seek(0);
  bool rejected = false;
  try { pal->decode(replacement); }
  catch (const GException &ex) { rejected = std::strstr(ex.get_cause(), "bad_palette") != 0; }
  check(rejected && pal->size() == 4 && pal->colordata.size() == 1 &&
        pal->colordata[0] == 3, "Failed decode preserves palette and index sequence");
  check(pal->color_to_index(exact) == 1, "Lookup after failed decode");
  GPixel actual;
  pal->compute_palette(1);
  pal->index_to_color(0, actual);
  check(actual == GPixel::GREEN, "Failed decode preserves histogram");
}

void check_tile_crop(const JB2Image &image)
{
  GP<GBitmap> full = image.get_bitmap(2, 4);
  GP<GBitmap> part = image.get_bitmap(GRect(31, 0, 34, 33), 2, 4);
  check(full->columns() == 65 && full->rows() == 33 && full->rowsize() % 4 == 0 &&
        part->columns() == 34 && part->rows() == 33 && part->rowsize() % 4 == 0,
        "Aligned JB2 subsampling");
  for (int y = 0; y < 33; ++y)
    {
      check(!std::memcmp((*full)[y] + 31, (*part)[y], 34), "JB2 tile crop");
      for (int x = 0; x < 65; ++x)
        check((*full)[y][x] == (y == 32 ? 2 : 4), "JB2 tile coverage");
    }
}

void mmr_tiles()
{
  // 65 white rows (one V0 per row), inverted to black. The final row
  // and the last two columns occupy partial 64-pixel tiles.
  const unsigned char data[] = {
    'M', 'M', 'R', 1, 0, 130, 0, 65,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x80, 0, 0, 0
  };
  GP<JB2Image> image = MMRDecoder::decode(ByteStream::create(data, sizeof(data)));
  check(image->get_shape_count() == 6 && image->get_blit_count() == 6, "MMR tiles");
  for (int n = 0; n < 6; ++n)
    {
      const JB2Blit &mark = *image->get_blit(n);
      GP<GBitmap> tile = image->get_shape(mark.shapeno).bits;
      check(mark.left == 64*(n%3) && mark.bottom == (n < 3 ? 1 : 0) &&
            tile->columns() == (n%3 == 2 ? 2u : 64u) && tile->rows() == (n < 3 ? 64u : 1u),
            "MMR partial tile geometry");
    }
  check_tile_crop(*image);
}

template<class Action>
void expect_error(Action operation, const char *id)
{
  try { operation(); }
  catch (const GException &ex)
    {
      if (std::strstr(ex.get_cause(), id))
        return;
      throw;
    }
  G_THROW(id);
}

void encoder_state(bool color)
{
  GP<IW44Image> encoder = IW44Image::create_encode(color ? IW44Image::COLOR : IW44Image::GRAY);
  IWEncoderParms params;
  GP<ByteStream> data = ByteStream::create();
  expect_error([&] { encoder->encode_chunk(data, params); },
               color ? "IW44Image.need_stop2" : "IW44Image.need_stop");
  params.slices = 24;
  expect_error([&] { encoder->encode_chunk(data, params); },
               color ? "IW44Image.empty_object2" : "IW44Image.empty_object");
  GP<GBitmap> mask = GBitmap::create(13, 19, 3);
  (*mask)[2][3] = 1;
  if (color)
    encoder = IW44Image::create_encode(*GPixmap::create(13, 19, &GPixel::BLUE),
                                       mask, IW44Image::CRCBhalf);
  else
    encoder = IW44Image::create_encode(*GBitmap::create(13, 19), mask);
  encoder->encode_chunk(data, params);
  expect_error([&] { encoder->encode_iff(*IFFByteStream::create(data), 1, &params); },
               color ? "IW44Image.left_open3" : "IW44Image.left_open1");
  check(encoder->get_serial() == 1, "Open encoder serial");
  data->seek(0);
  const unsigned char first[] = {0, 24, 1, 2, 0, 19, 0, 13, 10};
  unsigned char header[sizeof(first)];
  check(data->readall(header, sizeof(header)) == sizeof(header), "IW44 header");
  for (size_t i = 0; i < sizeof(first); ++i)
    {
      int expected = first[i];
      if (!color && i == 2) expected |= 0x80;
      if (!color && i == 8) expected = 0;
      check(header[i] == expected, "IW44 image mode and dimensions");
    }
  encoder->close_codec();
  check(!encoder->get_serial(), "Closed encoder serial");
  GP<ByteStream> repeat = ByteStream::create();
  encoder->encode_chunk(repeat, params);
  data->seek(0);
  repeat->seek(0);
  std::vector<unsigned char> a(data->size()), b(repeat->size());
  check(data->readall(a.data(), a.size()) == a.size() &&
        repeat->readall(b.data(), b.size()) == b.size() && a == b, "Reopen encoder");
}

void mmr_headers()
{
  unsigned char header[] = {'M', 'M', 'R', 0, 1, 2, 0, 17, 0xa5};
  int width, height, invert;
  auto read = [&]() {
    GP<ByteStream> data = ByteStream::create(header, sizeof(header));
    bool striped = MMRDecoder::decode_header(*data, width, height, invert);
    check(data->read8() == 0xa5, "MMR leave the payload unread");
    return striped;
  };
  for (int flags = 0; flags < 4; ++flags)
    {
      header[3] = flags;
      check(read() == ((flags & 2) != 0) && width == 258 && height == 17 &&
            invert == (flags & 1), "MMR flags and dimensions");
    }
  header[3] = 4;
  expect_error(read, "MMRDecoder.unrecog_header");
  header[3] = header[7] = 0;
  expect_error(read, "MMRDecoder.bad_header");
}

void mmr_stripes()
{
  // Horizontal mode encodes 8 white, 8 black, then V0 fills the row.
  // Three V0s repeat that bar. The next stripe starts with a white
  // reference line, so a single V0 now fills a completely white row.
  GP<ByteStream> data = ByteStream::create();
  data->write16(2);
  data->write32(68);
  data->write8(0x33);
  data->write8(0x17);
  data->write8(0xc0);
  for (int i = 3; i < 68; ++i)
    data->write8(0); // Extend beyond the bit source's refill boundary.
  data->write32(4);
  data->write32(0x80000000u);
  data->seek(0);
  GP<MMRDecoder> decoder = MMRDecoder::create(data, 32, 3, true);
  const unsigned short *end = 0;
  for (int row = 0; row < 2; ++row)
    {
      const unsigned short *runs = decoder->scanruns(&end);
      check(runs && end == runs+3 && runs[0] == 8 && runs[1] == 8 &&
            runs[2] == 16 && !end[0] && !end[1], "MMR two-row stripe");
    }
  const unsigned short *runs = decoder->scanruns(&end);
  check(runs && end == runs+1 && runs[0] == 32 && !end[0] && !end[1],
        "MMR fresh reference on a short final stripe");
  check(!decoder->scanruns() && !decoder->scanruns(), "MMR exact image height");
}

void mmr()
{
  // Moving bar from switch-mmr.py, with all seven vertical modes, pass and EOFB.
  const unsigned char data[] = {
    0x33, 0x17, 0xdb, 0x86, 0x1c, 0x18, 0x3a, 0x50, 0x82, 0x82,
    0x05, 0x6a, 0x9c, 0x60, 0x02, 0x00, 0x20
  };
  const unsigned short edges[][2] = {
    {8,16}, {8,16}, {9,17}, {11,19}, {14,22}, {13,21}, {11,19}, {8,16}, {9,15}, {8,16}
  };
  GP<MMRDecoder> decoder = MMRDecoder::create(ByteStream::create(data, sizeof(data)), 32, 12);
  const unsigned short *end = 0;
  for (const auto &edge : edges)
    {
      const unsigned short *runs = decoder->scanruns(&end);
      check(runs && end == runs+3 && runs[0] == edge[0] &&
            runs[1] == edge[1] - edge[0] && runs[2] == 32 - edge[1], "MMR bar runs");
      check(!end[0] && !end[1], "MMR run sentinels");
    }
  const unsigned short *runs = decoder->scanruns(&end);
  check(runs && end == runs+1 && runs[0] == 32, "MMR pass mode");
  check(!decoder->scanruns() && !decoder->scanruns(), "MMR early end of block");
}

GP<JB2Dict> inherited_dictionary(void *source)
{
  return *static_cast<GP<JB2Dict> *>(source);
}

void jb2_storage()
{
  GP<JB2Image> image = JB2Image::create();
  image->set_dimension(10, 8);
  JB2Shape shape = {};
  shape.bits = GBitmap::create(3, 3);
  shape.bits->fill(1);
  shape.parent = 0;
  expect_error([&]() { image->add_shape(shape); }, "JB2Image.bad_parent_shape");
  check(!image->get_shape_count(), "Invalid parent leaves dictionary unchanged");
  shape.parent = -1;
  check(image->add_shape(shape) == 0, "First JB2 shape index");
  GP<JB2Dict> parent = JB2Dict::create();
  expect_error([&]() { image->set_inherited_dict(parent); }, "JB2Image.cant_set");
  JB2Blit mark = {1, 2, 1};
  expect_error([&]() { image->add_blit(mark); }, "JB2Image.bad_shape");
  check(!image->get_blit_count(), "Invalid shape leaves blit list unchanged");
  mark.shapeno = 0;
  check(image->add_blit(mark) == 0, "First JB2 blit index");
  image->get_blit(0)->left = 4;
  const JB2Image &view = *image;
  check(view.get_blit(0)->left == 4 && view.get_blit(0)->bottom == 2 &&
        view.get_shape(0).bits == shape.bits, "JB2 mutable and const views");
  image->init();
  check(!image->get_blit_count() && !image->get_shape_count() &&
        !image->get_width() && !image->get_height(), "Reset JB2 page storage");
  parent->add_shape(shape);
  image->set_inherited_dict(parent);
  expect_error([&]() { image->set_inherited_dict(parent); }, "JB2Image.cant_change");
  shape.parent = 0;
  check(image->add_shape(shape) == 1 && image->get_shape(1).parent == 0,
        "JB2 local shape references inherited shape");
}

// An accessor can supply the next value. Reacquire its address on each
// call, since the append itself can move the backing array.
void jb2_append_from_page()
{
  auto page = JB2Image::create();
  page->set_dimension(256, 8);
  JB2Shape glyph = {};
  glyph.parent = -1;
  glyph.userdata = 987;
  glyph.bits = GBitmap::create(1, 1);
  glyph.bits->fill(1);
  page->add_shape(glyph);
  page->add_blit({1, 2, 0});
  const JB2Image &view = *page;
  for (int i = 1; i < 128; ++i)
    {
      check(page->add_blit(*view.get_blit(0)) == i, "Append a blit from this page");
      const auto &copy = *view.get_blit(i);
      check(copy.left == 1 && copy.bottom == 2 && copy.shapeno == 0,
            "Copied blit survives growth");
      page->get_blit(i)->left = 2*i + 1;
    }
  check(view.get_blit(127) == page->get_blit(0) + 127 && view.get_blit(0)->left == 1,
        "Contiguous, independently editable blits");
  auto pixels = view.get_bitmap(GRect(254, 2, 2, 1));
  check(!(*pixels)[0][0] && (*pixels)[0][1], "Rendering sees the edited last blit");
  auto stream = ByteStream::create();
  view.encode(stream);
  stream->seek(0);
  auto decoded = JB2Image::create();
  decoded->decode(stream);
  check(decoded->get_blit_count() == 128 && decoded->get_blit(127)->left == 255,
        "Encoding sees the edited last blit");
  for (int i = 1; i < 128; ++i)
    {
      check(page->add_shape(view.get_shape(i / 2)) == i, "Append a local shape");
      const auto &copy = view.get_shape(i);
      check(copy.parent == -1 && copy.userdata == 987 && copy.bits == glyph.bits,
            "Copied shape retains its bitmap and metadata");
    }
  page->init();
  check(!view.get_shape_count() && !view.get_blit_count() && (*glyph.bits)[0][0],
        "Reset releases both arrays and leaves the original glyph intact");
}

void shared_dictionary()
{
  GP<JB2Dict> first = JB2Dict::create();
  JB2Shape mark = {};
  mark.parent = -1;
  mark.bits = GBitmap::create(7, 5);
  mark.bits->fill(1);
  first->add_shape(mark);
  GP<JB2Dict> second = JB2Dict::create();
  const unsigned int empty = second->get_memory_usage();
  second->set_inherited_dict(first);
  check(second->get_memory_usage() == empty && mark.bits->monitor(),
        "Inherited bitmap is shared and not charged twice");
  mark.bits = GBitmap::create(6, 4);
  mark.bits->fill(1);
  for (int row = 0; row < 6; ++row)
    (*mark.bits)[row][0] = 0;
  (*mark.bits)[2][3] = 0;
  check(second->add_shape(mark) == 1, "Local shape follows inherited entries");
  second->compress();
  check(second->get_memory_usage() == empty + sizeof(mark) + mark.bits->get_memory_usage(),
        "Only local bitmap storage belongs to the second dictionary");

  // Encode the page using computed bounds. Decode it with the local
  // bounds cached by the second dictionary's own round trip.
  GP<ByteStream> dictionary = ByteStream::create();
  second->comment = "dict \xd0\xb0";
  second->encode(dictionary);
  dictionary->seek(0);
  GP<JB2Dict> cached = JB2Dict::create();
  cached->decode(dictionary, inherited_dictionary, &first);
  check(cached->comment == second->comment, "UTF-8 dictionary comment");
  GP<JB2Image> image = JB2Image::create();
  image->set_dimension(60, 25);
  image->set_inherited_dict(second);
  // Use local shapes in reverse order. Their library indices differ from
  // their source shape numbers and the repeated mark must reuse its index.
  mark.bits = GBitmap::create(3, 5);
  mark.bits->fill(1);
  image->add_shape(mark);
  mark.bits = GBitmap::create(2, 4);
  mark.bits->fill(1);
  image->add_shape(mark);
  const JB2Blit marks[] = {
    {2, 4, 0}, {8, 6, 1}, {15, 5, 0}, {22, 7, 3}, {29, 9, 2}, {36, 9, 3}
  };
  for (const JB2Blit &blit : marks)
    image->add_blit(blit);
  GP<ByteStream> data = ByteStream::create();
  image->encode(data);
  data->seek(0);
  GP<JB2Image> decoded = JB2Image::create();
  decoded->decode(data, inherited_dictionary, &cached);
  check(decoded->get_inherited_shape_count() == 2 && decoded->get_blit_count() == 6 &&
        decoded->get_shape_count() == 4, "Nested dictionary dimensions");
  check(decoded->get_blit(3)->shapeno == 2 && decoded->get_blit(4)->shapeno == 3 &&
        decoded->get_blit(5)->shapeno == 2 && decoded->get_shape(2).bits->rows() == 2 &&
        decoded->get_shape(3).bits->rows() == 3, "JB2 local shape lookup and reuse");
  GP<GBitmap> pixels = decoded->get_bitmap();
  check((*pixels)[4][2] && (*pixels)[5][19] && !(*pixels)[8][8] &&
        (*pixels)[8][10] && !(*pixels)[8][11],
        "Inherited and local shape samples");
}

void reset_dictionary()
{
  // Decoding caches the ink bounds, including the blank left and bottom
  // margins of this glyph. A new glyph can reuse its index after init().
  JB2Shape glyph = {};
  glyph.parent = -1;
  glyph.bits = GBitmap::create(6, 8);
  for (int y = 1; y < 5; ++y)
    for (int x = 2; x < 7; ++x)
      (*glyph.bits)[y][x] = 1;
  GP<JB2Dict> initial = JB2Dict::create();
  initial->add_shape(glyph);
  GP<ByteStream> dictionary = ByteStream::create();
  initial->encode(dictionary);
  dictionary->seek(0);
  GP<JB2Dict> reused = JB2Dict::create();
  reused->decode(dictionary);
  reused->init();

  glyph.bits = GBitmap::create(4, 5);
  glyph.bits->fill(1);
  GP<JB2Dict> fresh = JB2Dict::create();
  fresh->add_shape(glyph);
  check(reused->add_shape(glyph) == 0, "Reset JB2 dictionary numbering");
  GP<JB2Image> page = JB2Image::create();
  page->set_dimension(40, 20);
  page->set_inherited_dict(fresh);
  page->add_blit({9, 7, 0});
  GP<ByteStream> data = ByteStream::create();
  page->encode(data);
  data->seek(0);
  GP<JB2Image> decoded = JB2Image::create();
  decoded->decode(data, inherited_dictionary, &reused);
  check(decoded->get_blit_count() == 1 && decoded->get_blit(0)->left == 9 &&
        decoded->get_blit(0)->bottom == 7, "Reset JB2 dictionary ink bounds");
}

void refined_shape(bool shared)
{
  GP<JB2Image> page = JB2Image::create();
  page->set_dimension(24, 16);
  JB2Shape shape = {};
  shape.parent = -1;
  shape.bits = GBitmap::create(6, 7);
  for (int y = 0; y < 6; ++y)
    for (int x = 0; x < 7; ++x)
      (*shape.bits)[y][x] = x == y || x == 6-y;
  if (shared)
    shape.bits->share();
  page->add_shape(shape);
  shape.parent = 0;
  shape.bits = GBitmap::create(*shape.bits);
  (*shape.bits)[2][3] = 1;
  page->add_shape(shape);
  page->add_blit({2, 3, 0});
  page->add_blit({11, 4, 1});
  GP<ByteStream> data = ByteStream::create();
  page->encode(data);
  // Encoded by 19e08e1 with both shared and unshared parent bitmaps.
  check_stream(data, "\x85\xad\x5a\x51\x11\x59\xf2\xbf\x0f\x36"
                     "\x4b\x62\xef\x3e\x4c\xfd\x49\x07\x8d", "JB2 refinement bytes");
  data->seek(0);
  GP<JB2Image> decoded = JB2Image::create();
  decoded->decode(data);
  check(decoded->get_shape_count() == 2 && decoded->get_shape(1).parent == 0,
        "JB2 refinement parent");
  for (int n = 0; n < 2; ++n)
    {
      const GBitmap &expected = *page->get_shape(n).bits;
      const GBitmap &actual = *decoded->get_shape(n).bits;
      check(actual.columns() == 7 && actual.rows() == 6, "JB2 refinement dimensions");
      for (int y = 0; y < 6; ++y)
        check(!std::memcmp(expected[y], actual[y], 7), "JB2 refinement pixels");
    }
}

void jb2(bool inset)
{
  GP<JB2Image> image = JB2Image::create();
  image->set_dimension(1024, 512);
  image->comment = inset ? "JB2 number contexts" : "JB2 \xd0\xaf \xe2\x82\xac";
  JB2Shape shape = {};
  shape.parent = -1;
  shape.bits = GBitmap::create(7, 9);
  for (int y=0; y<7; ++y)
    for (int x=0; x<9; ++x)
      (*shape.bits)[y][x] = (x+y) % 2 == 0 &&
          (!inset || (x >= 2 && y >= 1 && x < 8 && y < 5));
  image->add_shape(shape);
  // Alternate large and small signed location differences and new rows.
  const JB2Blit marks[] = {
    {0, 504, 0}, {10, 503, 0}, {511, 501, 0}, {1015, 503, 0},
    {1, 120, 0}, {260, 121, 0}, {287, 117, 0}, {0, 0, 0}
  };
  for (const JB2Blit &mark : marks)
    image->add_blit(mark);
  GP<ByteStream> stream = ByteStream::create();
  image->encode(stream);
  stream->seek(0);
  GP<JB2Image> result = JB2Image::create();
  result->decode(stream);
  check(result->comment == image->comment && result->get_shape_count() == 1 &&
        result->get_blit_count() == image->get_blit_count(), "JB2 metadata");
  for (int i=0; i<result->get_blit_count(); ++i)
    {
      const JB2Blit &b = *result->get_blit(i);
      check(b.left == marks[i].left && b.bottom == marks[i].bottom && b.shapeno == 0,
            "JB2 placement");
    }
  GP<GBitmap> bm = result->get_shape(0).bits;
  check(bm && bm->rows() == 7 && bm->columns() == 9, "JB2 shape size");
  for (int y=0; y<7; ++y)
    check(!memcmp((*bm)[y], (*shape.bits)[y], 9), "JB2 shape pixels");
}

GP<GBitmap> iw44_decode(const GBitmap &source, bool progressive)
{
  GP<IW44Image> encoder = IW44Image::create_encode(source);
  GP<IW44Image> decoder = IW44Image::create_decode(IW44Image::GRAY);
  IWEncoderParms params;
  const int targets[] = {45, 80, 110};
  for (int slices : targets)
    {
      if (!progressive && slices != 110)
        continue;
      GP<ByteStream> chunk = ByteStream::create();
      params.slices = slices;
      encoder->encode_chunk(chunk, params);
      check(chunk->tell() > 0, "IW44 empty chunk");
      chunk->seek(0);
      decoder->decode_chunk(chunk);
    }
  decoder->close_codec();
  return decoder->get_bitmap();
}

// A 5 x 3 grayscale block encoded at 110 slices by 90b442b. This
// checks each direction separately even if both share the same kernels.
void iw44_reference()
{
  static const unsigned char encoded[] = {
    0x00, 0x6e, 0x81, 0x02, 0x00, 0x05, 0x00, 0x03, 0x00, 0x96,
    0x3c, 0x28, 0x8d, 0x2b, 0x12, 0x43, 0x3f, 0x70, 0x16
  };
  static const unsigned char pixels[][5] = {
    {0, 29, 58, 87, 116}, {31, 61, 91, 121, 151}, {62, 93, 124, 155, 186}
  };
  GP<IW44Image> decoder = IW44Image::create_decode(IW44Image::GRAY);
  decoder->decode_chunk(ByteStream::create(encoded, sizeof(encoded)));
  decoder->close_codec();
  GP<GBitmap> bitmap = decoder->get_bitmap();
  check(bitmap && bitmap->columns() == 5 && bitmap->rows() == 3, "IW44 fixture size");
  for (int y=0; y<3; ++y)
    check(!memcmp((*bitmap)[y], pixels[y], 5), "IW44 fixture pixels");
  GP<ByteStream> chunk = ByteStream::create();
  IWEncoderParms params;
  params.slices = 110;
  IW44Image::create_encode(*bitmap)->encode_chunk(chunk, params);
  unsigned char bytes[sizeof(encoded)];
  check(chunk->tell() == sizeof(encoded), "IW44 fixture length");
  chunk->seek(0);
  check(chunk->readall(bytes, sizeof(bytes)) == sizeof(bytes) &&
        !memcmp(bytes, encoded, sizeof(bytes)), "IW44 fixture encoding");
}

void iw44(int width, int height)
{
  GP<GBitmap> image = GBitmap::create(height, width);
  image->set_grays(256);
  for (int y=0; y<height; ++y)
    for (int x=0; x<width; ++x)
      (*image)[y][x] = (x*29 + y*31 + x*y) & 255;
  GP<GBitmap> one = iw44_decode(*image, false);
  GP<GBitmap> three = iw44_decode(*image, true);
  check(one && three && one->columns() == image->columns() && one->rows() == image->rows()
        && three->columns() == one->columns() && three->rows() == one->rows(), "IW44 size");
  int error = 0;
  for (int y=0; y<height; ++y)
    {
      check(!memcmp((*one)[y], (*three)[y], width), "IW44 progressive pixels");
      for (int x=0; x<width; ++x)
        error += std::abs(int((*one)[y][x]) - int((*image)[y][x]));
    }
  check(error <= width * height * 8, "IW44 mean pixel error");
}
}

int main()
{
  try
    {
      bzz();
      mmr();
      mmr_headers();
      mmr_stripes();
      mmr_tiles();
      bitmap_formats();
      palette_indices();
      palette_reuse();
      palette_lookup();
      encoder_state(false);
      encoder_state(true);
      pixmap();
      jb2(false);
      jb2(true);
      jb2_storage();
      jb2_append_from_page();
      shared_dictionary();
      refined_shape(false);
      refined_shape(true);
      reset_dictionary();
      iw44_reference();
      iw44(5, 3);
      iw44(32, 32);
      iw44(71, 65);
    }
  catch (const GException &ex)
    {
      ex.perror();
      return 1;
    }
  std::puts("PASS BZZ, MMR tiles, PNM and RLE, palettes, rotation, JB2 and progressive IW44");
  return 0;
}

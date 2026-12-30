// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the codecs directly, independently of CLI format conversion.
#include "config.h"
#include "BSByteStream.h"
#include "GBitmap.h"
#include "GPixmap.h"
#include "GRect.h"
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

void jb2(bool inset)
{
  GP<JB2Image> image = JB2Image::create();
  image->set_dimension(1024, 512);
  image->comment = "JB2 number contexts";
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
      pixmap();
      jb2(false);
      jb2(true);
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
  std::puts("PASS BZZ blocks, MMR runs, PNM and rotation, JB2 coordinates and progressive IW44");
  return 0;
}

// SPDX-License-Identifier: GPL-2.0-or-later
// Check the common BM44 and PM44 decoder through both public image types.
#include "config.h"
#include "GBitmap.h"
#include "GPixmap.h"
#include "GRect.h"
#include "IFFByteStream.h"
#include "IW44Image.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
void check(bool ok, const char *why)
{
  if (!ok)
    G_THROW(why);
}

template<class Action>
void expect_error(Action operation, const char *id)
{
  G_TRY {
    operation();
  } G_CATCH(ex) {
    if (std::strstr(ex.get_cause(), id))
      return;
    G_RETHROW;
  } G_ENDCATCH;
  G_THROW(id);
}

void factories(IW44Image::ImageType type)
{
  GP<IW44Image> encoder = IW44Image::create_encode(type);
  GP<IW44Image> decoder = IW44Image::create_decode(type);
  check(encoder && decoder && !encoder->get_serial() && !decoder->get_serial(),
        "IW44 fresh codec state");
  const char *range = type == IW44Image::COLOR
    ? "IW44Image.param_range2" : "IW44Image.param_range";
  expect_error([&] { encoder->parm_dbfrac(0.0f); }, range);
  IWEncoderParms params;
  GP<ByteStream> stream = ByteStream::create();
  expect_error([&] { decoder->encode_chunk(stream, params); }, "IW44Image.codec_open2");
  expect_error([&] { decoder->encode_iff(*IFFByteStream::create(stream), 1, &params); },
               "IW44Image.codec_open2");
  check(!stream->size() && !decoder->get_serial(), "Rejected encode writes nothing");
}

void headers(IW44Image::ImageType type)
{
  const bool color = type == IW44Image::COLOR;
  GP<IW44Image> image = IW44Image::create_decode(type);
  check(!image->get_width() && !image->get_percent_memory(), "Empty IW44");
  image->parm_dbfrac(1.0f);
  expect_error([&] { image->parm_dbfrac(0.0f); },
               color ? "IW44Image.param_range2" : "IW44Image.param_range");
  const unsigned char header[] = {0, 0, 0x81, 2, 0, 4, 0, 5, 0};
  check(image->decode_chunk(ByteStream::create(header, sizeof(header))) == 0 &&
        image->get_serial() == 1 && image->get_width() == 4 && image->get_height() == 5,
        "Initial empty slice set");
  const char *id = color ? "IW44Image.wrong_serial2" : "IW44Image.wrong_serial";
  expect_error([&] { image->decode_chunk(ByteStream::create(header, sizeof(header))); }, id);
  check(image->get_serial() == 1, "Rejected serial must not advance decoder");
  const unsigned char next[] = {1, 0};
  image->decode_chunk(ByteStream::create(next, sizeof(next)));
  check(image->get_serial() == 2, "Continuation without auxiliary headers");
  image->close_codec();
  check(!image->get_serial() && image->get_width() == 4, "Keep maps after close");
}

GP<ByteStream> encode(IW44Image::ImageType type)
{
  GP<IW44Image> encoder;
  if (type == IW44Image::GRAY)
    {
      GP<GBitmap> bm = GBitmap::create(13, 19);
      bm->set_grays(256);
      for (int y = 0; y < 13; ++y)
        for (int x = 0; x < 19; ++x)
          (*bm)[y][x] = (x * 17 + y * 11) & 255;
      encoder = IW44Image::create_encode(*bm);
    }
  else
    {
      GP<GPixmap> pm = GPixmap::create(13, 19);
      for (int y = 0; y < 13; ++y)
        for (int x = 0; x < 19; ++x)
          (*pm)[y][x] = (x + y) % 3 ? GPixel::RED : GPixel::BLUE;
      encoder = IW44Image::create_encode(*pm, 0, IW44Image::CRCBfull);
    }
  IWEncoderParms parts[3];
  parts[0].slices = 45;
  parts[1].slices = 80;
  parts[2].slices = 110;
  GP<ByteStream> file = ByteStream::create();
  encoder->encode_iff(*IFFByteStream::create(file), 3, parts);
  check(!encoder->get_serial(), "Closed encoder");
  // A new session must rebuild every active plane with the same initial state.
  GP<ByteStream> again = ByteStream::create();
  encoder->encode_iff(*IFFByteStream::create(again), 3, parts);
  check(file->size() == again->size(), "Reopened IW44 form size");
  file->seek(0);
  again->seek(0);
  for (long i = 0, end = file->size(); i < end; ++i)
    check(file->read8() == again->read8(), "Reopened IW44 plane data");
  return file;
}

void decode(const GP<ByteStream> &file, IW44Image::ImageType type, bool color)
{
  GP<IW44Image> image = IW44Image::create_decode(type);
  const unsigned int empty = image->get_memory_usage();
  file->seek(0);
  image->decode_iff(*IFFByteStream::create(file), 1);
  check(image->get_width() == 19 && image->get_height() == 13 && !image->get_serial(),
        "Partial form dimensions and close");
  file->seek(0);
  image = IW44Image::create_decode(type);
  image->decode_iff(*IFFByteStream::create(file));
  check(image->get_memory_usage() > empty && image->get_percent_memory() > 0 &&
        image->get_percent_memory() <= 100, "Allocated wavelet coefficients");
  const GRect rect(3, 2, 7, 5);
  if (type == IW44Image::GRAY)
    {
      GP<GBitmap> full = image->get_bitmap(), part = image->get_bitmap(1, rect);
      check(part->rows() == 5 && part->columns() == 7 && part->get_grays() == 256, "Gray region");
      // Regional filters use a different border from the full transform.
      // These two rows come from the separate paths in 75c0d6a.
      const unsigned char samples[] = {73, 90, 106, 124, 144, 163, 171};
      const unsigned char full_row[] = {73, 90, 106, 124, 144, 163, 176};
      check(!std::memcmp((*part)[0], samples, 7) && !std::memcmp((*full)[2] + 3, full_row, 7),
            "Gray region and full frame reference samples");
    }
  else
    {
      GP<GPixmap> full = image->get_pixmap(), part = image->get_pixmap(1, rect);
      check(part->rows() == 5 && part->columns() == 7, "RGB region");
      bool chroma = false;
      for (int y = 0; y < 5; ++y)
        for (int x = 0; x < 7; ++x)
          {
            const GPixel pixel = (*part)[y][x];
            const GPixel reference = (*full)[y + 2][x + 3];
            check(std::abs(pixel.r - reference.r) <= 5 && std::abs(pixel.g - reference.g) <= 5 &&
                  std::abs(pixel.b - reference.b) <= 5, "RGB region border tolerance");
            chroma |= pixel.r != pixel.b || pixel.g != pixel.b;
          }
      check(chroma == color, "Color planes or grayscale expansion");
    }
}
}

int main()
{
  G_TRY {
    factories(IW44Image::GRAY);
    factories(IW44Image::COLOR);
    headers(IW44Image::GRAY);
    headers(IW44Image::COLOR);
    GP<ByteStream> gray = encode(IW44Image::GRAY), rgb = encode(IW44Image::COLOR);
    decode(gray, IW44Image::GRAY, false);
    decode(gray, IW44Image::COLOR, false);
    decode(rgb, IW44Image::COLOR, true);
    rgb->seek(0);
    expect_error([&] {
      IW44Image::create_decode(IW44Image::GRAY)->decode_iff(*IFFByteStream::create(rgb));
    }, "IW44Image.corrupt_BM44");
  } G_CATCH(ex) {
    ex.perror();
    return 1;
  } G_ENDCATCH;
  std::puts("PASS IW44 progressive forms, header sequence, memory and regional decoding");
  return 0;
}

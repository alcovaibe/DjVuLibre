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

// The reference streams were produced by the staged 8-bit conversion in
// 2812364. Cross a 32x32 block boundary in both axes and use padded masks.
unsigned int chunk_signature(const GP<IW44Image> &encoder)
{
  GP<ByteStream> bytes = ByteStream::create();
  IWEncoderParms params;
  params.slices = 55;
  encoder->encode_chunk(bytes, params);
  params.slices = 105;
  encoder->encode_chunk(bytes, params);
  encoder->close_codec();
  unsigned int hash = 2166136261u;
  bytes->seek(0);
  for (long i = 0, end = bytes->size(); i < end; ++i)
    hash = (hash ^ bytes->read8()) * 16777619u;
  return hash;
}

void empty_pixmaps()
{
  // Empty color sources retain their shape when no blocks are allocated.
  const unsigned dimensions[][2] = {{0, 0}, {0, 1}, {1, 0}};
  for (const auto &size : dimensions)
    {
      GP<GPixmap> pixels = GPixmap::create(size[1], size[0]);
      GP<IW44Image> image = IW44Image::create_encode(*pixels);
      check(image->get_width() == int(size[0]) && image->get_height() == int(size[1]),
            "Empty pixmap dimensions");
    }
}

void source_planes()
{
  const int w = 35, h = 33;
  GP<GBitmap> bm = GBitmap::create(h, w, 2), mask = GBitmap::create(h, w, 3);
  GP<GPixmap> pm = GPixmap::create(h, w);
  bm->set_grays(17);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x)
      {
        (*bm)[y][x] = (5*x + 7*y) % 17;
        (*mask)[y][x] = (x + 3*y) % 13 < 4;
        GPixel &pixel = (*pm)[y][x];
        pixel.r = (17*x + 11*y) & 255;
        pixel.g = (33*x + 21*y) & 255;
        pixel.b = (23*x + 9*y) & 255;
      }
  const IW44Image::CRCBMode modes[] = {
    IW44Image::CRCBnone, IW44Image::CRCBhalf, IW44Image::CRCBnormal, IW44Image::CRCBfull
  };
  const unsigned int expected[][5] = {
    {0x8039314bu, 0x82253dccu, 0x86d34006u, 0xa41cd824u, 0x7d1cee79u},
    {0x90746a4au, 0x1cb34c88u, 0x5675be37u, 0xf292cf41u, 0xa13e7e9fu}
  };
  for (int i = 0; i < 2; ++i)
    {
      GP<GBitmap> selected;
      if (i)
        selected = mask;
      check(chunk_signature(IW44Image::create_encode(*bm, selected)) == expected[i][0],
            "Gray level conversion and mask");
      int plane = 1;
      for (auto mode : modes)
        check(chunk_signature(IW44Image::create_encode(*pm, selected, mode)) == expected[i][plane++],
              "RGB channel conversion, polarity, subsampling and mask");
    }
}

// The factory imports the pixels and padded mask before returning. Neither
// source is part of the subsequent progressive coding session.
void detached_pixmap()
{
  const int w = 9, h = 7;
  auto pixels = GPixmap::create(h, w);
  auto mask = GBitmap::create(h, w, 3);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x)
      {
        GPixel &pixel = (*pixels)[y][x];
        pixel.r = 25*x;
        pixel.g = 33*y;
        pixel.b = 8*(x+y);
        (*mask)[y][x] = x == 3 && y == 2;
      }
  const auto image = IW44Image::create_encode(*pixels, mask, IW44Image::CRCBhalf);
  const auto reference = image->get_pixmap();
  const auto signature = chunk_signature(IW44Image::create_encode(*pixels, mask,
                                                                  IW44Image::CRCBhalf));
  pixels = nullptr;
  mask = nullptr;
  check(chunk_signature(image) == signature && !image->get_serial(),
        "Masked encoding after both sources have been released");
  const auto rendered = image->get_pixmap();
  check(rendered->rows() == h && rendered->columns() == w, "Masked pixmap dimensions");
  for (int y = 0; y < h; ++y)
    check(!std::memcmp((*rendered)[y], (*reference)[y], w * sizeof(GPixel)),
          "Masked pixels after closing the encoding session");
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

// The encoder factory also accepts compressed input. Starting an encoder
// after decode_chunk must open fresh coding planes even without a close.
GP<ByteStream> transcode(const GP<ByteStream> &file, bool close_first)
{
  file->seek(0);
  const auto iff = IFFByteStream::create(file);
  GUTF8String id;
  check(iff->get_chunk(id) && id == "FORM:PM44", "Mixed session color form");
  const auto image = IW44Image::create_encode(IW44Image::COLOR);
  for (int i = 0; i < 2; ++i)
    {
      check(iff->get_chunk(id) && id == "PM44", "Mixed session progressive input");
      image->decode_chunk(iff->get_bytestream());
      iff->close_chunk();
    }
  iff->seek_close_chunk();
  check(image->get_serial() == 2, "Two decoded chunks before re-encoding");
  if (close_first)
    image->close_codec();
  const auto output = ByteStream::create();
  IWEncoderParms params;
  params.slices = 80;
  image->encode_chunk(output, params);
  check(image->get_serial() == 1 && output->size() > 9, "Restart the output sequence at zero");
  image->close_codec();
  check(!image->get_serial() && image->get_width() == 19, "Close both codecs and keep maps");
  output->seek(0);
  return output;
}

void mixed_session(const GP<ByteStream> &rgb)
{
  const auto reference = transcode(rgb, true);
  const auto direct = transcode(rgb, false);
  check(direct->size() == reference->size(), "Mixed session payload size");
  for (long i = 0, end = direct->size(); i < end; ++i)
    check(direct->read8() == reference->read8(), "Mixed session encoded bytes");
}

void reopen(const GP<ByteStream> &file, IW44Image &decoder)
{
  file->seek(0);
  decoder.decode_iff(*IFFByteStream::create(file));
}

void reuse_decoder(const GP<ByteStream> &rgb, const GP<ByteStream> &gray)
{
  GP<IW44Image> image = IW44Image::create_decode(IW44Image::COLOR);
  GP<IW44Image> reference = IW44Image::create_decode(IW44Image::COLOR);
  reopen(gray, *reference);
  reopen(rgb, *image);
  const unsigned int color_bytes = image->get_memory_usage();
  reopen(gray, *image);
  check(image->get_memory_usage() == reference->get_memory_usage() &&
        image->get_percent_memory() == reference->get_percent_memory(),
        "A grayscale session must release both old chroma maps");
  GP<GPixmap> pixels = image->get_pixmap(), expected = reference->get_pixmap();
  for (int y = 0; y < 13; ++y)
    check(!std::memcmp((*pixels)[y], (*expected)[y], 19 * sizeof(GPixel)),
          "Grayscale pixels on a reused color decoder");
  reopen(rgb, *image);
  check(image->get_memory_usage() == color_bytes && !image->get_serial(),
        "Color sessions can restart after grayscale");
}

// Simulate an I/O failure after all maps have been allocated and the
// arithmetic decoder starts reading its payload.
class InterruptedChunk : public ByteStream::Wrapper
{
public:
  explicit InterruptedChunk(const GP<ByteStream> &data) : Wrapper(data) {}
  size_t read(void *buffer, size_t count) override
  {
    if (count && tell() == 9)
      G_THROW("Interrupted IW44 payload");
    return Wrapper::read(buffer, count);
  }
};

void retry_first_chunk(IW44Image::ImageType type)
{
  GP<IW44Image> image = IW44Image::create_decode(type);
  const unsigned int empty = image->get_memory_usage();
  unsigned char header[] = {0, 0, 1, 2, 0, 4, 0, 5, 0};
  if (type == IW44Image::GRAY)
    header[2] |= 0x80;
  GP<ByteStream> data = ByteStream::create(header, sizeof(header));
  GP<ByteStream> interrupted = new InterruptedChunk(data);
  expect_error([&] { image->decode_chunk(interrupted); }, "Interrupted IW44 payload");
  check(!image->get_serial() && !image->get_width() && !image->get_height() &&
        image->get_memory_usage() == empty, "Incomplete first chunk retained planes");
  data->seek(0);
  check(image->decode_chunk(data) == 0 && image->get_serial() == 1 &&
        image->get_width() == 4 && image->get_height() == 5,
        "Retry after interrupted IW44 payload");
  image->close_codec();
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
    empty_pixmaps();
    source_planes();
    detached_pixmap();
    factories(IW44Image::GRAY);
    factories(IW44Image::COLOR);
    headers(IW44Image::GRAY);
    headers(IW44Image::COLOR);
    GP<ByteStream> gray = encode(IW44Image::GRAY), rgb = encode(IW44Image::COLOR);
    mixed_session(rgb);
    reuse_decoder(rgb, gray);
    retry_first_chunk(IW44Image::GRAY);
    retry_first_chunk(IW44Image::COLOR);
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

// Use only small, valid encoder output. A second build lowers the ceilings
// so boundary and refusal paths can be tested without large allocations.
#include "config.h"
#include "ByteStream.h"
#include "DecodeLimits.h"
#include "DjVuText.h"
#include "IFFByteStream.h"
#include "GBitmap.h"
#include "GPixmap.h"
#include "IW44Image.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HAVE_JPEG
extern "C" {
# include <jpeglib.h>
}
#endif

static void check(bool ok, const char *why)
{
  if (!ok)
    G_THROW(why);
}

static void iw44_case(IW44Image::ImageType type, int w, int h, int blocks)
{
  GP<IW44Image> encoder;
  if (type == IW44Image::GRAY)
    encoder = IW44Image::create_encode(*GBitmap::create(h, w));
  else
    encoder = IW44Image::create_encode(*GPixmap::create(h, w, &GPixel::WHITE));
  GP<ByteStream> stream = ByteStream::create();
  IWEncoderParms params;
  params.slices = 32;
  encoder->encode_chunk(stream, params);
  stream->seek(0);
  GP<IW44Image> decoder = IW44Image::create_decode(type);
  bool rejected = false;
  G_TRY
    {
      decoder->decode_chunk(stream);
    }
  G_CATCH(ex)
    if (strcmp(ex.get_cause(), "IW44Image: invalid dimensions or block limit exceeded"))
      G_RETHROW;
    rejected = true;
  G_ENDCATCH
  check(rejected == (blocks > DJVU_MAX_IW44_BLOCKS), "Wrong IW44 budget decision");
  check(decoder->get_width() == (rejected ? 0 : w) &&
        decoder->get_height() == (rejected ? 0 : h), "Unexpected IW44 map");
}

static void test_iw44()
{
  for (int color = 0; color <= 1; ++color)
    {
      IW44Image::ImageType type = color ? IW44Image::COLOR : IW44Image::GRAY;
      iw44_case(type, 32, 96, 3);
      iw44_case(type, 64, 64, 4);
      iw44_case(type, 32, 129, 5);
      iw44_case(type, 33, 65, 6);
      iw44_case(type, 65, 33, 6);
      iw44_case(type, 128, 32, 4);
    }
  printf("PASS: IW44 gray and color, padded block limit %u\n",
         (unsigned)DJVU_MAX_IW44_BLOCKS);
}

static void text_case(bool compressed, int lines, int last_words)
{
  GP<DjVuText> source = DjVuText::create();
  source->txt = DjVuTXT::create();
  DjVuTXT::Zone &page = source->txt->page_zone;
  page.rect = GRect(0, 0, 128, 64);
  GUTF8String &text = source->txt->textUTF8;
  const int zones = 1 + lines + (lines - 1) + last_words;
  for (int i = 0; i < lines; ++i)
    {
      DjVuTXT::Zone *line = page.append_child();
      line->ztype = DjVuTXT::LINE;
      line->text_start = text.length();
      line->rect = GRect(0, 40 - 20*i, 128, 16);
      const int words = (i == lines - 1) ? last_words : 1;
      for (int j = 0; j < words; ++j)
        {
          if (j)
            text += " ";
          DjVuTXT::Zone *word = line->append_child();
          word->ztype = DjVuTXT::WORD;
          word->text_start = text.length();
          word->text_length = 1;
          word->rect = GRect(j*16, 40 - 20*i, 8, 16);
          text += "x";
        }
      text += "\n";
      line->text_length = text.length() - line->text_start;
    }
  page.text_length = text.length();
  GP<ByteStream> stream = ByteStream::create();
  if (compressed)
    source->encode(stream);
  else
    {
      GP<IFFByteStream> iff = IFFByteStream::create(stream);
      iff->put_chunk("TXTa");
      source->txt->encode(iff->get_bytestream());
      iff->close_chunk();
    }
  stream->seek(0);
  GP<DjVuText> result = DjVuText::create();
  bool rejected = false;
  G_TRY
    {
      result->decode(stream);
    }
  G_CATCH(ex)
    if (strcmp(ex.get_cause(), "DjVuText: text zone limit exceeded"))
      G_RETHROW;
    rejected = true;
  G_ENDCATCH
  check(rejected == (zones > DJVU_MAX_TEXT_ZONES), "Wrong zone budget decision");
  check(result->txt && result->txt->page_zone.children.size() == (rejected ? 0 : lines),
        "Unexpected text tree after decode");
  if (!rejected)
    {
      const GList<DjVuTXT::Zone> &children = result->txt->page_zone.children;
      check(result->txt->textUTF8 == text &&
            children[children.lastpos()].children.size() == last_words,
            "Unexpected decoded text or word count");
    }
}

static void test_text()
{
  for (int compressed = 0; compressed <= 1; ++compressed)
    {
      text_case(compressed, 1, 1);
      text_case(compressed, 2, 1);
      text_case(compressed, 2, 2);
      text_case(compressed, 1, 6);
      text_case(compressed, 2, 1);
    }
  printf("PASS: TXTa and TXTz, shared tree limit %u\n",
         (unsigned)DJVU_MAX_TEXT_ZONES);
}

#ifdef HAVE_JPEG
// Generate ordinary baseline and progressive JPEGs using the linked library.
static GP<ByteStream> jpeg_sample(unsigned w, unsigned h, bool gray, bool progressive)
{
  FILE *file = tmpfile();
  check(file != 0, "Could not create temporary JPEG");
  struct jpeg_compress_struct info;
  struct jpeg_error_mgr errors;
  info.err = jpeg_std_error(&errors);
  jpeg_create_compress(&info);
  jpeg_stdio_dest(&info, file);
  info.image_width = w;
  info.image_height = h;
  info.input_components = gray ? 1 : 3;
  info.in_color_space = gray ? JCS_GRAYSCALE : JCS_RGB;
  jpeg_set_defaults(&info);
  if (progressive)
    jpeg_simple_progression(&info);
  jpeg_start_compress(&info, TRUE);
  JSAMPLE pixels[65 * 3] = {0};
  JSAMPROW row = pixels;
  check(w <= 65, "JPEG test row too long");
  // Distinct channels expose RGB/BGR swaps and missing gray expansion.
  const JSAMPLE rgb[] = {168, 84, 36};
  for (unsigned i=0; i<w * info.input_components; ++i)
    pixels[i] = gray ? 124 : rgb[i % 3];
  while (info.next_scanline < info.image_height)
    jpeg_write_scanlines(&info, &row, 1);
  jpeg_finish_compress(&info);
  jpeg_destroy_compress(&info);
  rewind(file);
  return ByteStream::create(file, "rb", true);
}

static void jpeg_case(unsigned w, unsigned h, bool gray, bool progressive)
{
  GP<ByteStream> stream = jpeg_sample(w, h, gray, progressive);
  GP<GPixmap> image = GPixmap::create();
  bool rejected = false;
  G_TRY
    {
      image->init(*stream);
    }
  G_CATCH(ex)
    if (strcmp(ex.get_cause(), "JPEGDecoder: invalid dimensions or pixel limit exceeded"))
      G_RETHROW;
    rejected = true;
  G_ENDCATCH
  check(rejected == (w * h > DJVU_MAX_JPEG_PIXELS), "Wrong JPEG budget decision");
  check(image->columns() == (rejected ? 0 : w) &&
        image->rows() == (rejected ? 0 : h), "Unexpected JPEG output dimensions");
  // Allow for rounding in the JPEG colour conversion and quantization.
  for (unsigned y=0; y<image->rows(); ++y)
    for (unsigned x=0; x<image->columns(); ++x)
      {
        const GPixel &pixel = (*image)[y][x];
        check(abs(pixel.r - (gray ? 124 : 168)) <= 3 &&
              abs(pixel.g - (gray ? 124 : 84)) <= 3 &&
              abs(pixel.b - (gray ? 124 : 36)) <= 3, "Unexpected JPEG pixel");
      }
}

static void test_jpeg()
{
  for (int gray = 0; gray <= 1; ++gray)
    for (int progressive = 0; progressive <= 1; ++progressive)
      {
        jpeg_case(63, 65, gray, progressive);
        jpeg_case(64, 64, gray, progressive);
        jpeg_case(17, 241, gray, progressive); // 4,097 pixels
        jpeg_case(65, 64, gray, progressive);
        jpeg_case(64, 65, gray, progressive);
        jpeg_case(64, 64, gray, progressive);
      }
  printf("PASS: baseline and progressive JPEG, pixel limit %u\n",
         (unsigned)DJVU_MAX_JPEG_PIXELS);
}
#endif

int main()
{
  G_TRY
    {
      test_iw44();
      test_text();
#ifdef HAVE_JPEG
      test_jpeg();
#else
      puts("SKIP: JPEG support is disabled");
#endif
    }
  G_CATCH(ex)
    ex.perror();
    return 1;
  G_ENDCATCH
  return 0;
}

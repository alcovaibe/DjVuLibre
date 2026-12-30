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
#include <string.h>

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

int main()
{
  G_TRY
    {
      test_iw44();
      test_text();
    }
  G_CATCH(ex)
    ex.perror();
    return 1;
  G_ENDCATCH
  return 0;
}

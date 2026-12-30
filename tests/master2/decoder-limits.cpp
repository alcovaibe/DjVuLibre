// Use only small, valid encoder output. A second build lowers the ceilings
// so boundary and refusal paths can be tested without large allocations.
#include "config.h"
#include "ByteStream.h"
#include "DecodeLimits.h"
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

int main()
{
  G_TRY
    {
      test_iw44();
    }
  G_CATCH(ex)
    ex.perror();
    return 1;
  G_ENDCATCH
  return 0;
}

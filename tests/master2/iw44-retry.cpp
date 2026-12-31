// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone allocation failure test for static builds. See dependencies.md.
// The executable owns the allocation hooks. They never enter libdjvulibre.
#include "config.h"
#include "ByteStream.h"
#include "GBitmap.h"
#include "GPixmap.h"
#include "IW44Image.h"
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>

namespace {
size_t plane_size;
int countdown;
int live;
bool any_size;
}

void *operator new(size_t size)
{
  if (countdown && (any_size || size == plane_size) && !--countdown)
    throw std::bad_alloc();
  if (void *p = std::malloc(size ? size : 1))
    {
      ++live;
      return p;
    }
  throw std::bad_alloc();
}

void operator delete(void *p) noexcept
{
  if (p)
    --live;
  std::free(p);
}

void *operator new[](size_t size) { return ::operator new(size); }
void operator delete[](void *p) noexcept { ::operator delete(p); }

#if defined(__cpp_sized_deallocation)
void operator delete(void *p, size_t) noexcept { ::operator delete(p); }
void operator delete[](void *p, size_t) noexcept { ::operator delete[](p); }
#endif

// A zero-slice 4 x 5 first chunk isolates creation of the maps and
// arithmetic decoder. No stream contents change between attempts.
static bool decoder_retry(IW44Image::ImageType type)
{
  const bool color = type == IW44Image::COLOR;
  const unsigned char header[] = {0, 0, static_cast<unsigned char>(color ? 1 : 0x81),
                                  2, 0, 4, 0, 5, 0};
  auto input = ByteStream::create(header, sizeof(header));
  const int begin = live;
  {
    auto image = IW44Image::create_decode(type);
    for (int i = 0; i < 100; ++i)
      {
        input->seek(0);
        image->decode_chunk(input);
        image->close_codec();
      }
  }
  const int remaining = live - begin;
  int failures = 0, violations = 0;
  bool complete = false;
  any_size = true;
  for (int attempt = 1; attempt <= 64; ++attempt)
    {
      auto image = IW44Image::create_decode(type);
      const unsigned empty = image->get_memory_usage();
      const int before = live;
      input->seek(0);
      countdown = attempt;
      try
        {
          image->decode_chunk(input);
          countdown = 0;
          complete = true;
          break;
        }
      catch (const std::bad_alloc &)
        {
          countdown = 0;
          ++failures;
          if (live != before || image->get_memory_usage() != empty ||
              image->get_serial() || image->get_width() || image->get_height())
            {
              ++violations;
              continue;
            }
        }
      input->seek(0);
      image->decode_chunk(input);
      if (image->get_serial() != 1 || image->get_width() != 4 || image->get_height() != 5)
        ++violations;
    }
  any_size = false;
  std::printf("%s after 100 sessions: %d outstanding, %d injected failures, %d violations\n",
              color ? "PM44" : "BM44", remaining, failures, violations);
  return complete && failures && !remaining && !violations && live == begin;
}

int main(int argc, char **argv)
{
  if (argc != 2 || !(plane_size = std::strtoul(argv[1], nullptr, 10)))
    {
      std::fprintf(stderr, "Expected the size of IW44Image::Codec::Encode\n");
      return 2;
    }
  GP<GPixmap> image = GPixmap::create(13, 19, &GPixel::BLUE);
  IWEncoderParms params;
  params.slices = 55;
  std::string reference;
  for (int plane = 0; plane <= 3; ++plane)
    {
      auto encoder = IW44Image::create_encode(*image, 0, IW44Image::CRCBfull);
      GP<ByteStream> out = ByteStream::create();
      if (plane)
        {
          countdown = plane;
          try
            {
              encoder->encode_chunk(out, params);
              return 3;
            }
          catch (const std::bad_alloc &)
            {
              if (countdown || out->size() || encoder->get_serial()) return 4;
            }
        }
      encoder->encode_chunk(out, params);
      std::string bytes(out->size(), '\0');
      out->seek(0);
      if (bytes.empty() || out->readall(&bytes[0], bytes.size()) != bytes.size())
        return 5;
      if (!plane) reference = bytes;
      if (reference != bytes)
        {
          std::fprintf(stderr, "IW44 retry differs after failure at plane %d\n", plane);
          return 1;
        }
    }
  std::puts("PASS IW44 first chunk after allocation failure on each plane");
  const bool gray = decoder_retry(IW44Image::GRAY);
  const bool color = decoder_retry(IW44Image::COLOR);
  return gray && color ? 0 : 6;
}

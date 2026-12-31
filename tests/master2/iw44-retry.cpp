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
}

void *operator new(size_t size)
{
  if (countdown && size == plane_size && !--countdown)
    throw std::bad_alloc();
  if (void *p = std::malloc(size ? size : 1)) return p;
  throw std::bad_alloc();
}

void operator delete(void *p) noexcept
{
  std::free(p);
}

#if defined(__cpp_sized_deallocation)
void operator delete(void *p, size_t) noexcept
{
  std::free(p);
}
#endif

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
  return 0;
}

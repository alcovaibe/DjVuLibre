/* Use the installed codec profile for both make check and the MSVC kit. */
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <jpeglib.h>
#include <tiffio.h>
#include <zlib.h>

#if JPEG_LIB_VERSION != 62 || LIBJPEG_TURBO_VERSION_NUMBER != 3002002
# error Expected libjpeg-turbo 3.2.2 with the IJG 6b API
#endif
#if TIFFLIB_MAJOR_VERSION != 4 || TIFFLIB_MINOR_VERSION != 7 || TIFFLIB_MICRO_VERSION != 2
# error Expected libtiff 4.7.2
#endif
#if ZLIB_VERNUM != 0x1400
# error Expected zlib 1.4
#endif

int main(void)
{
  struct jpeg_decompress_struct jpeg;
  struct jpeg_error_mgr errors;
  jpeg.err = jpeg_std_error(&errors);
  jpeg_create_decompress(&jpeg);
  jpeg_destroy_decompress(&jpeg);
  if (strcmp(zlibVersion(), ZLIB_VERSION) ||
      strcmp(TIFFGetVersion(), TIFFLIB_VERSION_STR) ||
      !TIFFIsCODECConfigured(COMPRESSION_JPEG) ||
      !TIFFIsCODECConfigured(COMPRESSION_ADOBE_DEFLATE))
    {
      fputs("Unexpected library version or missing TIFF codec\n", stderr);
      return 1;
    }
  puts("PASS JPEG API 62, libtiff 4.7.2 with JPEG and Deflate, zlib 1.4");
  return 0;
}

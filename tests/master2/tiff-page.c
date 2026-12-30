/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Native check of the embedded TIFF converter, with no external PDF reader. */
#include "tiff2pdf.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#ifdef HAVE_TIFF2PDF
static int unknown_paper;

static void warning(const char *module, const char *format, va_list args)
{
    char message[128];
    (void)module;
    vsnprintf(message, sizeof(message), format, args);
    if (strstr(message, "Unknown paper size UNKNOWN"))
        ++unknown_paper;
}

/* One 16x16 tile cropped on both sides. The uncompressed samples contain
 * no NUL bytes, allowing the entire PDF to be checked as text. */
static int make_tile(const char *path)
{
    unsigned char pixels[256];
    TIFF *image = TIFFOpen(path, "w");
    int ok;
    if (!image)
        return 0;
    memset(pixels, 103, sizeof(pixels));
    TIFFSetField(image, TIFFTAG_IMAGEWIDTH, 12);
    TIFFSetField(image, TIFFTAG_IMAGELENGTH, 8);
    TIFFSetField(image, TIFFTAG_TILEWIDTH, 16);
    TIFFSetField(image, TIFFTAG_TILELENGTH, 16);
    TIFFSetField(image, TIFFTAG_SOFTWARE, "DjVu (test)");
    TIFFSetField(image, TIFFTAG_COPYRIGHT, "fallback author");
    TIFFSetField(image, TIFFTAG_DOCUMENTNAME, "tile title");
    TIFFSetField(image, TIFFTAG_IMAGEDESCRIPTION, "original subject");
    TIFFSetField(image, TIFFTAG_BITSPERSAMPLE, 8);
    TIFFSetField(image, TIFFTAG_SAMPLESPERPIXEL, 1);
    TIFFSetField(image, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_MINISBLACK);
    TIFFSetField(image, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    ok = TIFFWriteEncodedTile(image, 0, pixels, sizeof(pixels)) == sizeof(pixels);
    TIFFClose(image);
    return ok;
}

static int check_page(FILE *output)
{
    char pdf[8192];
    const char *xref, *trailer;
    unsigned long offset;
    size_t size;
    rewind(output);
    size = fread(pdf, 1, sizeof(pdf) - 1, output);
    pdf[size] = 0;
    xref = strstr(pdf, "xref\n0 ");
    trailer = strstr(pdf, "startxref\n");
    if (!xref || !trailer || sscanf(trailer, "startxref\n%lu", &offset) != 1 ||
        offset != (unsigned long)(xref - pdf))
        return 0;
    return strstr(pdf, "/MediaBox [0.0000 0.0000 144.0000 144.0000]") &&
           strstr(pdf, "144.0000 0.0000 0.0000 96.0000 0.0000 24.0000 cm /Im1_1 Do") &&
           strstr(pdf, "/FitWindow true") && strstr(pdf, "/Interpolate true") &&
           strstr(pdf, "/Creator (DjVu \\(test\\))\n/Author (fallback author)\n"
                       "/Title (tile title)\n/Subject (override)\n/Keywords (one,two)\n") &&
           !strstr(pdf, "original subject");
}

#ifdef JPEG_SUPPORT
/* Two strips, each containing two 8x8 blocks. A single PDF JPEG stream
 * needs one full-height frame, a restart interval and a restart marker. */
static int check_jpeg_strips(const char *path)
{
    static const unsigned char frame[] = {0xff, 0xc0, 0, 11, 8, 0, 16, 0, 16};
    static const unsigned char interval[] = {0xff, 0xdd, 0, 4, 0, 2};
    unsigned char strip[128], pdf[8192];
    TIFF *image = TIFFOpen(path, "w");
    FILE *output;
    int ok, frames = 0, intervals = 0, restarts = 0;
    size_t i, n;
    if (!image)
        return 0;
    TIFFSetField(image, TIFFTAG_IMAGEWIDTH, 16);
    TIFFSetField(image, TIFFTAG_IMAGELENGTH, 16);
    TIFFSetField(image, TIFFTAG_ROWSPERSTRIP, 8);
    TIFFSetField(image, TIFFTAG_BITSPERSAMPLE, 8);
    TIFFSetField(image, TIFFTAG_SAMPLESPERPIXEL, 1);
    TIFFSetField(image, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_MINISBLACK);
    TIFFSetField(image, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    TIFFSetField(image, TIFFTAG_COMPRESSION, COMPRESSION_JPEG);
    TIFFSetField(image, TIFFTAG_JPEGTABLESMODE, JPEGTABLESMODE_QUANT | JPEGTABLESMODE_HUFF);
    memset(strip, 32, sizeof(strip));
    ok = TIFFWriteEncodedStrip(image, 0, strip, sizeof(strip)) == sizeof(strip);
    memset(strip, 190, sizeof(strip));
    ok = ok && TIFFWriteEncodedStrip(image, 1, strip, sizeof(strip)) == sizeof(strip);
    TIFFClose(image);
    image = TIFFOpen(path, "r");
    output = tmpfile();
    ok = ok && image && output && !tiff2pdf(image, output, 0, NULL, NULL);
    if (image)
        TIFFClose(image);
    if (!output)
        return 0;
    rewind(output);
    n = fread(pdf, 1, sizeof(pdf), output);
    fclose(output);
    for (i = 0; i + sizeof(frame) <= n; ++i) {
        frames += !memcmp(pdf + i, frame, sizeof(frame));
        intervals += !memcmp(pdf + i, interval, sizeof(interval));
        restarts += pdf[i] == 0xff && pdf[i+1] == 0xd0;
    }
    return ok && frames == 1 && intervals == 1 && restarts == 1;
}
#endif

int main(int argc, char **argv)
{
    char paper[] = "unknown";
    const char *options[] = {"tiff2pdf", "-p", paper, "-w", "2", "-l", "2",
                             "-Ffbd", "-soverride", "-k", "one,two",
                             "-e", "20261230000000", "--", NULL};
    TIFFErrorHandler old;
    TIFF *input;
    FILE *output;
    int ok;
    if (argc != 2 || !make_tile(argv[1]))
        return 1;
    input = TIFFOpen(argv[1], "r");
    output = tmpfile();
    old = TIFFSetWarningHandler(warning);
    ok = input && output && !tiff2pdf(input, output, sizeof(options) / sizeof(*options) - 1,
                                     options, NULL) && unknown_paper == 1 && check_page(output);
    TIFFSetWarningHandler(old);
    if (input)
        TIFFClose(input);
    if (output)
        fclose(output);
    remove(argv[1]);
    puts(ok ? "PASS TIFF tile, page options and PDF xref" : "FAIL TIFF page conversion");
#ifdef JPEG_SUPPORT
    if (ok && TIFFIsCODECConfigured(COMPRESSION_JPEG)) {
        ok = check_jpeg_strips(argv[1]);
        remove(argv[1]);
        puts(ok ? "PASS JPEG strip frame and restart markers" : "FAIL JPEG strips");
    }
#endif
    return !ok;
}
#else
int main(void)
{
    puts("SKIP built without TIFF to PDF support");
    return 0;
}
#endif

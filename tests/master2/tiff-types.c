/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Compare ddjvu's two raw TIFF strips with its PPM for the same page. */
#include "tiff2pdf.h"
#include <stdio.h>
#include <string.h>

#if HAVE_TIFF
static int check_page(TIFF *image, FILE *ppm)
{
    static const char header[] = "P6\n57 97\n255\n";
    char magic[sizeof(header) - 1];
    uint32_t width, height, rows, y;
    uint16_t bits, samples, codec;
    uint64_t *counts;
    uint8_t actual[57 * 3], expected[57 * 3];

    if (!TIFFGetField(image, TIFFTAG_IMAGEWIDTH, &width) || width != 57 ||
        !TIFFGetField(image, TIFFTAG_IMAGELENGTH, &height) || height != 97 ||
        !TIFFGetField(image, TIFFTAG_BITSPERSAMPLE, &bits) || bits != 8 ||
        !TIFFGetField(image, TIFFTAG_SAMPLESPERPIXEL, &samples) || samples != 3 ||
        !TIFFGetField(image, TIFFTAG_COMPRESSION, &codec) || codec != COMPRESSION_NONE ||
        !TIFFGetField(image, TIFFTAG_ROWSPERSTRIP, &rows) || rows != 64 ||
        TIFFNumberOfStrips(image) != 2 || TIFFScanlineSize(image) != sizeof(actual) ||
        !TIFFGetField(image, TIFFTAG_STRIPBYTECOUNTS, &counts) ||
        counts[0] != rows * sizeof(actual) || counts[1] != (height - rows) * sizeof(actual)) {
        fputs("Unexpected TIFF geometry, sample type or strip byte counts\n", stderr);
        return 1;
    }
    if (fread(magic, 1, sizeof(magic), ppm) != sizeof(magic) ||
        memcmp(magic, header, sizeof(magic))) {
        fputs("Unexpected PPM header\n", stderr);
        return 1;
    }
    for (y = 0; y < height; ++y) {
        if (TIFFReadScanline(image, actual, y, 0) != 1 ||
            fread(expected, 1, sizeof(expected), ppm) != sizeof(expected) ||
            memcmp(actual, expected, sizeof(actual))) {
            fprintf(stderr, "TIFF and PPM differ on row %u\n", (unsigned)y);
            return 1;
        }
    }
    return fgetc(ppm) != EOF || ferror(ppm) || !TIFFLastDirectory(image);
}
#endif

int main(int argc, char **argv)
{
#if HAVE_TIFF
    TIFF *image;
    FILE *ppm;
    int status;
    if (argc == 1) {
        puts("yes");
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--pdf")) {
#if HAVE_TIFF2PDF
        puts("yes");
#else
        puts("no");
#endif
        return 0;
    }
    if (argc != 3)
        return 2;
    image = TIFFOpen(argv[1], "r");
    if (!image)
        return 1;
    ppm = fopen(argv[2], "rb");
    if (!ppm)
        perror(argv[2]);
    status = !ppm || check_page(image, ppm);
    if (ppm)
        fclose(ppm);
    TIFFClose(image);
    return status;
#else
    (void)argv;
    puts("no");
    return argc != 1;
#endif
}

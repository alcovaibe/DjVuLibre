/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Give the embedded converter an ordinary TIFF independently of ddjvu. */
#include "tiff2pdf.h"

#ifndef HAVE_TIFF2PDF
#error "Run this test with a TIFF-enabled build"
#endif

#include <stdint.h>
#include <string.h>

/* Opaque RGBA is also valid premultiplied RGBA. Label a copy accordingly. */
static int associate_alpha(const char *file)
{
    uint16_t alpha = EXTRASAMPLE_ASSOCALPHA;
    TIFF *image = TIFFOpen(file, "r+");
    int ok;
    if (!image)
        return 1;
    ok = TIFFSetField(image, TIFFTAG_EXTRASAMPLES, 1, &alpha) && TIFFRewriteDirectory(image);
    TIFFClose(image);
    return !ok;
}

/* Six tiles include a partial column, row and corner. */
static int tiles(const char *file, int mono, uint16_t compression, int orientation)
{
    unsigned char pixels[16 * 16 * 3];
    int i, ok = 1;
    TIFF *image = TIFFOpen(file, "w");
    if (!image)
        return 1;
    TIFFSetField(image, TIFFTAG_IMAGEWIDTH, 39);
    TIFFSetField(image, TIFFTAG_IMAGELENGTH, 25);
    TIFFSetField(image, TIFFTAG_TILEWIDTH, 16);
    TIFFSetField(image, TIFFTAG_TILELENGTH, 16);
    TIFFSetField(image, TIFFTAG_BITSPERSAMPLE, mono ? 1 : 8);
    TIFFSetField(image, TIFFTAG_SAMPLESPERPIXEL, mono ? 1 : 3);
    TIFFSetField(image, TIFFTAG_PHOTOMETRIC, mono ? PHOTOMETRIC_MINISBLACK : PHOTOMETRIC_RGB);
    TIFFSetField(image, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    TIFFSetField(image, TIFFTAG_COMPRESSION, compression);
    if (orientation) {
        TIFFSetField(image, TIFFTAG_ORIENTATION, orientation);
        TIFFSetField(image, TIFFTAG_RESOLUTIONUNIT, RESUNIT_INCH);
        TIFFSetField(image, TIFFTAG_XRESOLUTION, 72.0);
        TIFFSetField(image, TIFFTAG_YRESOLUTION, 72.0);
    }
    for (i = 0; i < 6; ++i) {
        int j;
        for (j = 0; j < (int)sizeof(pixels); ++j)
            pixels[j] = (unsigned char)(13 * j + 31 * i);
        if (TIFFWriteEncodedTile(image, i, pixels, TIFFTileSize(image)) < 0)
            ok = 0;
    }
    TIFFClose(image);
    return !ok;
}

/* Two complete tiles in each of the R, G and B planes. */
static int planar_tiles(const char *file)
{
    unsigned char pixels[16 * 16];
    int i, ok = 1;
    TIFF *image = TIFFOpen(file, "w");
    if (!image)
        return 1;
    TIFFSetField(image, TIFFTAG_IMAGEWIDTH, 32);
    TIFFSetField(image, TIFFTAG_IMAGELENGTH, 16);
    TIFFSetField(image, TIFFTAG_TILEWIDTH, 16);
    TIFFSetField(image, TIFFTAG_TILELENGTH, 16);
    TIFFSetField(image, TIFFTAG_BITSPERSAMPLE, 8);
    TIFFSetField(image, TIFFTAG_SAMPLESPERPIXEL, 3);
    TIFFSetField(image, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_RGB);
    TIFFSetField(image, TIFFTAG_PLANARCONFIG, PLANARCONFIG_SEPARATE);
    for (i = 0; i < 6; ++i) {
        memset(pixels, 10 + 20 * i, sizeof(pixels));
        if (TIFFWriteEncodedTile(image, i, pixels, sizeof(pixels)) < 0)
            ok = 0;
    }
    TIFFClose(image);
    return !ok;
}

static int jpeg_strips(const char *file, int height, int tables)
{
    unsigned char row[48 * 3];
    int i, ok = 1;
    TIFF *image = TIFFOpen(file, "w");
    if (!image)
        return 1;
    TIFFSetField(image, TIFFTAG_IMAGEWIDTH, 48);
    TIFFSetField(image, TIFFTAG_IMAGELENGTH, height);
    TIFFSetField(image, TIFFTAG_ROWSPERSTRIP, 16);
    TIFFSetField(image, TIFFTAG_BITSPERSAMPLE, 8);
    TIFFSetField(image, TIFFTAG_SAMPLESPERPIXEL, 3);
    TIFFSetField(image, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    TIFFSetField(image, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_YCBCR);
    TIFFSetField(image, TIFFTAG_YCBCRSUBSAMPLING, 2, 2);
    TIFFSetField(image, TIFFTAG_COMPRESSION, COMPRESSION_JPEG);
    TIFFSetField(image, TIFFTAG_JPEGTABLESMODE, tables);
    TIFFSetField(image, TIFFTAG_JPEGCOLORMODE, JPEGCOLORMODE_RGB);
    for (i = 0; i < height; ++i) {
        int j;
        unsigned char value = 40 + 80 * ((i / 16) % 3);
        memset(row, value, sizeof(row));
        if (height != 41) {
            for (j = 0; j < 48; ++j) {
                row[j * 3] += 24;
                row[j * 3 + 2] -= 16;
            }
        }
        if (TIFFWriteScanline(image, row, i, 0) < 0)
            ok = 0;
    }
    TIFFClose(image);
    return !ok;
}

int main(int argc, char **argv)
{
    TIFF *input;
    FILE *output;
    int status;
    if (argc < 3)
        return 2;
    if (strcmp(argv[1], "--associate") == 0)
        return associate_alpha(argv[2]);
    if (strcmp(argv[1], "--rgb-tiles") == 0)
        return tiles(argv[2], 0, COMPRESSION_NONE, 0);
    if (strcmp(argv[1], "--mono-tiles") == 0)
        return tiles(argv[2], 1, COMPRESSION_NONE, 0);
    if (strcmp(argv[1], "--zip-tiles") == 0)
        return tiles(argv[2], 0, COMPRESSION_ADOBE_DEFLATE, argc >= 4 ? atoi(argv[3]) : 1);
    if (strcmp(argv[1], "--jpeg-tiles") == 0)
        return tiles(argv[2], 0, COMPRESSION_JPEG, 1);
    if (strcmp(argv[1], "--planar-tiles") == 0)
        return planar_tiles(argv[2]);
    if (strcmp(argv[1], "--jpeg-strips") == 0)
        return jpeg_strips(argv[2], argc >= 4 ? atoi(argv[3]) : 41,
                           argc >= 5 ? atoi(argv[4]) : (JPEGTABLESMODE_QUANT | JPEGTABLESMODE_HUFF));
    input = TIFFOpen(argv[1], "r");
    if (!input)
        return 1;
    output = fopen(argv[2], "wb");
    if (!output) {
        TIFFClose(input);
        return 1;
    }
    status = tiff2pdf(input, output, argc - 2, (const char **)(argv + 2), NULL);
    TIFFClose(input);
    return fclose(output) ? 1 : status;
}

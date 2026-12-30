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

int main(int argc, char **argv)
{
    TIFF *input;
    FILE *output;
    int status;
    if (argc < 3)
        return 2;
    if (strcmp(argv[1], "--associate") == 0)
        return associate_alpha(argv[2]);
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

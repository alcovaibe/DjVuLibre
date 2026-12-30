// SPDX-License-Identifier: GPL-2.0-or-later
// Compile this test alone to exercise both file-local decisions without
// exposing the matcher internals through a production header.
#include "../../tools/jb2cmp/frames.cpp"
#include <stdio.h>

static int check_neighbors()
{
    const byte shades[] = {0, 1, 255};
    int checked = 0;
    for (int mask = 0; mask < 19683; ++mask) // three choices per pixel
    {
        byte p[9];
        int digits = mask;
        for (int i = 0; i < 9; ++i, digits /= 3)
            p[i] = shades[digits % 3];
        const int edges = !!p[1] + !!p[3] + !!p[5] + !!p[7];
        // Straight pairs always stay connected. A filled corner makes
        // a 2x2 square with a nonwhite center and an adjacent pair.
        const bool square = (p[0] && p[1] && p[3]) || (p[2] && p[1] && p[5]) ||
                            (p[6] && p[7] && p[3]) || (p[8] && p[7] && p[5]);
        // A complete row or column on the occupied side replaces the
        // center for one or three neighbors. Only the pixel transform
        // can keep a center with just one neighbor.
        const bool side = (p[0] && p[1] && p[2]) || (p[6] && p[7] && p[8]) ||
                          (p[0] && p[3] && p[6]) || (p[2] && p[5] && p[8]);
        bool expected = true;
        if (edges == 2)
            expected = !square;
        if (edges == 1 || edges == 3)
        {
            // With three neighbors only the side opposite the gap matters.
            if (edges == 1)
                expected = !side;
            else if (!p[1] || !p[7])
                expected = !((p[1] && p[0] && p[2]) || (p[7] && p[6] && p[8]));
            else
                expected = !((p[3] && p[0] && p[6]) || (p[5] && p[2] && p[8]));
        }
        const int keep = donut_connectivity_test(p + 1, p + 4, p + 7);
        const byte pixel = donut_transform_pixel(p + 1, p + 4, p + 7);
        if (keep != (edges != 1 && expected) || pixel != (p[4] && expected))
        {
            fprintf(stderr, "Neighborhood %d gave connectivity %d, pixel %d\n",
                    mask, keep, (int)pixel);
            return 1;
        }
        ++checked;
    }
    printf("Checked %d neighborhoods with zero to four neighbors\n", checked);
    return checked != 19683;
}

int main()
{
    if (check_neighbors())
        return 1;

    // The production matcher softens glyphs in place. Include a hole,
    // a crossbar and a final row where scan order affects connectivity.
    const char *glyph[] = {"..###..", ".#####.", "##...##", "##...##",
                           "#######", "##...##", "##...##"};
    const byte expected[7][7] = {
        {  0,   0, 213, 213, 213,   0,   0},
        {  0, 255, 255, 255, 255, 255,   0},
        {213, 255,   0,   0,   0, 255, 213},
        {213, 255,   0,   0,   0, 255, 213},
        {213, 255, 255, 255, 255, 255, 213},
        {213, 255,   0,   0,   0, 255, 213},
        {213, 213,   0,   0,   0, 255, 213}
    };
    byte pixels[7][7], *rows[7];
    for (int y = 0; y < 7; ++y)
    {
        rows[y] = pixels[y];
        for (int x = 0; x < 7; ++x)
            rows[y][x] = glyph[y][x] == '#';
    }
    mdjvu_soften_pattern(rows, rows, 7, 7);
    if (memcmp(pixels, expected, sizeof(expected)))
    {
        fprintf(stderr, "In-place glyph softening changed\n");
        return 1;
    }
    puts("PASS in-place JB2 glyph softening");
    return 0;
}

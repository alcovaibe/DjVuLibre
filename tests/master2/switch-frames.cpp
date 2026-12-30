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
        if (!!p[1] + !!p[3] + !!p[5] + !!p[7] != 2)
            continue;

        // A filled corner makes a 2x2 square with a nonwhite center.
        // Straight pairs always stay connected, regardless of diagonals.
        const bool square = (p[0] && p[1] && p[3]) || (p[2] && p[1] && p[5]) ||
                            (p[6] && p[7] && p[3]) || (p[8] && p[7] && p[5]);
        const int keep = donut_connectivity_test(p + 1, p + 4, p + 7);
        const byte pixel = donut_transform_pixel(p + 1, p + 4, p + 7);
        if (keep != !square || pixel != (p[4] && !square))
        {
            fprintf(stderr, "Neighborhood %d gave connectivity %d, pixel %d\n",
                    mask, keep, (int)pixel);
            return 1;
        }
        ++checked;
    }
    printf("Checked %d neighborhoods with exactly two neighbors\n", checked);
    return checked != 5832;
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

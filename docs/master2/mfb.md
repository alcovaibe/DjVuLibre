# Automatic page separation in djvumake

30 December 2026 · master2 · [Issue 44](https://github.com/alcovaibe/DjVuLibre/issues/44)
· [SourceForge feature 107](https://sourceforge.net/p/djvu/feature-requests/107/)

The imported request from zvezdochiot asks for a mask, foreground and
background (MFB) from a single color page. The reporter later recommended
the external mfbdjvu utility. This branch implements the requested command
in [djvumake](../../tools/djvumake.cpp) with the existing DjVuLibre codecs.
It has no new dependencies. The algorithm is independent of the external
DjVuL implementation. Its output has not been compared with mfbdjvu.

## Usage

Run one of these commands with an installed master2 build.

~~~sh
djvumake page.djvu PPM=page.ppm
djvumake page450.djvu INFO=,,450 PPM=- < page.ppm
~~~

Supply a dark-on-light scan. The default resolution is 300 dpi.
Omitted dimensions come from the PPM. If supplied, they must match
the page. Each side must be in the range 1 to 32767 pixels.
The automatic path reads the input once and supplies all three layers.
A second PPM or an additional foreground or background is an error.

If you already have a binary mask, use the existing workflow. Black
pixels identify the foreground. An explicit JB2 or MMR mask takes
precedence and keeps the original sampling rules.

~~~sh
cjb2 mask.pbm mask.djvu
djvumake explicit.djvu Sjbz=mask.djvu PPM=page.ppm
~~~

For pre-separated pages, csepdjvu consumes an R4 or R6 foreground
followed by an optional PPM background. Its input requires a prior
decision about which pixels belong to the foreground. Automatic
djvumake makes that decision directly from the color page.

## Algorithm and limits

1. Estimate dark ink and light paper from the pixels with the lowest and
   highest integer luma, computed as (77R + 150G + 29B) divided by 256
   and rounded down. If the range is less than 12, treat the page as
   background to avoid spurious marks on nearly uniform stock.
2. In each 32 by 32 region, start with the two page colors. Assign each
   pixel to the nearer color by squared RGB distance, with ties going to
   paper. Update each nonempty class to its mean RGB value. Repeat this
   update once and use a final assignment for the full-resolution mask.
3. Divide the mask into 256 by 256 tiles, skip empty tiles and crop each
   remaining tile to its ink bounds. Encode the shapes and positions in
   one JB2 Sjbz chunk. This preserves the computed mask exactly.
4. Sample only ink pixels for the foreground and only paper pixels for
   the background. This includes ink in one-pixel strokes. Reuse the
   existing IW44 settings, with one FG44 chunk at 1/6 resolution and
   four progressive BG44 chunks at 1/3 resolution.

The image and mask reside in memory. The work and storage grow linearly
with the pixel count. No glyph matching or OCR is performed. The two
color layers are lossy. Color changes inside a sampling cell can blur,
and independent regions can disagree at boundaries. Check the mask for
faint text, colored stock, uneven lighting and reverse video. Use an
explicit mask when classification matters. For photographs consider c44.

## Verification

Run from the source directory with the build's installation prefix.

~~~sh
python3 tests/master2/mfb.py "$PREFIX" .
~~~

[The regression](../../tests/master2/mfb.py) passed on Linux x86-64
with GCC 14.2. It builds a 319 by 291 color fixture with tinted paper,
two ink colors, tile crossings and a one-pixel stroke. It also writes
the same scene as an R6 foreground with a PPM background. The decoded
masks from automatic djvumake, its standard-input variant and csepdjvu
matched all 92,829 expected pixels. Four color samples per output
were within 18 levels per channel. This checks a synthetic document,
and gives no general quality guarantee for scanned books.

The test also covers DPI, explicit JB2 and MMR masks, uniform pages
down to 1 by 1, mismatched dimensions, conflicting layers and error
cleanup. A separate local comparison against revision 934297d gave
byte-identical explicit-mask outputs for JB2 (173 by 107, both argument
orders with inferred size) and MMR (24 by 16).

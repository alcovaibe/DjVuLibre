# Display-stripe rendering for bitonal pages

[Issue #16](https://github.com/alcovaibe/DjVuLibre/issues/16) requests better text
rendering on LCDs. On `master2` a viewer can select the physical order of red,
green and blue elements along a display row. The viewer must know that order
and present the result one output pixel per physical display pixel.

## C API

The following example assumes a decoded page, valid display rectangles and a
buffer large enough for `tile.w * 3` bytes on each of `tile.h` rows. The panel
has RGB stripes. The application stores pixels in BGR order.

```c
#include <libdjvu/ddjvuapi.h>

int render_tile(ddjvu_page_t *page, ddjvu_rect_t all, ddjvu_rect_t tile,
                unsigned long stride, char *pixels)
{
    ddjvu_format_t *fmt = ddjvu_format_create(DDJVU_FORMAT_BGR24, 0, NULL);
    if (!fmt) return 0;
    ddjvu_format_set_row_order(fmt, 1);
    ddjvu_format_set_y_direction(fmt, 1);
#ifdef DDJVUAPI_HAS_SUBPIXEL
    ddjvu_format_set_subpixel(fmt, DDJVU_SUBPIXEL_RGB);
#endif
    int ok = ddjvu_page_render(page, DDJVU_RENDER_COLOR, &all, &tile,
                               fmt, stride, pixels);
    ddjvu_format_release(fmt);
    return ok;
}
```

- Select `DDJVU_SUBPIXEL_BGR` for the reverse physical layout. Use
  `DDJVU_SUBPIXEL_NONE` to restore the default. The setter returns false for
  unsupported settings and leaves the previous setting intact.
- Only `DDJVU_FORMAT_RGB24` and `DDJVU_FORMAT_BGR24` support stripe rendering.
  It runs when `ddjvu_page_render` selects a bitmap mask. For example,
  `DDJVU_RENDER_COLOR` preserves color pixmaps and uses stripes for its
  bitonal fallback. `DDJVU_RENDER_MASKONLY` explicitly requests the mask.
  The white point applies independently to each output channel.
- Set page rotation before rendering. Keep the same panel order when rotating
  a document. Re-evaluate the layout when moving to another monitor or rotating
  the display itself. Disable stripes for vertical or unknown layouts, further
  scaling, printing, screenshots and export. Colored edges can be visible
  on unsuitable displays.
- The extension adds a C symbol and a setting to the opaque format object.
  `DDJVUAPI_VERSION` stays at 24. The feature macro tests the installed header.
  Clients that use the setter must also link and run with a matching library.

## Sampling and limits

The bitmap renderer samples at three times the final horizontal resolution
in display coordinates. Two successive three-sample averages give weights
`[1, 2, 3, 2, 1] / 9` with a single rounding step. Each color contributes the
same total weight across the filter, reducing fringes. Overlapping JB2 strokes
are capped at full coverage. A tile requests two neighboring samples beyond
each interior edge. The first and last samples repeat at the page boundary.

The intermediate mask needs about three times the ordinary sample storage.
The ordinary bitmap path applies if the scaled full page exceeds 21,845 pixels
in width, 65,535 in height or `INT_MAX` samples at triple width. This decision
is shared by all tiles. Existing limits on ordinary rendering still apply.
Thumbnails, the command line and existing clients keep their default output.

## Verification

Run the following from the source root with a shared or static installation,
Python 3, a C11 compiler and, for static linking, a C++ linker and pkg-config.

```sh
python3 tests/master2/subpixel.py "$PREFIX" .
python3 tests/master2/header-matrix.py --check
```

The test encodes a known PBM edge with `cjb2`, checks expected channel values
and compares full renders with one-pixel tiles at four rotations and multiple
scales. It checks both buffer orders, both panel layouts, a tinted white point,
row padding, row and coordinate directions, disabling the option, grayscale
rejection and unchanged color pixels in `lizard2002.djvu`. These checks verify
pixel values. Perceived clarity still depends on the panel and viewing distance.

# High-depth samples and display windows

[Issue 2](https://github.com/alcovaibe/DjVuLibre/issues/2) asks for 4096
or more gray levels and an adjustable display range. The optional
[djvu-depth.py](../../tools/djvu-depth.py) tool writes a single page
with two representations. A standard viewer reads the lossy 8-bit IW44
preview. The private `HD16` chunk carries the exact integer samples,
including every value clipped by the display window. Ordinary `c44`,
`ddjvu`, the IW44 bitstream and the library ABI remain unchanged.

## Usage

Use Python 3.8 or later with zlib and the installed `c44` for encoding.
The script looks beside itself first, then on `PATH`. Extraction needs
only Python and its standard library.

```sh
djvu-depth.py encode scan.pgm scan.djvu --window 256 3840
djvu-depth.py extract scan.djvu recovered.pgm
djvu-depth.py extract scan.djvu detail.pgm --window 1024 1200
```

Here `scan.pgm` has MAXVAL 4095. The first command sets the preview
window. The second restores the original raster and MAXVAL with a
canonical header. The third renders a different window from the full
samples, writing 8-bit PGM. Each channel maps independently. Clamp to
the interval [LOW, HIGH], subtract LOW, scale by 255 / (HIGH − LOW) and
round to nearest with half steps up. The preview defaults to [0, MAXVAL].

Input must be one binary P5 or P6 image with a header up to 65536 bytes.
Use decimal fields of one to five digits and exactly one whitespace
byte after MAXVAL. Use dimensions 1–65535 and MAXVAL 256–65535. Each
sample takes two bytes, most significant byte first. The limit is
33,554,432 samples including all channels. The transform uses one or
two rows at a time. Allow temporary disk space for the preview raster,
compressed coefficients and output page. Both operations publish via
a hard link in the destination directory and refuse existing paths.

Keep the original file. The experimental layer can increase file size.
Editing, converting or repackaging the page may remove it or break its
binding to the preview. Extraction cannot reconstruct missing samples
from an ordinary DjVu. The checksum detects accidental changes and
provides no authentication. This tool has no clinical validation.

## HD16 version 1

All integer fields are big-endian. The writer appends a final `HD16`
IFF chunk after `INFO` and the `BG44` chunks in a single `FORM:DJVU`.
An odd preview gets a zero pad before the new chunk. The writer updates
the FORM length. The HD16 payload consists of the following fields.

| Bytes | Contents |
| --- | --- |
| 1 + 1 | Version 1 and channel count 1 or 3 |
| 5 × 2 | Unsigned width, height, MAXVAL, preview LOW and HIGH |
| 32 | SHA-256 of the 12-byte HD16 header, original raster bytes, then page bytes from the DJVU type at offset 12 through the byte immediately before HD16, including padding |
| Variable | One record per pair of successive rows and one for any final unpaired row |

Each record has a four-byte unsigned compressed length followed by a
single zlib stream. Inflate exactly one signed 32-bit coefficient per
component sample in raster order. The compressed length may exceed the
raw length by at most 1024 bytes plus 1% of the raw length, rounded down.
Reject mismatched dimensions, extra bytes, unsupported versions, invalid
sample ranges, incomplete records and failed checksums before publishing.

The reversible transform pairs adjacent pixels in each row, keeping RGB
channels separate, then pairs corresponding coefficients between rows.
Replace each pair (a, b) with (a + floor(d / 2), d), where d = b − a.
Unpaired elements pass through. Invert columns first, then rows. Recover
a by subtracting floor(d / 2) from the low coefficient and b by adding d
to a. This also handles a negative odd difference. A 2×2 gray image with
samples 0, 65535, 65535, 0 gives 32767, 0, 0, −131070.

## Regression check

Run `python3 tests/master2/high-depth.py PREFIX` after installation.
Add `--helper tools/djvu-depth.py` to test the source script against an
existing installation. The test checks all 4096 levels, 16-bit RGB,
odd edges, a single pixel, a reference transform vector, alternate
windows, malformed inputs and identical `ddjvu` rendering of an
independently encoded preview.

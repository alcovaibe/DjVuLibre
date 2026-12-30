#!/bin/sh
# Native make check, before installation. Use the build's libtool wrappers.
set -eu
tools=$1/tools
src=$2
ext=$3
work=$(mktemp -d "${TMPDIR:-/tmp}/djvulibre-check.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM

pages=$("$tools/djvused$ext" -e n "$src/doc/lizard2002.djvu")
if test "$pages" != 2; then
    echo "Expected 2 pages in lizard2002.djvu, got $pages" >&2
    exit 1
fi
printf 'DjVuLibre round trip\n' > "$work/text"
"$tools/bzz$ext" -e "$work/text" "$work/text.bzz"
"$tools/bzz$ext" -d "$work/text.bzz" "$work/restored"
cmp "$work/text" "$work/restored"
echo "PASS: djvused page count and bzz round trip"

# Ask the configured C probe so a failed ddjvu cannot look like disabled TIFF.
probe=$1/tests/master2/tiff-types$ext
tiff=$("$probe")
if test "$tiff" = yes; then
    for fmt in tiff ppm; do
        "$tools/ddjvu$ext" -format="$fmt" -page=1 -size=57x97 -aspect=no -quality=raw \
            "$src/doc/lizard2002.djvu" "$work/page.$fmt"
    done
    "$probe" "$work/page.tiff" "$work/page.ppm"
    echo "PASS: TIFF field widths, two strip byte counts and PPM pixel equality"

    pdf=$("$probe" --pdf)
    if test "$pdf" = yes; then
        # A successful exit alone missed libtiff errors on each page.
        for quality in raw zip; do
            if ! "$tools/ddjvu$ext" -format=pdf -size=57x97 -aspect=no -quality="$quality" \
                    "$src/doc/lizard2002.djvu" "$work/$quality.pdf" 2>"$work/pdf.log" ||
                    test -s "$work/pdf.log"; then
                cat "$work/pdf.log" >&2
                exit 1
            fi
            test "$(LC_ALL=C grep -ac '^/Subtype /Image ' "$work/$quality.pdf")" = 2
            LC_ALL=C grep -aq '^/Count 2 ' "$work/$quality.pdf"
        done
        echo "PASS: two-page PDF exports with raw and zip settings, no diagnostics"
    fi
fi

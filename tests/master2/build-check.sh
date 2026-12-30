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

sample="$src/doc/lizard2002.djvu"
"$tools/ddjvu$ext" -format=ppm -mode=foreground -subsample=2 -page=1 \
    "$sample" "$work/explicit.ppm"
"$tools/ddjvu$ext" --format=ppm -foreground -2 -page 1 \
    "$sample" "$work/short.ppm"
cmp "$work/explicit.ppm" "$work/short.ppm"
if "$tools/ddjvu$ext" -scale=50 -size=10x10 "$sample" "$work/conflict.pnm" 2>/dev/null; then
    echo "ddjvu accepted conflicting size options" >&2
    exit 1
fi
echo "PASS: ddjvu aliases, arguments and conflicting size options"

"$1/tests/master2/tiff-page$ext" "$work/tile.tif"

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

# Six disconnected marks in two lines. The highest mark on each line
# is not the leftmost, so the two sorting passes give different orders.
{
    printf 'P4\n64 48\n'
    y=0
    while test "$y" -lt 48; do
        case $y in
            2|3|4)          printf '\000\000\000\377\000\000\000\000' ;;
            [5-9]|1[0-3])   printf '\000\377\000\377\000\377\000\000' ;;
            1[4-6])         printf '\000\377\000\000\000\000\000\000' ;;
            2[89]|3[01])    printf '\000\000\000\000\000\000\377\000' ;;
            3[2-9]|4[0-2])  printf '\000\000\377\000\377\000\377\000' ;;
            *)              printf '\000\000\000\000\000\000\000\000' ;;
        esac
        y=$((y + 1))
    done
} > "$work/marks.pbm"

"$tools/cjb2$ext" "$work/marks.pbm" "$work/cjb2.djvu"
for fmt in ppm rle; do
    "$tools/ddjvu$ext" -1 -format="$fmt" "$work/cjb2.djvu" "$work/marks.$fmt"
done
"$tools/cpaldjvu$ext" "$work/marks.ppm" "$work/cpaldjvu.djvu"
"$tools/csepdjvu$ext" "$work/marks.rle" "$work/csepdjvu.djvu"

# Reordering disjoint marks leaves the pixels unchanged. The Sjbz chunk
# from 342f1ab also checks the sequence of the six encoded blits.
{
    printf '\201\372\272\155\034\352\336\365\247\241\214\333\331'
    printf '\143\124\102\161\232\312\232\160\152\322\205\306\075'
} > "$work/marks.jb2"
for encoder in cjb2 cpaldjvu csepdjvu; do
    "$tools/ddjvu$ext" -1 -mode=mask -format=pbm "$work/$encoder.djvu" "$work/$encoder.pbm"
    cmp "$work/marks.pbm" "$work/$encoder.pbm"
    "$tools/djvuextract$ext" "$work/$encoder.djvu" "Sjbz=$work/$encoder.jb2"
    cmp "$work/marks.jb2" "$work/$encoder.jb2"
done
echo 'PASS: cjb2, cpaldjvu and csepdjvu two-line masks and JB2 order'

"$tools/c44$ext" -crcbhalf -crcbdelay 2 -slice 50+20 -dpi 240 "$work/marks.ppm" "$work/add.djvu"
"$tools/c44$ext" -crcbdelay 2 -crcbhalf -slice 50,70 -dpi 240 "$work/marks.ppm" "$work/list.djvu"
cmp "$work/add.djvu" "$work/list.djvu"
if "$tools/c44$ext" -crcbfull -crcbdelay 2 "$work/marks.ppm" "$work/bad.djvu" 2>/dev/null; then
    echo "c44 accepted incompatible chroma settings" >&2
    exit 1
fi
echo "PASS: c44 slice lists, increments and chroma conflicts"

# A foreground color may precede the mask from which geometry is inferred.
"$tools/djvumake$ext" "$work/color-last.djvu" INFO=,,240 "Sjbz=$work/cjb2.djvu" \
    'FGbz=#ff0000' 2>"$work/last.log"
"$tools/djvumake$ext" "$work/color-first.djvu" INFO=,,240 'FGbz=#ff0000' \
    "Sjbz=$work/cjb2.djvu" 2>"$work/first.log"
cmp "$work/color-last.djvu" "$work/color-first.djvu"
echo "PASS: djvumake foreground before and after the mask"

# Missing foreground must create exactly the same black palette as an explicit one.
"$tools/djvuextract$ext" "$work/add.djvu" "BG44=$work/bg.iw44" 2>"$work/extract.log"
"$tools/djvumake$ext" "$work/implicit.djvu" "Sjbz=$work/cjb2.djvu" \
    "BG44=$work/bg.iw44" 2>"$work/implicit.log"
"$tools/djvumake$ext" "$work/explicit.djvu" "Sjbz=$work/cjb2.djvu" \
    "BG44=$work/bg.iw44" 'FGbz=#black' 2>"$work/explicit.log"
cmp "$work/implicit.djvu" "$work/explicit.djvu"
echo "PASS: djvumake default black foreground"

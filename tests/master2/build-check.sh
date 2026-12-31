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
# Each little-endian newline splits a code unit in the script reader.
# Repeat the command to check that the encoding survives the next read.
cp "$sample" "$work/input.djvu"
printf '2\n2\n' > "$work/counts"
printf '\377\376n\000\012\000n\000\012\000' > "$work/utf16"
printf '\377\376\000\000n\000\000\000\012\000\000\000n\000\000\000\012\000\000\000' > "$work/utf32"
for script in utf16 utf32; do
    cp "$work/$script" "$work/script"
    "$tools/djvused$ext" -f "$work/script" "$work/input.djvu" > "$work/from-file"
    cat "$work/script" | "$tools/djvused$ext" "$work/input.djvu" > "$work/from-stdin"
    cmp "$work/counts" "$work/from-file"
    cmp "$work/counts" "$work/from-stdin"
    cmp "$work/$script" "$work/script"
done
cmp "$sample" "$work/input.djvu"
echo "PASS: UTF-16LE and UTF-32LE djvused scripts via files and stdin"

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

# Compare comma-separated and positional inputs, including a literal comma.
cp "$work/marks.pbm" "$work/one,two.pbm"
"$tools/cjb2$ext" -dpi 300 -lossy -lossless "$work/one,two.pbm" "$work/comma.djvu"
cmp "$work/cjb2.djvu" "$work/comma.djvu"
"$tools/cjb2$ext" -losslevel 100 "$work/marks.pbm" "$work/marks.pbm" "$work/list.djvu"
"$tools/cjb2$ext" -lossy "$work/marks.pbm,$work/marks.pbm" "$work/pair.djvu"
cmp "$work/list.djvu" "$work/pair.djvu"
test "$("$tools/djvused$ext" -e n "$work/list.djvu")" = 2
"$tools/cpaldjvu$ext" -bgwhite -colors 2 -dpi 300 "$work/marks.ppm" "$work/white.djvu"
"$tools/ddjvu$ext" -1 -mode=mask -format=pbm "$work/white.djvu" "$work/white.pbm"
cmp "$work/marks.pbm" "$work/white.pbm"
"$tools/csepdjvu$ext" -d 300 -q 70+10 "$work/marks.rle" -d 400 "$work/marks.rle" "$work/multi.djvu"
LC_ALL=C LANGUAGE=en "$tools/djvudump$ext" "$work/multi.djvu" > "$work/tree"
sed -n 's/^ *INFO .* \([0-9][0-9]*\) dpi,.*/\1/p' "$work/tree" > "$work/dpi"
printf '300\n400\n' > "$work/expected"
cmp "$work/expected" "$work/dpi"
echo "PASS: JB2 comma lists, loss levels, white background and per-page resolution"

# Reversed coordinates are normalized before encoding. The quoted word
# contains both an octal escape and an escaped quote.
"$tools/djvused$ext" -s "$work/multi.djvu" <<'END'
select 1; set-txt
(page 64 48 0 0 (line 1 1 55 40 (word 30 25 4 2 "A\040\"B")))
.
END
"$tools/djvutxt$ext" --detail=word --page=1 "$work/multi.djvu" > "$work/zones"
grep -Fq '(word 4 2 30 25 "A \"B")' "$work/zones"
"$tools/djvutxt$ext" --pages=2 "$sample" > "$work/ordered"
"$tools/djvutxt$ext" --pages=1,2 "$sample" >> "$work/ordered"
"$tools/djvutxt$ext" '--pages= $ - 1 , 99' "$sample" > "$work/selected"
cmp "$work/ordered" "$work/selected"
for bad in '1-x' '2--1' '1,,2'; do
    if "$tools/djvutxt$ext" "--pages=$bad" "$sample" > /dev/null 2>&1; then
        exit 1
    fi
done
echo "PASS: nested OCR, quoted tokens and ordered, repeated and invalid page ranges"

xml=$1/xmltools/djvutoxml$ext
if test -x "$xml"; then
    "$xml" --page 1 --with-text "$work/multi.djvu" "$work/one.xml"
    "$xml" --without-anno --page 1 "$work/multi.djvu" > "$work/stdout.xml"
    cmp "$work/one.xml" "$work/stdout.xml"
    grep -q '<WORD ' "$work/one.xml"
    if "$xml" --page 0 "$sample" > /dev/null 2>&1; then
        exit 1
    fi
    echo "PASS: XML page selection and complementary annotation and text flags"
fi

# A red R6 run on transparent paper, plus escaped PostScript text.
# 0xfff is transparent and the low 20 bits give the run length.
{
    printf 'R6\n# bg-bw fg-color\n64 48 1\n\377\000\000'
    y=0
    while test "$y" -lt 48; do
        printf '\377\360\000\010\000\000\000\010\377\360\000\060'
        y=$((y + 1))
    done
    cat <<'END'
# T 4:8 24:0 24x8+4+8 (Hello\040A\(B\))
END
} > "$work/color.sep"
"$tools/csepdjvu$ext" "$work/color.sep" "$work/sep.djvu"
"$tools/djvutxt$ext" --detail=word "$work/sep.djvu" > "$work/word"
grep -Fq '(word 4 32 28 40 "Hello A(B)")' "$work/word"
"$tools/djvuextract$ext" "$work/sep.djvu" "BG44=$work/paper.iw44" 2>"$work/extract.log"
printf 'size\n' > "$work/dimensions"
test "$("$tools/djvused$ext" -f "$work/dimensions" "$work/sep.djvu")" = 'width=64 height=48'
test "$("$tools/djvused$ext" -e size "$work/paper.iw44")" = 'width=6 height=4'
echo "PASS: separated color runs, escaped OCR, and DjVu and IW44 dimensions"

# A matching R4 mask for the separated text and metadata fixtures.
{
    printf 'R4\n64 48\n'
    y=0
    while test "$y" -lt 48; do
        printf '\010\010\060'
        y=$((y + 1))
    done
} > "$work/mask.r4"

# U+042F and U+1F600. Pass literal octal escapes through the PostScript
# parser, including the zero bytes of the surrogate pair and UTF-32LE BOM.
word=$(printf '(word 4 32 28 40 "\320\257\360\237\230\200")')
for encoding in utf8 utf16be utf32le; do
    case $encoding in
        utf8)    octets='\357\273\277\320\257\360\237\230\200' ;;
        utf16be) octets='\376\377\004\057\330\075\336\000' ;;
        utf32le) octets='\377\376\000\000\057\004\000\000\000\366\001\000' ;;
    esac
    cp "$work/mask.r4" "$work/original.sep"
    printf '# T 4:8 24:0 24x8+4+8 (%s)\n' "$octets" >> "$work/original.sep"
    cp "$work/original.sep" "$work/$encoding.sep"
    "$tools/csepdjvu$ext" "$work/$encoding.sep" "$work/$encoding.djvu"
    cmp "$work/original.sep" "$work/$encoding.sep"
    "$tools/djvutxt$ext" --detail=word "$work/$encoding.djvu" > "$work/$encoding.txt"
    LC_ALL=C grep -Fq "$word" "$work/$encoding.txt"
done
cmp "$work/utf8.txt" "$work/utf16be.txt"
cmp "$work/utf8.txt" "$work/utf32le.txt"
echo "PASS: csepdjvu escaped UTF-8, UTF-16BE and UTF-32LE OCR with BOM"

# A title, an outline, a link and two OCR lines.
{
    cat "$work/mask.r4"
    cat <<'END'
# P (Cover)
# B 0 (First page) (#1)
# L 8x10+4+5 (#2)
# T 4:8 12:0 12x8+4+8 (One)
# T 16:8 12:0 12x8+16+8 (Two)
# T 4:24 20:0 20x8+4+24 (Three)
END
} > "$work/title.sep"
"$tools/csepdjvu$ext" "$work/title.sep" "$work/color.sep" "$work/book.djvu"
"$tools/djvused$ext" -e 'ls; print-outline; select 1; print-ant; print-txt' \
    "$work/book.djvu" > "$work/book.txt"
for item in 'T=Cover' '"First page"' '"#1"' '(maparea "#2" "" (rect 4 32 8 10) (xor))' \
    '(word 4 32 28 40 "OneTwo")' '(word 4 16 24 24 "Three")'; do
    grep -Fq "$item" "$work/book.txt"
done
"$tools/djvutxt$ext" --pages=2 --detail=word "$work/book.djvu" > "$work/second"
cmp "$work/word" "$work/second"
"$tools/csepdjvu$ext" -t "$work/title.sep" "$work/lines.djvu"
"$tools/djvused$ext" -e 'select 1; print-txt' "$work/lines.djvu" > "$work/lines"
grep -Fq '(line 4 32 28 40 "OneTwo")' "$work/lines"
grep -Fq '(line 4 16 24 24 "Three")' "$work/lines"
# R4 and R6 encode the same mask with different palettes.
for file in book sep; do
    "$tools/ddjvu$ext" -1 -page=1 -mode=mask -format=pbm \
        "$work/$file.djvu" "$work/$file.mask"
done
cmp "$work/book.mask" "$work/sep.mask"
echo "PASS: separated masks, OCR lines and words, title, outline and link geometry"

if test "$tiff" = yes; then
    "$tools/ddjvu$ext" -1 -mode=mask -format=tiff -quality=raw "$work/sep.djvu" "$work/mask.tif"
    "$tools/cjb2$ext" -dpi 300 "$work/mask.tif" "$work/bitonal.djvu"
    for file in sep bitonal; do
        "$tools/ddjvu$ext" -1 -mode=mask -format=pbm "$work/$file.djvu" "$work/$file.pbm"
    done
    cmp "$work/sep.pbm" "$work/bitonal.pbm"
    echo "PASS: bitonal TIFF scanline round trip"
fi

"$tools/bzz$ext" -e900 < "$work/marks.pbm" > "$work/pipe.bzz"
"$tools/bzz$ext" -d < "$work/pipe.bzz" > "$work/pipe.pbm"
cmp "$work/marks.pbm" "$work/pipe.pbm"
"$tools/djvuserve$ext" "$sample" > "$work/redirect"
grep -Fqx 'Location: lizard2002.djvu/index.djvu' "$work/redirect"
PATH_INFO=/lizard2002.djvu PATH_TRANSLATED="$sample" REQUEST_METHOD=HEAD \
    QUERY_STRING='bundled&download' "$tools/djvuserve$ext" > "$work/head"
grep -Fqx 'Content-Disposition: attachment; filename="lizard2002.djvu"' "$work/head"
length=$(wc -c < "$sample")
grep -Fqx "Content-Length: $((length))" "$work/head"
test "$(wc -l < "$work/head")" -eq 5
echo "PASS: BZZ standard streams, bundled redirect and download headers"

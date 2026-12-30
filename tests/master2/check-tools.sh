#!/bin/sh
# Exercise the command line tools through the build's libtool wrappers.
set -eu
tools=$1/tools
src=$2
ext=$3
work=$(mktemp -d "${TMPDIR:-/tmp}/djvulibre-tools.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM

# Each 64-pixel R4 row has a single eight-pixel black run. Comments after
# the raster describe text, a link, a bookmark and a page title.
page=$work/page.djvu
{
    printf 'R4\n64 48\n'
    y=0
    while test "$y" -lt 48; do
        printf '\010\010\060'
        y=$((y + 1))
    done
    cat <<'END'
# T 4:8 24:0 24x8+4+8 (Hello)
# L 18x8+5+6 (https://example.org/)
# B 0 (Intro) (#1)
# P (Page One)
END
} >"$work/page.rle"
"$tools/csepdjvu$ext" "$work/page.rle" "$page"
"$tools/djvused$ext" -e 'ls; select 1; print-ant; print-outline' "$page" >"$work/info"
grep -Fq 'T=Page One' "$work/info"
grep -Fq '(maparea "https://example.org/" "" (rect 5 33 18 8)' "$work/info"
grep -Fq '"Intro"' "$work/info"
"$tools/djvutxt$ext" --pages=1 -detail=word "$page" "$work/words"
grep -Fq '(word 4 32 28 40 "Hello")' "$work/words"
echo "PASS: separated text, link, bookmark and page title"

# All command sources must keep the same page selection between commands.
printf '%s\n' 'ls; select 1; print-ant; print-outline' >"$work/script"
"$tools/djvused$ext" -f "$work/script" "$page" >"$work/file-info"
"$tools/djvused$ext" "$page" <"$work/script" >"$work/stdin-info"
cmp "$work/info" "$work/file-info"
cmp "$work/info" "$work/stdin-info"
if "$tools/djvused$ext" -f "$work/script" -e n "$page" 2>"$work/error"; then
    exit 1
else
    test "$?" -eq 10
fi
echo "PASS: djvused inline, file and stdin commands with conflicting input rejected"

# Read a nested annotation list, including an octal escape. Removing XMP
# must leave the other annotations and the hidden text intact.
"$tools/djvused$ext" -s "$page" <<'END'
select 1; set-ant
(metadata (Author "Alice") (Title "Paper"))
(xmp "XML")
(maparea "#1" "tag\0401" (rect 1 1 6 8) (none))
.
END
"$tools/djvused$ext" -e 'select 1; print-xmp' "$page" >"$work/xmp"
grep -Fq 'XML' "$work/xmp"
"$tools/djvused$ext" -s -e 'select 1; remove-xmp' "$page"
"$tools/djvused$ext" -e 'select 1; print-xmp' "$page" >"$work/xmp"
test ! -s "$work/xmp"
"$tools/djvused$ext" -e 'select 1; print-meta; print-ant' "$page" >"$work/ant"
grep -Fq '"Alice"' "$work/ant"
grep -Fq '(maparea "#1" "tag 1"' "$work/ant"
"$tools/djvutxt$ext" -page=1 --detail=word "$page" >"$work/after"
cmp "$work/words" "$work/after"
if test -x "$tools/djvutoxml$ext"; then
    "$tools/djvutoxml$ext" "$page" >"$work/parsed.xml"
    grep -Fq 'alt="tag 1" href="#1"' "$work/parsed.xml"
fi
echo "PASS: annotation escapes, metadata, XMP removal and OCR preservation"

sample=$src/doc/lizard2002.djvu
"$tools/djvutxt$ext" -page=2 "$sample" >"$work/reverse"
"$tools/djvutxt$ext" -page=1 "$sample" >>"$work/reverse"
"$tools/djvutxt$ext" '--pages=$-1' "$sample" "$work/both"
test -s "$work/reverse"
cmp "$work/reverse" "$work/both"
"$tools/djvups$ext" --format=eps --page=1 --gray "$page" "$work/page.eps"
grep -Fq '%!PS-Adobe-3.0 EPSF' "$work/page.eps"
grep -Fq '%%Pages: 1' "$work/page.eps"
if "$tools/djvutxt$ext" --escape=1 "$page" 2>"$work/error"; then
    exit 1
else
    test "$?" -eq 10
fi
if "$tools/djvups$ext" --invalid "$page" 2>"$work/error"; then
    exit 1
else
    test "$?" -eq 1
fi
echo "PASS: reversed OCR pages, EPS output and rejected options"

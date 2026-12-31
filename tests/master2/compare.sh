#!/usr/bin/env bash
# Compare rendered pixels and text from two installed, dynamic DjVuLibre builds.
set -euo pipefail
export LC_ALL=C.UTF-8
original=$(realpath "${1:?original prefix}")
updated=$(realpath "${2:?updated prefix}")
docs=$(realpath "${3:?source tree}/doc")
# Opt in only when the older build exposes the unlabelled legacy OCR.
mode=${4:-}
expected_text(){
 if [[ $mode == --utf8 && $1 == "$original" && $2 == "$docs/djvu2spec.djvu" ]];then
   python3 -c 'import sys
raw = sys.stdin.buffer.read()
text = raw.decode("utf-8", "replace")
if text.encode() != raw and text.count("\ufffd") != 43:
    raise SystemExit("Unexpected legacy OCR input")
sys.stdout.buffer.write(text.encode())'
 else
   cat
 fi
}
digest(){
 local prefix=$1 path=$2
 export LD_LIBRARY_PATH="$prefix/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
 timeout 90 "$prefix/bin/ddjvu" -format=pgm -size=128x128 "$path" - | sha256sum | cut -d' ' -f1
 timeout 90 "$prefix/bin/djvutxt" "$path" | expected_text "$prefix" "$path" | sha256sum | cut -d' ' -f1
}
printf 'Document\tPGM SHA-256\tText SHA-256\tComparison\n'
for i in "$docs"/*.djvu;do
 a=$(digest "$original" "$i")
 b=$(digest "$updated" "$i")
 if [[ $a == "$b" ]];then
   printf '%s\t%s\t%s\tOK\n' "$(basename "$i")" "${b%%$'\n'*}" "${b#*$'\n'}"
 else
   printf 'DIFFERENT %s\nold\n%s\nnew\n%s\n' "$i" "$a" "$b"
   exit 2
 fi
done

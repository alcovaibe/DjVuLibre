#!/usr/bin/env bash
# Regression checks for DjVuLibre. Linux, Bash, GNU timeout, Python 3, C/C++, pkg-config.
# Run ./smoke.sh /absolute/prefix /path/to/djvulibre [full|small]
# full requires Pillow and the JPEG, TIFF, XML features. small omits those checks.
set -euo pipefail
export LC_ALL=C.UTF-8
prefix=$(realpath "${1:?pass install prefix}")
source_dir=$(realpath "${2:?pass source tree}")
profile=${3:-full}
[[ $profile == full || $profile == small ]]
export PATH="$prefix/bin:$PATH"
export LD_LIBRARY_PATH="$prefix/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export PKG_CONFIG_PATH="$prefix/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
[[ $(pkg-config --variable=prefix ddjvuapi) == "$prefix" ]]
for tool in djvused djvutxt djvudump c44 cjb2 cpaldjvu bzz ddjvu djvm djvmcvt djvups; do
  [[ $(command -v "$tool") == "$prefix/bin/$tool" ]]
done
workdir=$(mktemp -d)
trap 'rm -rf "$workdir"' EXIT
cd "$workdir"
count=0
ok(){ count=$((count+1)); printf 'OK %02d   %s\n' "$count" "$*"; }
printf "DjVuLibre %s, %s profile\n" "$(pkg-config --modversion ddjvuapi)" "$profile"
flags=$(pkg-config --cflags ddjvuapi)
read -r -a cflags <<< "$flags"
cc -std=c11 -Wall -Wextra "${cflags[@]}" -c "$source_dir/tests/master2/read.c" -o read.o
if [[ $profile == small ]]; then
  linker=c++
  flags=$(pkg-config --static --libs ddjvuapi)
else
  linker=cc
  flags=$(pkg-config --libs ddjvuapi)
fi
read -r -a libs <<< "$flags"
"$linker" read.o "${libs[@]}" -o read
ok 'C11 public headers, API 24 and link'
for i in 'djvu2spec 39' 'djvu3spec 71' 'djvulibre-book-en 57' 'djvulibre-book-ru 48' 'lizard2002 2' 'lizard2007 2'; do
  file="$source_dir/doc/${i% *}.djvu"
  n=${i#* }
  [[ $(djvused -e n "$file") == "$n" ]]
  timeout 90 ./read "$file" "$n"
  ok "page count, C API decode and thumbnail render for $i pages"
done
cp "$source_dir/doc/djvulibre-book-ru.djvu" 'Книга с пробелами.djvu'
djvutxt --page=1 'Книга с пробелами.djvu' text.txt
grep -q 'Руководство пользователя' text.txt
ok 'UTF-8 filename, spaces, page selection, Cyrillic text'
bzz -e text.txt text.bzz
bzz -d text.bzz again.txt
cmp text.txt again.txt
ok 'BZZ round trip'
python3 - <<'PY'
from pathlib import Path
w,h=128,96
Path('bw.pbm').write_bytes(b'P4\n128 96\n'+bytes(255 if 4<=x<12 and 32<=y<64 else 0 for y in range(h) for x in range(w//8)))
Path('color.ppm').write_bytes(b'P6\n128 96\n255\n'+bytes(c for y in range(h) for x in range(w) for c in (x*2,y*2,64)))
PY
cjb2 bw.pbm bw.djvu
ddjvu -format=pbm -subsample=1 bw.djvu bw2.pbm
cmp bw.pbm bw2.pbm
ok 'lossless JB2, PBM byte equality'
c44 color.ppm color.djvu
ddjvu -format=ppm -subsample=1 color.djvu color2.ppm
python3 - <<'PY'
from pathlib import Path
a=Path('color.ppm').read_bytes().split(b'\n',3)
b=Path('color2.ppm').read_bytes().split(b'\n',3)
assert a[:3]==b[:3] and len(a[3])==len(b[3])
mae=sum(abs(x-y) for x,y in zip(a[3],b[3]))/len(a[3])
print('IW44 mean absolute channel error', round(mae,3))
assert mae<10
PY
ok 'IW44 color, dimensions and mean channel error below 10/255'
cpaldjvu color.ppm palette.djvu
timeout 15 ./read palette.djvu 1
ok 'palette encoder and C decoder'
djvm -c bundle.djvu bw.djvu color.djvu
[[ $(djvused -e n bundle.djvu) == 2 ]]
djvudump bundle.djvu > dump.txt
grep -q 'FORM:DJVM' dump.txt
ok 'bundled document structure and page count'
mkdir docs
djvmcvt -i bundle.djvu docs index.djvu
timeout 15 ./read docs/index.djvu 2
djvmcvt -b docs/index.djvu roundtrip.djvu
ddjvu -format=ppm -subsample=1 -page=2 roundtrip.djvu p2.ppm
cmp color2.ppm p2.ppm
ok 'indirect to bundled conversion, page order, decoded pixels'
djvm -d roundtrip.djvu 2
[[ $(djvused -e n roundtrip.djvu) == 1 ]]
djvm -i roundtrip.djvu palette.djvu 1
[[ $(djvused -e n roundtrip.djvu) == 2 ]]
ok 'delete and insert'
djvups -page=1 bundle.djvu p1.ps
grep -q '^%!PS' p1.ps
ok 'PostScript export header'
if [[ $profile == full ]]; then
  [[ $(command -v djvutoxml) == "$prefix/bin/djvutoxml" ]]
  djvutoxml --page 1 'Книга с пробелами.djvu' page.xml
  python3 -c "import xml.etree.ElementTree as ET; root=ET.parse('page.xml').getroot(); assert 'Руководство' in ''.join(root.itertext())"
  ok 'XML export with Russian text'
  python3 - <<'PY'
from PIL import Image
Image.open('color.ppm').save('color.jpg')
Image.open('bw.pbm').save('bw.tif')
PY
  c44 color.jpg jpeg.djvu
  timeout 15 ./read jpeg.djvu 1
  ok 'JPEG input'
  cjb2 bw.tif tiff.djvu
  ddjvu -format=tiff -subsample=1 tiff.djvu roundtrip.tif
  python3 -c "from PIL import Image; assert Image.open('bw.pbm').convert('1').tobytes()==Image.open('roundtrip.tif').convert('1').tobytes()"
  ok 'TIFF input and output, pixel equality'
  ddjvu -format=pdf bundle.djvu export.pdf
  grep -aq '^%PDF-' export.pdf
  if command -v pdfinfo >/dev/null;then
    pdfinfo export.pdf > export.txt
    grep -Eq '^Pages: +2$' export.txt
    ok 'PDF export, 2 pages'
  else
    ok 'PDF export header only (pdfinfo missing)'
  fi
fi
echo "PASS $count groups"

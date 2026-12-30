#!/bin/sh
# Stage the historical x86 Qt 5 package for the master2 NSIS builder.
set -eu

c=/c
qtdir=${QTDIR:-$c/Qt/5.15.1/msvc2019}
djdir=$(CDPATH='' cd -- "$(dirname -- "$0")/../.." && pwd)
dwdir=${DJVU_RELEASE:-$djdir/win32/djvulibre/Release}
djsrc=${DJVIEW_SRC:-$HOME/djvu/djvulibre-djview/src}
msvc="$c/Program Files/Microsoft Visual Studio/2019/Community/VC"
msredist=${VCREDIST:-$msvc/Redist/MSVC/14.23.27820/vcredist_x86.exe}
ssldir=${OPENSSL_BIN:-$c/Qt/Tools/OpenSSL/win_x86_pre}

target=${1:-$HOME/djvu/DjVuLibre}
# Never mix an earlier build, logs or unrelated files into the removal list.
mkdir "$target"
target=$(CDPATH='' cd -- "$target" && pwd)

for name in bzz c44 cjb2 cpaldjvu csepdjvu ddjvu djvm djvmcvt djvudump \
            djvuextract djvumake djvups djvused djvuserve djvutoxml djvutxt djvuxmlparser
do
    cp "$dwdir/$name.exe" "$target/"
done
for name in libdjvulibre libjpeg libtiff libz; do
    cp "$dwdir/$name.dll" "$target/"
done
for name in Qt5Core Qt5Gui Qt5Widgets Qt5Network Qt5OpenGL Qt5PrintSupport; do
    cp "$qtdir/bin/$name.dll" "$target/"
done
for group in platforms styles imageformats; do
    dest="$target/plugins/$group"
    mkdir -p "$dest"
    for plugin in "$qtdir/plugins/$group/"*.dll; do
        # Debug plugins have a matching release file without the final d.
        case "$plugin" in
            */imageformats/qsvg*) continue ;;
            *d.dll) if test -f "${plugin%d.dll}.dll"; then continue; fi ;;
        esac
        cp "$plugin" "$dest/"
    done
done
printf '[Paths]\n' > "$target/qt.conf"
cp "$msredist" "$target/vcredist_x86.exe"
cp "$ssldir/"lib*-1_1.dll "$target/"
find "$target" -name '*.dll' -exec chmod 0755 {} +

mkdir -p "$target/share" "$target/include/libdjvu" "$target/doc"
cp -R "$djdir/share/djvu" "$target/share/"
cp "$dwdir/libdjvulibre.lib" "$target/"
cp "$djdir/libdjvu/miniexp.h" "$djdir/libdjvu/ddjvuapi.h" "$target/include/libdjvu/"

if test -r "$dwdir/djview.exe"; then
    cp "$dwdir/djview.exe" "$target/"
else
    cp "$djsrc/release/djview.exe" "$target/"
fi
(cd "$djsrc" && "$qtdir/bin/lrelease" djview.pro)
translations="$target/share/djvu/djview4"
mkdir -p "$translations"
cp "$djsrc/"*.qm "$translations/"
for qm in "$qtdir/translations/"qt_*.qm; do
    case "$qm" in */qt_help_*) continue ;; esac
    cp "$qm" "$translations/"
done
chmod 0644 "$translations/"*.qm

cp "$djdir/win32/djvulibre/djvulibre.nsi" "$djdir/win32/djvulibre/"djvulibrelang-*.nsh "$target/"
cp "$djdir/doc/"*.djvu "$djdir/doc/"*.txt "$target/doc/"
cp "$djdir/COPYING" "$target/COPYING.txt"
cp "$djdir/COPYRIGHT" "$target/COPYRIGHT.txt"
# Convert the staged copies only. GNU sed is supplied by MSYS2.
sed -i 's/\r*$//;s/$/\r/' "$target/doc/"*.txt "$target/COPYING.txt" "$target/COPYRIGHT.txt"
printf 'Staged package in %s\n' "$target"

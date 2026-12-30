#!/bin/sh
# Stage matching DjVuLibre and DjView builds for the master2 NSIS builder.
set -eu

arch=${DJVU_ARCH:-x86}
case "$arch" in
    x86) sslver=3 ;;
    x64) sslver=3-x64 ;;
    *) echo "DJVU_ARCH must be x86 or x64" >&2; exit 1 ;;
esac
qtdir=${QTDIR:?Set QTDIR to the Qt installation used by DjView}
msredist=${VCREDIST:?Set VCREDIST to the matching VC_redist installer}
djdir=$(CDPATH='' cd -- "$(dirname -- "$0")/../.." && pwd)
dwdir=${DJVU_RELEASE:-$djdir/win32/djvulibre/Release}
djsrc=${DJVIEW_SRC:-$HOME/djvu/djvulibre-djview/src}

# A stale DLL from the other build is enough to make selection ambiguous.
reject_mixed_pairs() {
    if { test -f "$2/$3" || test -f "$2/$4"; } &&
       { test -f "$2/$5" || test -f "$2/$6"; }; then
        echo "Mixed $1 inputs in $2. Supply one matching DLL pair." >&2
        exit 1
    fi
}
if test "$arch" = x86; then
    reject_mixed_pairs codecs "$dwdir" libjpeg.dll libtiff.dll jpeg62.dll tiff.dll
    if test -n "${OPENSSL_BIN:-}"; then
        reject_mixed_pairs OpenSSL "$OPENSSL_BIN" libssl-1_1.dll libcrypto-1_1.dll \
            libssl-3.dll libcrypto-3.dll
    fi
fi

target=${1:-$HOME/djvu/DjVuLibre}
# Never mix an earlier build, logs or unrelated files into the removal list.
mkdir "$target"
target=$(CDPATH='' cd -- "$target" && pwd)

for name in bzz c44 cjb2 cpaldjvu csepdjvu ddjvu djvm djvmcvt djvudump \
            djvuextract djvumake djvups djvused djvuserve djvutoxml djvutxt djvuxmlparser
do
    cp "$dwdir/$name.exe" "$target/"
done
if test -r "$dwdir/djview.exe"; then
    cp "$dwdir/djview.exe" "$target/"
else
    cp "$djsrc/release/djview.exe" "$target/"
fi
# Qt selects plugins using the viewer's actual module imports.
"$qtdir/bin/windeployqt" --release --no-compiler-runtime --no-translations \
    --dir "$target" --plugindir "$target/plugins" "$target/djview.exe"
test -r "$target/plugins/platforms/qwindows.dll"
printf '[Paths]\nPlugins=plugins\n' > "$target/qt.conf"
if test -n "${OPENSSL_BIN:-}"; then
    if test "$arch" = x86 && test -f "$target/Qt5Core.dll" &&
       test ! -f "$OPENSSL_BIN/libssl-3.dll"; then
        sslver=1_1
    fi
    cp "$OPENSSL_BIN/libssl-$sslver.dll" "$OPENSSL_BIN/libcrypto-$sslver.dll" "$target/"
fi

cp "$dwdir/libdjvulibre.dll" "$dwdir/libdjvulibre.lib" "$dwdir/libz.dll" "$target/"
if test "$arch" = x86 && test ! -f "$dwdir/jpeg62.dll"; then
    cp "$dwdir/libjpeg.dll" "$dwdir/libtiff.dll" "$target/"
else
    cp "$dwdir/jpeg62.dll" "$dwdir/tiff.dll" "$target/"
fi
cp "$msredist" "$target/vcredist_$arch.exe"
find "$target" -name '*.dll' -exec chmod 0755 {} +

mkdir -p "$target/share" "$target/include/libdjvu" "$target/doc"
cp -R "$djdir/share/djvu" "$target/share/"
cp "$djdir/libdjvu/miniexp.h" "$djdir/libdjvu/ddjvuapi.h" "$target/include/libdjvu/"
if test -z "${DJVIEW_TRANSLATIONS:-}"; then
    (cd "$djsrc" && "$qtdir/bin/lrelease" djview.pro)
fi
translations="$target/share/djvu/djview4"
mkdir -p "$translations"
cp "${DJVIEW_TRANSLATIONS:-$djsrc}/"*.qm "$translations/"
for qm in "$qtdir/translations/"qt_*.qm "$qtdir/translations/"qtbase_*.qm; do
    test -f "$qm" || continue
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

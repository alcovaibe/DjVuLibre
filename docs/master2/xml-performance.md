# XML export without image decoding

[Issue 5](https://github.com/alcovaibe/DjVuLibre/issues/5) · [P2 work log](p2.md)

A document export previously decoded each page and its image dependencies
before XML serialization. On a complete, unmodified DJVU page with a leading
INFO chunk, [DjVuDocument](../../libdjvu/DjVuDocument.cpp) now reads the page
header into a local DjVuInfo and skips the raster chunks. It never writes
the temporary information into the shared file or marks that file decoded.

[DjVuImage](../../libdjvu/DjVuImage.cpp) uses one XML writer for both paths.
It swaps the dimensions on odd quarter turns. The existing readers obtain
the requested text, annotations (including shared annotations) and metadata
directly from their chunks. Text expansion, escaping and serialization still
take time. A successful export does not check the integrity of image data.

Files with missing dependencies, a modified or active decoder state, unusual
headers or other image formats use the original page loader. The fallback
decision precedes output of the page, so an error writing XML cannot trigger
a second copy. No public method signature or object layout changed.

## Measurements on 30 December 2026

Both Linux x86-64 builds used GCC 14.2 with optimization enabled. The
baseline was [aa8facb](https://github.com/alcovaibe/DjVuLibre/commit/aa8facb09f97b7eeb8c9004a52551497ae26de99).
The comparison used the 48-page Russian book in this repository. Times
include launching djvutoxml and collecting stdout. The test warms both
commands and alternates their order for five timed pairs.

| Export | Baseline median | New median | Speedup |
| --- | ---: | ---: | ---: |
| Default, including OCR and annotations | 0.9032 s | 0.3530 s | 2.56× |
| Both text and annotations disabled | 0.5602 s | 0.0207 s | 27.05× |

These are separate workloads. Each timed output matched its own baseline
byte for byte. Timings depend on the machine and document. There is no
fixed threshold for passing the regression.

The [comparison](../../tests/master2/xml-performance.py) also matched the
default output of all six bundled documents (219 pages). It checks a
standalone page with METa and METz, shared links, rotations, a selected
page and the text and annotation switches on bundled and indirect books.
The legacy OCR in djvu2spec.djvu contains non-UTF-8 bytes. The comparison
checks bytes and page counts there without claiming that the old output
is well-formed XML. It parses the other five exports as XML as well.

## Repeat the checks

Use two separate Linux installation prefixes with XML tools enabled, a
checkout of master2 and its configured build directory. Use absolute paths.
Run from the checkout. The baseline and candidate should differ only in
the code under comparison, with the same output formatting and toolchain.

```sh
python3 tests/master2/xml-performance.py "$BASELINE" "$PREFIX" "$PWD"
python3 tests/master2/xml-regression.py "$PREFIX" "$PWD"
c++ -DHAVE_CONFIG_H -I"$BUILD" -Ilibdjvu tests/master2/xml-decode.cpp \
    -L"$PREFIX/lib" -ldjvulibre -o "$BUILD/xml-decode"
export LD_LIBRARY_PATH="$PREFIX/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
for sample in doc/*.djvu
do
    "$BUILD/xml-decode" "$sample" || exit 1
done
```

The [C++ check](../../tests/master2/xml-decode.cpp) holds the first page
file across calls. On each sample, XML export left the decoder idle, the
subsequent image decode succeeded on the same file and a second export
matched the first. The baseline returned code 4 on the Russian book
because its first export had already decoded the image.

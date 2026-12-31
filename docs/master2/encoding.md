# Reading document text as UTF-8

[Build and test guide](README.md) · [Dependency measurements](dependencies.md#sixth-pass-after-1db94a1)

DjVuLibre decodes document text to UTF-8 in memory. Opening, rendering,
searching or extracting text does not rewrite the input. Editing and
explicitly saving via the existing tools still writes a document. Keep
the original when repairing a file whose encoding is uncertain. A
replacement character cannot recover a missing charset declaration.

## Input selection

1. At the start of each independent text stream or length-delimited
   field, check the longest complete byte order mark first. For example,
   `FF FE 00 00` selects UTF-32LE. Do not consume a possible UTF-16 mark
   until the next bytes or end of input settle the choice. Consume one
   mark. A subsequent U+FEFF is text. A mark wins over an inconsistent
   declaration or caller hint.
2. XML also recognizes a leading `<` in wide encodings and the CP037
   `<?xm` signature. For an ASCII-compatible declaration, read through
   the closing `>` and select the named encoding before reading the
   body. Both kinds of quotes and spaces around `=` are accepted. The
   parser does not rewind the body or switch encodings a second time.
3. For non-XML streams with a known encoding, pass the existing enum or
   charset name to `GUTF8String::create`, `UnicodeByteStream::set_encoding`
   or `set_encodetype` as appropriate. Unmarked, unlabelled text defaults
   to UTF-8. There is no reliable way to distinguish Windows-1251,
   Windows-1252 and other single-byte code pages from bytes alone.
   No locale-dependent guessing takes place.

| Input | Built-in handling |
| --- | --- |
| UTF-8 | Optional `EF BB BF` |
| UTF-16BE, UTF-16LE | `FE FF`, `FF FE`, including surrogate pairs |
| UTF-32BE, UTF-32LE | `00 00 FE FF`, `FF FE 00 00` |
| UCS-4 orders 2143 and 3412 | `00 00 FF FE`, `FE FF 00 00` |
| Latin-1 | `ISO-8859-1`, `LATIN1` |
| Windows-1251, Windows-1252 | `WINDOWS-1251`, `CP1251`, `WINDOWS-1252`, `CP1252` |
| EBCDIC US/Canada | `EBCDIC`, `IBM037`, `CP037`, `EBCDIC-CP-US` |

Names are case insensitive. Explicit orders are recommended for bare
wide buffers. The order-neutral UTF-16/UCS-2 and UTF-32/UCS-4 enum
paths retain host order when no signature is present. Other named
conversions use the configured system `iconv` if available. An
unsupported label raises a conversion error. No new library is required.

## Implementation contracts

[TextCodec.h](../../libdjvu/TextCodec.h) is a private header shared by
the readers and the command-line tools. It validates scalar values,
checks truncated units, decodes unaligned bytes and optionally reports
the input and output byte interval for each character.
[GUnicode.cpp](../../libdjvu/GUnicode.cpp) adds the named encodings and
keeps unfinished bytes and conversion state between reads. To finish a
sequence of `GUTF8String::create` calls, pass a zero-length block with
the last `get_remainder()`. A seek resets pending bytes and shift state.
`UnicodeByteStream::gets` returns complete characters. The first
character can exceed a smaller byte limit, so a reader can make progress.

Strict validation rejects overlong forms, isolated continuation bytes,
surrogates, values above U+10FFFF and incomplete sequences. Text readers
use U+FFFD for malformed input and embedded NUL, retaining later text.
The raw byte stream, binary MiniExp strings, native paths, IFF identifiers,
component lookup keys and the historical low-level character helpers
retain their original roles. No installed C declaration changed.

* `TXTa` and `TXTz` store the byte count and zone tree in the original
  coordinates. Decode relative offsets first. For a converted payload,
  sort two boundaries per zone, then move them as characters are emitted.
  Starts and ends inside a character expand outwards. Empty zones stay
  empty. The geometric rectangles and reading order stay intact.
  Older XML imports count a terminal zero in the byte payload. Ignore
  one such terminator for byte strings only. On explicit encode,
  reject counts or offsets outside the on-disk widths.
* Read each `ANTa` or decompressed `ANTz` before parsing. The C and C++
  readers also validate the bytes reconstructed from quoted escapes.
  The C API confines this step to the new annotation expressions.
  `METa` and decompressed `METz` use the XML input rules on export.
* `NAVM` bookmark labels and destinations have independent lengths.
  `DIRM` display titles have a zero terminator, so arbitrary UTF-16
  and UTF-32 data cannot be embedded in that field. Keep file names
  and IDs intact so indirect documents can still resolve their children.
* `djvused` reads both script files and standard input in blocks.
  `csepdjvu` decodes each PostScript string after reconstructing the
  escaped bytes. Binary masks and image data never enter the decoder.

The wide `GStringRep::substr` overloads take an exclusive end index
in input units. The regular UTF-16 and UTF-32 constructors pass a zero
start and a unit count. For a nonnegative bound the buffer need not
have a trailing zero. An unfinished pair at that boundary stops the
legacy conversion. Use the streaming decoder above for fragmented
input. `getbuf` detaches a writable copy before returning its address.
The XML parser associates text after a tag with the last child seen,
preserving the order of mixed content across a write and read.

## Regression checks

Run `make check` in both [native build profiles](README.md). The tests
include the following cases.

* [Unicode input](../../tests/master2/switch-unicode.cpp) covers seven
  signatures at different block sizes, partial scalars, legacy names,
  quoted XML declarations, stream restarts, multibyte delimiters, and
  optional Shift_JIS, ISO-2022-JP and UTF-7 state.
* [OCR zones](../../tests/master2/lizard-text.cpp) checks plain and
  compressed chunks, selection, parent pointers, round trips, old
  terminators and range overflow. [Annotations](../../tests/master2/annotation-io.cpp)
  checks both annotation APIs. [Strings](../../tests/master2/string-conversion.cpp)
  checks supplemental characters and invalid numeric XML references.
* [Directories](../../tests/master2/stream-structures.cpp) covers both
  versions and both storage modes. [Tool tests](../../tests/master2/build-check.sh)
  include marked files, standard input and escaped wide OCR. They compare
  the input files before and after the read.

For a migration comparison, `old` and `new` are installed full builds
of [1db94a1](https://github.com/alcovaibe/DjVuLibre/commit/1db94a1241217d107e8b663c027bb20839cb26d9)
and this revision, and `build` is the configured new build directory.
Run from the source root.

```sh
bash tests/master2/compare.sh "$old" "$new" . --utf8
python3 tests/master2/xml-performance.py "$old" "$new" . --utf8 --runs 1
python3 tests/master2/xml-regression.py "$new" . --build "$build"
```

Both comparison commands retain strict byte comparison by default.
The optional `--utf8` mode uses an independent Python UTF-8 decoder
on the old output from `doc/djvu2spec.djvu` alone. This 1999 document
has 43 unlabelled invalid OCR bytes across its 39 pages. Each produces
one U+FFFD. All other output bytes must match. In this mode all six XML
exports must also parse. The original fixture remains unchanged.

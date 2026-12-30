# Reducing class dependencies on master2

[Build and test guide](README.md) · [Baseline b25aab9](https://github.com/alcovaibe/DjVuLibre/commit/b25aab9ed968e8ac9dccfdf8668325ef21552a7c)

The baseline has 77 class dependency results. This review starts with
the seven highest counts from the full Linux build, including both
classes at 48. CodeQL counts distinct source types per class, including
base classes, field types, function signatures, template types and
uses in method bodies. A result stays open above ten dependencies.
A lower count can still leave a result open.

Keep the public API, binary layout and existing exported C++ methods.
Separate the work done inside those methods without lowering the
threshold or excluding files. The [quality suite](../../tests/master2/quality.qls)
covers five maintainability checks. The counts here describe coupling
at class level. Moving an operation out of one class need not remove a
library dependency or a source file include.

## DjVuDocument

Directory lookup now has separate paths for legacy and current formats.
The two page lookup overloads share the same decoder setup. The document
still owns the initialization thread, pending requests and cache routes.
A private [thumbnail encoder](../../libdjvu/DjVuThumbnail.h) handles
pixmap, mask and blank-page fallbacks. The caller chooses the aspect
ratio and controls when to rewind the result. TH44 extraction from a
stored thumbnail remains separate from rendering a new one.

Use a metadata-only XML read and a full decode when comparing output.
The optimized XML writer still calls a private DjVuImage method through
the existing friendship. No new public accessor is needed.

## DjVuDocEditor

The editor collects page IDs before changing positions and builds the
reverse include graph independently of the editor cache. When retiring
thumbnails it clears requests under the queue lock, then releases the
lock before touching the directory. Thumbnail generation reuses the
document encoder. Writing the indirect DIRM and optional NAVM is
separate from saving individual files.

The optional two-page [regression](../../tests/master2/field-groups.cpp)
generates both thumbnails, moves page zero, writes a bundled document
in memory and compares every stored TH44 byte with the thumbnail for
the original page ID. It also checks the remaining ID after deletion.

```sh
"$BUILD/tests/master2/field-groups" "$PWD/doc/lizard2002.djvu"
```

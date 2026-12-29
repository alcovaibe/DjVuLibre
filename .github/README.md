# DjVuLibre

DjVuLibre is a C++ library and a set of command-line tools for creating, decoding and editing DjVu documents.

> **Independent development branch.** [alcovaibe](https://github.com/alcovaibe) maintains `master2` for downstream work and Android compatibility testing.
> [SourceForge](https://sourceforge.net/p/djvu/djvulibre-git/) hosts the upstream project. The [mirror branch](https://github.com/alcovaibe/DjVuLibre/tree/master) tracks its sources.

## Work on master2

[Branch policy and local tests](../docs/master2/README.md) · [Issue register](../docs/master2/issues.csv) · [Fork issues](https://github.com/alcovaibe/DjVuLibre/issues?q=is%3Aissue+-label%3Asourceforge) · [SourceForge archive](https://github.com/alcovaibe/DjVuLibre/issues?q=is%3Aissue+label%3Asourceforge)

Use `master2` as the base for downstream work. Imported tickets keep the `sourceforge` label and follow the original tracker.
Fork releases use the `master2-v` tag prefix. Releases marked **SourceForge archive** preserve upstream packages.

[Original README and build instructions](../README) · [Decoder C API](../libdjvu/ddjvuapi.h) · [Release history](../NEWS)

## Working with DjVu

- Render pages with [ddjvu](../tools/ddjvu.1) or extract an existing text layer with [djvutxt](../tools/djvutxt.1).
- Open a document on the desktop with [DjView](https://github.com/alcovaibe/DjView), the separate Qt viewer.
- Convert PDF or PostScript to DjVu with [djvudigital](../tools/djvudigital.1) and the [GSDjVu](https://github.com/alcovaibe/GSDjVu) drivers for Ghostscript.

## History, authorship and license

Yann LeCun started the DjVu project at AT&T Labs Research in 1996. Léon Bottou, Patrick Haffner, Paul Howard and Yoshua Bengio were among the early researchers.
After LizardTech released the DjVu reference library under the GPL in 2000, Bottou and other contributors developed DjVuLibre from that code.
The [project credits](https://djvu.sourceforge.net/credits.html) describe their contributions.

DjVuLibre has used GNU GPL version 2 or later since version 3.5.19. Earlier releases used GPL version 2 only.
See [COPYRIGHT](../COPYRIGHT) for the original notices and [COPYING](../COPYING) for the license text.

## Using the SourceForge archive

The archive notes in [GitHub Releases](https://github.com/alcovaibe/DjVuLibre/releases) list the original [SourceForge files](https://sourceforge.net/projects/djvu/files/DjVuLibre/) and their upload dates.
Choose the asset whose name matches the release notes. GitHub generates the two **Source code** archives separately from the Git tag.

Save `SHA256SUMS` from the same release alongside your download. With GNU Coreutils, run this command in that directory and look for `OK` next to the filename.

```sh
sha256sum --ignore-missing -c SHA256SUMS
```

Imported [issues](https://github.com/alcovaibe/DjVuLibre/issues?q=is%3Aissue) cover the shared DjVu trackers.
Their descriptions record the original reporter, date and SourceForge link. The creation dates on GitHub reflect the import.

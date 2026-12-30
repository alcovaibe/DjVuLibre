# Windows release notes and archived downloads

## Did the November 2020 Windows update restore PDF export?

**The release notes leave this unconfirmed.** [Issue 35](https://github.com/alcovaibe/DjVuLibre/issues/35)
asks about a 2020 download. Two Windows installers appeared that November.
The [18 November installer](#djvulibre-3527-and-djview-411) kept
DjVuLibre 3.5.27 and DjView 4.11 and identified Qt 5.15.1. The
[20 November installer](#djvulibre-3528-and-djview-412) updated both
components to DjVuLibre 3.5.28 and DjView 4.12.

- **DjView menu.** [4.1](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L108-L113) introduced TIFF and PDF export.
  [4.8](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L43-L49) mentions Win32 export fixes without naming a format.
  [4.11](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L11-L20) says nothing about PDF.
  [4.12](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L2-L8) records fixes in `tiff2pdf.c`. None of these entries
  confirms that either November installer exposed a working PDF command.
- **Command line.** [DjVuLibre 3.5.21](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L94-L98) added PDF output to
  `ddjvu`. [3.5.28](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L14-L26) reports TIFF generation improvements.
  The viewer and the command-line converter need separate tests.

No historical installer was run for these notes. To check a specific
package, record its SHA-256, try PDF export in DjView and run the bundled
`ddjvu -format=pdf input.djvu output.pdf` separately. Reopen each output
and compare the selected pages, their order and the rendered content.

## Archived Windows files

The migration inventory for the [SourceForge Windows directory](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/)
accounts for 32 files in 18 folders, comprising 17 installers, five ZIPs
and ten tar archives. Filenames link to the GitHub archive. Each entry
also links to the original SourceForge download and gives the original
file timestamp, size in bytes and SHA-256 recorded during migration.
The timestamps describe uploads. Version highlights come from
[DjVuLibre NEWS](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS) and [DjView NEWS](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS). A series entry can cover
several package revisions without a separate changelog for each suffix.
The `-src.tar.bz2` files are source archives.

To check a downloaded file in PowerShell, compare the result of
`(Get-FileHash -Algorithm SHA256 -LiteralPath 'filename.exe').Hash`
with its digest below, ignoring letter case.

### DjVuLibre 3.5.29 and DjView 4.12

DjVuLibre added tests for damaged files and addressed Clang warnings. The viewer version is the same as in the 20 November 2020 package. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L7-L11) · [Viewer notes](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L2-L8)

- [DjVuLibre-3.5.29_DjView-4.12_Setup.exe](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.29/DjVuLibre-3.5.29_DjView-4.12_Setup.exe) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.29%2B4.12/DjVuLibre-3.5.29_DjView-4.12_Setup.exe/download)\
  2025-07-14 02:04:29 UTC · 23642825 bytes\
  SHA-256 `92233fbf891c63f3fb7a0b5e1ce108baa4c29a40c89a442d1313f883aae84670`

### DjVuLibre 3.5.28 and DjView 4.12

The Windows build moved to Visual Studio 2019. DjVuLibre fixed a 2 GB stream limit and improved TIFF generation. DjView addressed Qt 5.15 compatibility and fixed code in `tiff2pdf.c`. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L14-L26) · [Viewer notes](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L2-L8)

- [DjVuLibre-3.5.28_DjView-4.12_Setup.exe](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.28/DjVuLibre-3.5.28_DjView-4.12_Setup.exe) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.28%2B4.12/DjVuLibre-3.5.28_DjView-4.12_Setup.exe/download)\
  2020-11-20 18:54:04 UTC · 23631653 bytes\
  SHA-256 `16c0a63926d0380280f35c8d9570efe01032c03c262ba61aa72a341b8cb58469`

### DjVuLibre 3.5.27 and DjView 4.11

DjView 4.11 added high-DPI and pinch-gesture support and fixed annotation display issues. The 2020 filename identifies Qt 5.15.1. The 2018 filename gives no Qt version. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L29-L38) · [Viewer notes](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L11-L20)

- [DjVuLibre-3.5.27_DjView-4.11_Qt5.15.1_Setup.exe](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.27/DjVuLibre-3.5.27_DjView-4.11_Qt5.15.1_Setup.exe) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.27%2B4.11/DjVuLibre-3.5.27_DjView-4.11_Qt5.15.1_Setup.exe/download)\
  2020-11-18 18:50:58 UTC · 23630490 bytes\
  SHA-256 `9071181101b01672b242dcb9272c27673e5fe5342b7fb261827836eb057191d6`
- [DjVuLibre-3.5.27_DjView-4.11_Setup.exe](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.27/DjVuLibre-3.5.27_DjView-4.11_Setup.exe) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.27%2B4.11/DjVuLibre-3.5.27_DjView-4.11_Setup.exe/download)\
  2018-08-07 02:03:11 UTC · 8976283 bytes\
  SHA-256 `dd147600f10e891b613dc1790e25f2d568154ca65777b060f1aa6ff91ae4e0b3`

### DjVuLibre 3.5.27 with DjView 4.10, 4.10.1 and 4.10.4

The library addressed deadlocks and large-file handling. DjView 4.10 supported Qt 4 and Qt 5 and added a slideshow mode. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L29-L38) · [Viewer notes](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L23-L30)

- [DjVuLibre-3.5.27_DjView-4.10.4_Setup.exe](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.27/DjVuLibre-3.5.27_DjView-4.10.4_Setup.exe) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.27%2B4.10/DjVuLibre-3.5.27_DjView-4.10.4_Setup.exe/download)\
  2015-11-22 17:54:48 UTC · 8973281 bytes\
  SHA-256 `1592e304888ff80f012c1ea8351a8cf79d973b852cfa7ebd609e57cc59d2c3c7`
- [DjVuLibre-3.5.27_DjView-4.10.1_Setup.exe](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.27/DjVuLibre-3.5.27_DjView-4.10.1_Setup.exe) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.27%2B4.10/DjVuLibre-3.5.27_DjView-4.10.1_Setup.exe/download)\
  2015-03-20 16:17:44 UTC · 8972570 bytes\
  SHA-256 `7d3675934c13afe93dcf5e30c20bf1ba7465e3d2bca66b5f6c8402da8658a42c`
- [DjVuLibre-3.5.27_DjView-4.10_Setup.exe](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.27/DjVuLibre-3.5.27_DjView-4.10_Setup.exe) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.27%2B4.10/DjVuLibre-3.5.27_DjView-4.10_Setup.exe/download)\
  2015-02-12 15:49:44 UTC · 8981563 bytes\
  SHA-256 `9cd32a860d0df2fdba8b8a6adc5c53c1e72219e1b03dc6b468b0c49ddfba336a`

### DjVuLibre 3.5.25.4 and DjView 4.9.2

The 3.5.25 series added a way for `ddjvu` to skip damaged pages. DjView 4.9 introduced automatic reload and remembered reading positions. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L55-L63) · [Viewer notes](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L33-L40)

- [DjVuLibre-3.5.25.4_DjView-4.9.2_Setup.exe](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.25.4/DjVuLibre-3.5.25.4_DjView-4.9.2_Setup.exe) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.25%2B4.9/DjVuLibre-3.5.25.4_DjView-4.9.2_Setup.exe/download)\
  2013-06-02 19:47:22 UTC · 8961067 bytes\
  SHA-256 `adae4f75555afe2468f9bb9f394e1b890460d4d65487fe20c60cd9493959e61c`

### DjVuLibre 3.5.24 and DjView 4.8

DjView fixed Windows export issues and added luminance inversion and configurable mouse-wheel zoom. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L66-L73) · [Viewer notes](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L43-L49)

- [DjVuLibre+DjView-3.5.24+4.8-Setup.exe](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.24/DjVuLibre%2BDjView-3.5.24%2B4.8-Setup.exe) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.24%2B4.8/DjVuLibre%2BDjView-3.5.24%2B4.8-Setup.exe/download)\
  2011-11-24 21:36:47 UTC · 8119148 bytes\
  SHA-256 `0916e603c79975a8cbb1606204a7dab27e353347fee6b0b56b35acf399bc91a1`

### DjVuLibre 3.5.24 with DjView 4.7 and 4.7c

DjVuLibre added XMP commands to `djvused`. DjView 4.7 fixed a crash during rapid page changes and corrected continuous-mode scrollbars. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L66-L73) · [Viewer notes](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L52-L56)

- [DjVuLibre+DjView-3.5.24+4.7c-Setup.exe](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.24/DjVuLibre%2BDjView-3.5.24%2B4.7c-Setup.exe) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.24%2B4.7/DjVuLibre%2BDjView-3.5.24%2B4.7c-Setup.exe/download)\
  2011-05-26 05:49:13 UTC · 8114608 bytes\
  SHA-256 `ff39bd53dfeff6fbd625dbb6b6b8f55ca7007f2dfc3048643824a2346af124ed`
- [DjVuLibre+DjView-3.5.24+4.7-Setup.exe](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.24/DjVuLibre%2BDjView-3.5.24%2B4.7-Setup.exe) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.24%2B4.7/DjVuLibre%2BDjView-3.5.24%2B4.7-Setup.exe/download)\
  2011-03-09 06:18:59 UTC · 8114429 bytes\
  SHA-256 `d69bdd98a0f763757660306a25e10000d4349a7f1c394561e2524364b076dd71`

### DjVuLibre 3.5.23, 3.5.23b and 3.5.23c with DjView 4.6 and 4.6b

The library added a UTF-8 filename API. The viewer improved non-ASCII filenames and suffix handling in export and save dialogs. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L76-L86) · [Viewer notes](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L59-L65)

- [DjVuLibre+DjView-3.5.23c+4.6b-Setup.exe](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.23/DjVuLibre%2BDjView-3.5.23c%2B4.6b-Setup.exe) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.23%2B4.6/DjVuLibre%2BDjView-3.5.23c%2B4.6b-Setup.exe/download)\
  2011-01-09 01:13:34 UTC · 6945119 bytes\
  SHA-256 `a21b1d9351631d306b64be61d344bfed559a13f641dae4320247b39c465c42f7`
- [DjVuLibre+DjView-3.5.23b+4.6-Setup.exe](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.23/DjVuLibre%2BDjView-3.5.23b%2B4.6-Setup.exe) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.23%2B4.6/DjVuLibre%2BDjView-3.5.23b%2B4.6-Setup.exe/download)\
  2010-10-11 05:52:08 UTC · 6941181 bytes\
  SHA-256 `3b986a2fbb1c35a91750ae0d29232c111a52883bd99eb14d20805bc9f5592203`
- [DjVuLibre+DjView-3.5.23+4.6-Setup.exe](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.23/DjVuLibre%2BDjView-3.5.23%2B4.6-Setup.exe) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.23%2B4.6/DjVuLibre%2BDjView-3.5.23%2B4.6-Setup.exe/download)\
  2010-08-15 03:05:52 UTC · 6940110 bytes\
  SHA-256 `ffd85e6799b9977604c3dae0b161f0c831c0c68f0e0c30fb78f03e99eea3d8f7`

### DjVuLibre 3.5.22 and DjView 4.5b

The library received bug fixes. The 4.5 viewer series added an advanced hidden-text display mode. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L88-L92) · [Viewer notes](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L68-L76)

- [DjVuLibre+DjView-3.5.22+4.5b-Setup.exe](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.22/DjVuLibre%2BDjView-3.5.22%2B4.5b-Setup.exe) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.22%2B4.5/DjVuLibre%2BDjView-3.5.22%2B4.5b-Setup.exe/download)\
  2010-04-03 18:11:27 UTC · 6939455 bytes\
  SHA-256 `fa70f4ec2d05bb9b76840a45a1de8ea3afea9e676ea964b92ac22e2904d3638b`

### DjVuLibre 3.5.21 and DjView 4.5

DjView added support for displaying annotations and hidden text in the magnifying lens. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L94-L98) · [Viewer notes](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L68-L76)

- [DjVuLibre+DjView-3.5.21+4.5-Setup.exe](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.21/DjVuLibre%2BDjView-3.5.21%2B4.5-Setup.exe) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.21%2B4.5/DjVuLibre%2BDjView-3.5.21%2B4.5-Setup.exe/download)\
  2009-07-30 02:38:33 UTC · 7752863 bytes\
  SHA-256 `8a124e89ad9edcbe4693377c5cf77210453bb67074a2777e4cd09ac5a7f702f9`

### DjVuLibre 3.5.21 and DjView 4.4

The library improved multicore performance and `ddjvu` gained PDF output. DjView added Russian translation and right-to-left page pairs. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L94-L98) · [Viewer notes](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L79-L90)

- [DjVuLibre+DjView-3.5.21+4.4-Setup.exe](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.21/DjVuLibre%2BDjView-3.5.21%2B4.4-Setup.exe) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.21%2B4.4/DjVuLibre%2BDjView-3.5.21%2B4.4-Setup.exe/download)\
  2008-10-04 19:07:35 UTC · 7741889 bytes\
  SHA-256 `1bbf3718c5ff53fe8b133a3f34e83e126b7ad9de816d44c96ba21dc874826bc7`

### DjVuLibre 3.5.20 and DjView 4.3

DjView added undo and redo, plus German and Czech translations. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L100-L103) · [Viewer notes](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L93-L97)

- [djvulibre-3.5.20+djview-4.3-win32.zip](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.20/djvulibre-3.5.20%2Bdjview-4.3-win32.zip) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.20%2B4.3/djvulibre-3.5.20%2Bdjview-4.3-win32.zip/download)\
  2008-02-29 18:22:47 UTC · 6432904 bytes\
  SHA-256 `e77cad18c341e21bbf79051c716f6998de5047ab094f82f139c42b93d2bf9f61`

### DjVuLibre 3.5.20 and DjView 4.2

DjVuLibre added hyperlink handling in `csepdjvu` and `djvudigital`. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L100-L103) · [Viewer notes](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L100-L105)

- [djvulibre-3.5.20+djview-4.2-win32.zip](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.20/djvulibre-3.5.20%2Bdjview-4.2-win32.zip) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.20%2B4.2/djvulibre-3.5.20%2Bdjview-4.2-win32.zip/download)\
  2007-12-07 06:39:30 UTC · 8293303 bytes\
  SHA-256 `5a9a3f4eec306f92724e674daa80ef8aca71622b20fe4f409db2f6c87bbe32bc`

### DjVuLibre 3.5.19 and DjView 4.2

DjView introduced a recent-files menu and an Open Location action. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L105-L111) · [Viewer notes](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L100-L105)

- [djvulibre-3.5.19+djview-4.2-win32.zip](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.19/djvulibre-3.5.19%2Bdjview-4.2-win32.zip) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.19%2B4.2/djvulibre-3.5.19%2Bdjview-4.2-win32.zip/download)\
  2007-11-10 18:50:12 UTC · 8053761 bytes\
  SHA-256 `488bab17e74569c2126f7568fa45b32df828b9d77a8209887929592ae64a2b44`

### DjVuLibre 3.5.19-1 and DjView 4.1-2

DjVuLibre 3.5.19 changed its license from GPL version 2 only to GPL version 2 or later. DjView 4.1 added TIFF and PDF export. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L105-L111) · [Viewer notes](https://github.com/alcovaibe/DjView/blob/78e9f40666cf8af5b59f6b47bb013f40411ace99/NEWS#L108-L113)

- [djvulibre-3.5.19-1+djview-4.1-2-win32.zip](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.19/djvulibre-3.5.19-1%2Bdjview-4.1-2-win32.zip) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.19%2B4.1/djvulibre-3.5.19-1%2Bdjview-4.1-2-win32.zip/download)\
  2007-07-29 20:42:18 UTC · 6589329 bytes\
  SHA-256 `60eb92392e0294dd13eddf9bb5890b613b90474de686c9bc8b692e91a91be686`

### DjVuLibre 3.5.17-1

The supplied Visual C++ projects could build the command-line tools for Win32. The library also received API improvements. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L127-L135)

- [djvulibre-3.5.17-1.tar.bz2](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.17/djvulibre-3.5.17-1.tar.bz2) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.17/djvulibre-3.5.17-1.tar.bz2/download)\
  2006-03-23 19:43:11 UTC · 1744348 bytes\
  SHA-256 `0989432bd0909a126e677b92aa6a0ff0e006ccc2625fb9800ca5aa9e7e978796`
- [djvulibre-3.5.17-1-win32.zip](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.17/djvulibre-3.5.17-1-win32.zip) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.17/djvulibre-3.5.17-1-win32.zip/download)\
  2006-03-23 19:43:06 UTC · 3911214 bytes\
  SHA-256 `07be44e987e07d542ee195f5577cb2b8c4e16c14ff69ae1e4af5e075c47ba2de`
- [djvulibre-3.5.17-1-src.tar.bz2](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.17/djvulibre-3.5.17-1-src.tar.bz2) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.17/djvulibre-3.5.17-1-src.tar.bz2/download)\
  2006-03-23 19:42:52 UTC · 2319705 bytes\
  SHA-256 `1444148db376670b18acf135bc61efe21a1398035c3c8fe50d85365b186ee184`

### DjVuLibre 3.5.11 revisions 2 and 3

The release corrected toolbar arguments and fixed `djvm`. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L174-L180)

- [djvulibre-3.5.11-3.tar.bz2](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.11/djvulibre-3.5.11-3.tar.bz2) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.11/djvulibre-3.5.11-3.tar.bz2/download)\
  2003-05-03 02:52:42 UTC · 6368217 bytes\
  SHA-256 `baec10d0cfa2900cbb935a2d8cee03947fee9cf22df87de0c86c563fdd1e08c6`
- [djvulibre-3.5.11-3-src.tar.bz2](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.11/djvulibre-3.5.11-3-src.tar.bz2) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.11/djvulibre-3.5.11-3-src.tar.bz2/download)\
  2003-05-03 02:46:04 UTC · 1348654 bytes\
  SHA-256 `ffe02d7eb9be3b747016ec9841411eaac5e47ec9a52dd2ba2e2f1592fc417510`
- [djvulibre-3.5.11-2.tar.bz2](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.11/djvulibre-3.5.11-2.tar.bz2) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.11/djvulibre-3.5.11-2.tar.bz2/download)\
  2003-04-30 01:29:19 UTC · 6332035 bytes\
  SHA-256 `f2f175701018963cf48988a1e72694d324c829ac06cfe723a355219c84742f92`
- [djvulibre-3.5.11-2-src.tar.bz2](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.11/djvulibre-3.5.11-2-src.tar.bz2) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.11/djvulibre-3.5.11-2-src.tar.bz2/download)\
  2003-04-30 01:22:48 UTC · 1310886 bytes\
  SHA-256 `f0ed8cff67a8afc5491de2a0318347f92485e24df395cfa6be8c02ffec82f8cf`

### DjVuLibre 3.5.10 revisions 1 and 2

Mouse-wheel support, continuous reading with the space bar and booklet printing were added. [Library notes](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L182-L193)

- [djvulibre-3.5.10-2.tar.bz2](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.10/djvulibre-3.5.10-2.tar.bz2) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.10/djvulibre-3.5.10-2.tar.bz2/download)\
  2003-04-12 01:48:15 UTC · 4704930 bytes\
  SHA-256 `0bbd5b5985b4e1e35fbc23dcc2ac5eacf3a07178ecb2bfb7883c299c2e0f904d`
- [djvulibre-3.5.10-2-src.tar.bz2](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.10/djvulibre-3.5.10-2-src.tar.bz2) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.10/djvulibre-3.5.10-2-src.tar.bz2/download)\
  2003-04-12 01:19:28 UTC · 1091239 bytes\
  SHA-256 `39455888f43a3e61106c5bda3d169cd36ccedf671cc99bdabc46b8c4e6d379f1`
- [djvulibre-3.5.10-1-src.tar.bz2](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.10/djvulibre-3.5.10-1-src.tar.bz2) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.10/djvulibre-3.5.10-1-src.tar.bz2/download)\
  2003-03-30 04:41:32 UTC · 1086625 bytes\
  SHA-256 `a5aa81997e482575f5327f25213ea16b07d5e16ae541ae05e67871c00379a6a8`
- [djvulibre-3.5.10-1.tar.bz2](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.10/djvulibre-3.5.10-1.tar.bz2) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/3.5.10/djvulibre-3.5.10-1.tar.bz2/download)\
  2003-03-30 04:11:21 UTC · 4698339 bytes\
  SHA-256 `c5b1273d743015f5571091b1f9f763c97bbd92de7ed2b76e61839d6e80d820ed`

## Earlier Cygwin package

This [3.5.7](https://github.com/alcovaibe/DjVuLibre/blob/c51d95970206a601953a6eda62ecbae43fbd372e/NEWS#L208-L213) command-line archive was filed under DjVuLibre, outside the Windows directory. Its filename identifies a Cygwin32 build without a graphical interface.

- [djvulibre-3.5.7-cygwin32-nogui.tar.gz](https://github.com/alcovaibe/DjVuLibre/releases/download/release.3.5.7/djvulibre-3.5.7-cygwin32-nogui.tar.gz) · [SourceForge](https://sourceforge.net/projects/djvu/files/DjVuLibre/3.5.7/djvulibre-3.5.7-cygwin32-nogui.tar.gz/download)\
  2002-07-30 03:50:05 UTC · 6138274 bytes\
  SHA-256 `06613385155b57b78af79742f7f6cabde728f5589001671b6805f5dc0233bfd1`

## Local master2 work

The [Windows builds](windows-build.md) and [ARM64 kit](windows-arm64.md) are local development outputs. No `master2` release is published here. For a future download, use the [Windows release note template](windows-packaging.md#downstream-windows-release-note-template) and follow the [separate release channels](README.md#keep-releases-distinct). Keep archived filenames, bytes, tags and author credits intact.

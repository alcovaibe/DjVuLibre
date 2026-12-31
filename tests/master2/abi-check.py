#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare installed Linux DjVuLibre libraries and run precompiled client binaries."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def require(condition, reason):
    if not condition:
        raise SystemExit(reason)


def symbols(library, static):
    # Include weak definitions. Repeated instantiations in .a members are fine.
    args = ["nm", "-P", "-g" if static else "-D", "--defined-only", library]
    rows = subprocess.check_output(args, text=True).splitlines()
    exports = {tuple(line.split()[:2]) for line in rows if len(line.split()) >= 2}
    require(("ddjvu_context_create", "T") in exports, f"Missing API in {library}")
    return exports


def soname(library):
    output = subprocess.check_output(["readelf", "-d", library], text=True)
    found = re.findall(r"\(SONAME\).*?\[(.*?)\]", output)
    require(found == ["libdjvulibre.so.21"], f"Unexpected SONAME in {library}: {found}")


def check_headers(old, new):
    # Keep the byte comparison strict except for the exact MiniExp header
    # transition after eae819d. Any further edit needs its own review.
    numeric_fix = (
        "9e48b8b65f363c2b8b568ec95e92dfa93fe4d5aaf20bfe8b617a7fdfd80686c5",
        "ded0c8547d57bb1ec17ae1138a86862b234a05878401f8550ef15c7a3d54cb77",
    )
    for name in ("ddjvuapi.h", "miniexp.h"):
        headers = [(p / "include/libdjvu" / name).read_bytes() for p in (old, new)]
        if headers[0] != headers[1]:
            hashes = tuple(hashlib.sha256(data).hexdigest() for data in headers)
            require(name == "miniexp.h" and hashes == numeric_fix, f"Changed {name}")
            print("PASS reviewed MiniExp integer encoding change")


def check_clients(old, new, upstream=False, reference=None):
    # Link just once against the first prefix. Use the same binary with each DSO.
    with tempfile.TemporaryDirectory() as work:
        read = Path(work) / "read"
        legacy = Path(work) / "legacy"
        numbers = []
        for i, prefix in enumerate(dict.fromkeys((old, new))):
            for var, compiler, lang, mode in (("CC", "cc", "c", "c11"),
                                              ("CXX", "c++", "c++", "c++98")):
                # The inline code comes from the chosen header. The DSO
                # produces and consumes the same tags through miniexp_double.
                client = Path(work) / f"numbers-{i}-{mode}"
                subprocess.run([*shlex.split(os.environ.get(var, compiler)), f"-std={mode}",
                                f"-I{prefix / 'include'}", f"-L{old / 'lib'}", "-x", lang,
                                ROOT / "tests/master2/miniexp-numbers.c", "-ldjvulibre",
                                "-o", client], check=True)
                numbers.append(client)
        flags = [f"-I{old / 'include'}", f"-L{old / 'lib'}"]
        cflags = ["-DDJVU_TEST_RENDER_OUTPUT"]
        if upstream:
            cflags.append("-DDJVU_TEST_UPSTREAM_23")
        subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=c11", *cflags,
                        *flags, ROOT / "tests/master2/read.c", "-ldjvulibre", "-o", read],
                       check=True)
        subprocess.run([*shlex.split(os.environ.get("CXX", "c++")), "-std=c++98",
                        *flags, "-x", "c++", "-", "-ldjvulibre", "-o", legacy],
                       text=True, check=True, input=r"""
#include <libdjvu/ddjvuapi.h>
#include <libdjvu/miniexp.h>
#include <string.h>
int main() {
  ddjvu_context_t *ctx = ddjvu_context_create("old-client");
  if (!ctx) return 1;
  ddjvu_message_set_callback(ctx, 0, 0);
  ddjvu_context_release(ctx);
  const char *data = 0;
  minivar_t original(miniexp_lstring(3, "a\0b"));
  minivar_t copy(original);
  return miniexp_to_lstr(copy, &data) != 3 ||
         !data || memcmp(data, "a\0b", 3);
}
""")
        if reference is None:
            reference = {}
        for prefix in dict.fromkeys((old, new)):
            dirs = [str(prefix / "lib"), os.environ.get("LD_LIBRARY_PATH", "")]
            env = dict(os.environ, LD_LIBRARY_PATH=os.pathsep.join(filter(None, dirs)))
            for client in (legacy, read, *numbers):
                links = subprocess.check_output(["ldd", client], text=True, env=env)
                expected = str(prefix / "lib/libdjvulibre.so.21")
                require(f"libdjvulibre.so.21 => {expected} " in links, links)
            subprocess.run([legacy], env=env, check=True, timeout=30)
            for client in numbers:
                subprocess.run([client], env=env, check=True, timeout=30)
            for name, count in (("djvu2spec", 39), ("djvu3spec", 71),
                                ("djvulibre-book-en", 57), ("djvulibre-book-ru", 48),
                                ("lizard2002", 2), ("lizard2007", 2)):
                pixels = subprocess.check_output(
                    [read, ROOT / "doc" / (name + ".djvu"), str(count)], env=env, timeout=90)
                require(len(pixels) == count * 96 * 128, f"Incomplete output for {name}")
                require(pixels == reference.setdefault(name, pixels), f"Pixels changed for {name}")
            print(f"PASS C++98 and C11 clients built with {old} running with {prefix}")
        return reference


def api_layout(prefix):
    """Measure the C objects shared across the API 23/24 boundary."""
    fields = {
        "ddjvu_message_any_t": "tag context document page job",
        "struct ddjvu_message_error_s": "any message function filename lineno",
        "struct ddjvu_message_info_s": "any message",
        "struct ddjvu_message_newstream_s": "any streamid name url",
        "struct ddjvu_message_docinfo_s": "any",
        "struct ddjvu_message_pageinfo_s": "any",
        "struct ddjvu_message_relayout_s": "any",
        "struct ddjvu_message_redisplay_s": "any",
        "struct ddjvu_message_chunk_s": "any chunkid",
        "struct ddjvu_message_thumbnail_s": "any pagenum",
        "struct ddjvu_message_progress_s": "any status percent",
        "ddjvu_message_t": ("m_any m_error m_info m_newstream m_docinfo m_pageinfo "
                            "m_chunk m_relayout m_redisplay m_thumbnail m_progress"),
        "ddjvu_rect_t": "x y w h",
        "ddjvu_fileinfo_t": "type pageno size id name title",
        "ddjvu_pageinfo_t": "width height dpi rotation version",
        "miniexp_io_t": ("fputs fgetc ungetc data p_flags p_macrochar p_diezechar "
                         "p_macroqueue p_reserved"),
    }
    source = ["#include <stdio.h>", "#include <stddef.h>", "#include <libdjvu/ddjvuapi.h>",
              "#include <libdjvu/miniexp.h>", "int main(void) {"]
    for name, members in fields.items():
        source.append(f'printf("{name} %zu %zu", sizeof({name}), _Alignof({name}));')
        for field in members.split():
            source.append(f'printf(" %zu", offsetof({name}, {field}));')
        source.append('puts("");')
    source.append("return 0; }")
    with tempfile.TemporaryDirectory() as work:
        probe = Path(work) / "layout"
        subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=c11",
                        f"-I{prefix / 'include'}", "-x", "c", "-", "-o", probe],
                       input="\n".join(source), text=True, check=True)
        return subprocess.check_output([probe], text=True).splitlines()


def check_upstream(old, new, previous, current):
    """Check all C symbols and the C++ MiniExp interface of an upstream ELF build."""
    soname(old / "lib/libdjvulibre.so")
    soname(new / "lib/libdjvulibre.so")
    before, after = api_layout(old), api_layout(new)
    require(before == after, f"Public layouts changed: {set(before) ^ set(after)}")
    print(f"PASS {len(before)} C sizes, alignments and sets of field offsets")
    names = sorted(previous)
    # The installed C++ MiniExp classes have global names. Other DJVU::
    # implementation types are outside the installed-header contract.
    decoded = subprocess.check_output(
        ["c++filt"], input="".join(name + "\n" for name, _ in names), text=True).splitlines()
    require(len(names) == len(decoded), "Incomplete symbol demangling")
    native = {s for s in names if not s[0].startswith("_Z")}
    mini = {s for s, label in zip(names, decoded) if s[0].startswith("_Z")
            and "DJVU::" not in label and re.search(r"\b(?:minivar_t|miniobj_t|miniexp_\w+)", label)}
    require(mini, "Missing C++ MiniExp symbols in baseline")
    required = native | mini
    require(required <= current, f"Missing installed interface: {sorted(required - current)}")
    print(f"PASS {len(native)} C and {len(mini)} C++ MiniExp definitions")
    print(f"Other upstream definitions absent or changed: {len(previous - current)}")
    pixels = check_clients(old, new, upstream=True)
    # Exercise the original job and callback types against the new implementation.
    with tempfile.TemporaryDirectory() as work:
        client = Path(work) / "print-options"
        subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=c11",
                        f"-I{old / 'include'}", ROOT / "tests/master2/print-options.c",
                        f"-L{old / 'lib'}", "-ldjvulibre", "-o", client], check=True)
        env = dict(os.environ, LD_LIBRARY_PATH=os.pathsep.join(filter(None, (
            str(new / "lib"), os.environ.get("LD_LIBRARY_PATH")))))
        subprocess.run([client, ROOT / "doc/lizard2002.djvu"], env=env, check=True, timeout=90)
    # Recompile exactly the same application sources with the new headers.
    check_clients(new, new, reference=pixels)


def check_old_binary(client, old, new, methods):
    imports = subprocess.check_output(["nm", "-DCu", client], text=True)
    for name in methods:
        require(name in imports, f"Missing legacy call to {name}")
    outputs = []
    for prefix in (old, new):
        dirs = (str(prefix / "lib"), os.environ.get("LD_LIBRARY_PATH", ""))
        env = dict(os.environ, LD_LIBRARY_PATH=os.pathsep.join(filter(None, dirs)))
        links = subprocess.check_output(["ldd", client], env=env, text=True)
        require(f"libdjvulibre.so.21 => {prefix / 'lib/libdjvulibre.so.21'} " in links, links)
        outputs.append(subprocess.check_output([client], env=env, timeout=30))
    require(outputs[0] and outputs[0] == outputs[1], f"Different results for {methods}")


def check_zone_calls(tree, build, old, new):
    # Compile the actual declarations with their implicit this pointer.
    with tempfile.TemporaryDirectory() as work:
        client = Path(work) / "old-zone-io"
        subprocess.run([*shlex.split(os.environ.get("CXX", "g++")), "-std=c++98",
                        "-DHAVE_CONFIG_H", "-DDJVU_TEST_LEGACY_ZONE_IO",
                        "-fno-access-control", "-I", build, "-I", tree / "libdjvu",
                        *shlex.split(os.environ.get("CPPFLAGS", "")),
                        ROOT / "tests/master2/zone-io.cpp", f"-L{old / 'lib'}",
                        "-ldjvulibre", "-o", client], check=True)
        check_old_binary(client, old, new, ("DjVuTXT::Zone::encode(", "DjVuTXT::Zone::decode("))
        print("PASS old Zone::encode and Zone::decode calls with both libraries")


def check_annotation_calls(tree, build, old, new):
    # GLParser was defined in DjVuAnno.cpp. Only borrow its class declaration.
    source = (tree / "libdjvu/DjVuAnno.cpp").read_text()
    parser = re.search(r"class GLParser\s*\{.*?\n\};", source, re.S)
    require(parser and "get_object(" in parser[0], "Expected the original GLParser declaration")
    caller = r'''
#include "config.h"
#include "DjVuAnno.h"
#include <cstdio>
#ifdef HAVE_NAMESPACES
namespace DJVU {
#endif
class GLObject;
class GLToken;
''' + parser[0] + r'''
#ifdef HAVE_NAMESPACES
}
using namespace DJVU;
#endif
int main()
{
  GLParser p("(zoom d125)(align right bottom)(mode bw)(background #123ABC)"
             "(metadata (Title \"Old\"))(xmp \"first\")"
             "(maparea \"#1\" \"go\" (rect 1 2 3 4))");
  GP<DjVuANT> a = DjVuANT::create();
  a->decode(p);
  if (a->zoom != 125 || a->bg_color != 0x123abc || a->mode != DjVuANT::MODE_BW ||
      a->hor_align != DjVuANT::ALIGN_RIGHT || a->ver_align != DjVuANT::ALIGN_BOTTOM ||
      a->map_areas.size() != 1 || a->metadata["Title"] != "Old" || a->xmpmetadata != "first")
    return 1;
  if (a->get_zoom(p) != a->zoom || a->get_mode(p) != a->mode ||
      a->get_bg_color(p) != a->bg_color || a->get_hor_align(p) != a->hor_align ||
      a->get_ver_align(p) != a->ver_align || a->get_xmpmetadata(p) != a->xmpmetadata ||
      a->get_metadata(p)["Title"] != "Old" || a->get_map_areas(p).size() != 1)
    return 2;
  std::puts(a->encode_raw());
  p.parse("(zoom width)");
  a->del_all_items("zoom", p);
  return a->get_zoom(p) == DjVuANT::ZOOM_UNSPEC ? 0 : 3;
}
'''
    names = ("decode", "get_zoom", "get_mode", "get_bg_color", "get_hor_align",
             "get_ver_align", "get_xmpmetadata", "get_metadata", "get_map_areas", "del_all_items")
    with tempfile.TemporaryDirectory() as work:
        client = Path(work) / "old-annotation"
        subprocess.run([*shlex.split(os.environ.get("CXX", "g++")), "-std=c++98",
                        "-DHAVE_CONFIG_H", "-fno-access-control", "-I", build, "-I", tree / "libdjvu",
                        *shlex.split(os.environ.get("CPPFLAGS", "")), "-x", "c++", "-",
                        f"-L{old / 'lib'}", "-ldjvulibre", "-o", client],
                       input=caller, text=True, check=True)
        check_old_binary(client, old, new, tuple(f"DjVuANT::{name}(" for name in names))
        print("PASS ten legacy DjVuANT parser calls with both libraries")


def check_pixmap_calls(tree, build, old, new):
    # The protected nested class had no definition in an installed header.
    # Compile only the original declaration, never an old implementation.
    codec = (tree / "libdjvu/IW44EncodeCodec.cpp").read_text()
    match = re.search(r"class IWPixmap::Encode : public IWPixmap\s*\{.*?\n\};", codec, re.S)
    require(match and "void init(" in match[0], "Expected the original pixmap encoder declaration")
    declaration = match[0]
    caller = r'''
#include "config.h"
#define IW44IMAGE_IMPLIMENTATION
#include "IW44Image.h"
#include "GBitmap.h"
#include "GPixmap.h"
#include "IFFByteStream.h"
#include <cstdio>
#ifdef HAVE_NAMESPACES
namespace DJVU {
#endif
''' + declaration + r'''

struct LegacyPixmap : IWPixmap { using Encoder = Encode; };
#ifdef HAVE_NAMESPACES
}
using namespace DJVU;
#endif

int main()
{
    using Encoder = LegacyPixmap::Encoder;
    GP<Encoder> image = new Encoder;
    auto pixels = GPixmap::create(7, 9);
    auto mask = GBitmap::create(7, 9, 3);
    for (int y=0; y<7; ++y)
      for (int x=0; x<9; ++x) {
        GPixel &p = (*pixels)[y][x];
        p.r = 25*x;
        p.g = 33*y;
        p.b = 8*(x+y);
        (*mask)[y][x] = (x+y)%5 == 3;
      }
    const Encoder::CRCBMode modes[] = {
        Encoder::CRCBhalf, Encoder::CRCBnone, Encoder::CRCBnormal, Encoder::CRCBfull
    };
    for (int masked=0; masked<=1; ++masked)
      for (auto mode : modes) {
        // Leave the previous session open so that init must reset all planes.
        image->init(*pixels, masked ? mask : GP<GBitmap>(), mode);
        if (image->get_serial() || image->get_width()!=9 || image->get_height()!=7)
          return 1;
        IWEncoderParms params;
        params.slices=90;
        auto stream = ByteStream::create();
        image->encode_chunk(stream, params);
        if (image->get_serial()!=1 || stream->size()<=9)
          return 2;
        auto rendered = image->get_pixmap();
        if (!rendered || rendered->columns()!=9 || rendered->rows()!=7)
          return 3;
        std::printf("%ld\n", (long)stream->size());
        stream->seek(0);
        for (long i=0, end=stream->size(); i<end; ++i)
          std::putchar(stream->read8());
        for (int y=0; y<7; ++y)
          std::fwrite((*rendered)[y], sizeof(GPixel), 9, stdout);
      }
    image->close_codec();
    return image->get_serial()!=0;
}
'''
    with tempfile.TemporaryDirectory() as work:
        client = Path(work) / "old-pixmap"
        subprocess.run([*shlex.split(os.environ.get("CXX", "g++")), "-std=c++11",
                        "-DHAVE_CONFIG_H", "-I", build, "-I", tree / "libdjvu",
                        *shlex.split(os.environ.get("CPPFLAGS", "")),
                        f"-L{old / 'lib'}", "-x", "c++", "-", "-ldjvulibre", "-o", client],
                       input=caller, text=True, check=True)
        check_old_binary(client, old, new, ("IWPixmap::Encode::init(",))
        print("PASS eight old IW44 initializer calls with matching streams and rendered pixels")


def check_layout(baseline, build):
    """Use one GCC, one generated config and both sides of the language change."""
    names = [h.name for h in sorted((ROOT / "libdjvu").glob("*.h"))
             if re.search(rb"\boverride\s*[;={]", h.read_bytes())]
    require(names, "No virtual declarations to compare")
    # Include inherited virtuals on both sides, independent of which
    # headers include the bitmap dictionary and navigation types.
    for header in ("JB2Image.h", "DjVmNav.h"):
        if header not in names:
            names.append(header)
    code = "#define IW44IMAGE_IMPLIMENTATION\n" + "".join(
        f'#include "{name}"\n' for name in names)

    def compiler(tree, standard):
        return [*shlex.split(os.environ.get("CXX", "g++")), f"-std={standard}",
                "-DHAVE_CONFIG_H", "-I", build, "-I", tree / "libdjvu",
                *shlex.split(os.environ.get("CPPFLAGS", "")),
                "-x", "c++", "-fsyntax-only"]

    def layout(tree, standard):
        with tempfile.TemporaryDirectory() as work:
            dump = Path(work) / "classes"
            cmd = [*compiler(tree, standard), f"-fdump-lang-class={dump}", "-"]
            subprocess.run(cmd, text=True, input=code, check=True)
            entries = dump.read_text().split("\n\n")
        tables = sorted(s for s in entries if s.startswith("Vtable for DJVU::"))
        classes = sorted(s.splitlines()[:3] for s in entries if s.startswith("Class DJVU::"))
        require(tables and classes, "Expected GCC class dump with DJVU namespace")
        return tables, classes

    # Adding a private storage type produces a new GCC dump entry. Check
    # every old entry, including repeated class names, then compare the
    # complete new layouts across standards. field-layout.py also checks
    # the offsets and sizes of all members moved into these records.
    storage = {"Class DJVU::" + name for name in (
        "DjVmDir0::FileIndex", "DjVmDir0::FileIndex::Records",
        "DjVuNavDir::PageTable", "DjVuNavDir::PageLookup",
        "MMRDecoder::RunBuffers", "MMRDecoder::CodeInput",
        "DataPool::ReaderQueue", "DataPool::TriggerQueue", "DjVmDir::Indexes",
        "DjVmNav::BookmarkStore",
        "DjVuMemoryPort::Bindings", "DjVuPortcaster::Registry", "DjVuPalette::ColorMap",
        "GMapPoly::Axis", "JB2Dict::LocalShapes", "JB2Image::BlitList",
    )}
    # Palette ownership now instantiates the map traits from a header.
    # Factory only dispatches constructors and has no instances in an image.
    # ChildIndex is a temporary view. Check its layout separately below.
    helpers = {"Class DJVU::IW44Image::Factory",
               "Class DJVU::xml_tags_detail::ChildIndex",
               "Class DJVU::GCont::NormTraits<DJVU::GCont::MapNode<int, int> >"}
    tables, classes = layout(baseline, "c++98")
    added = (storage | helpers) - {entry[0] for entry in classes}
    reference = None
    for standard in ("c++11", "c++17"):
        # Test the current header alone. Assigning a raw stream to GP needs
        # the ByteStream -> GPEnabled conversion, masked by the full dump.
        subprocess.run([*compiler(ROOT, standard), "-"], text=True, check=True, input="""
#include "JB2Image.h"
#ifdef HAVE_NAMESPACES
using namespace DJVU;
#endif
void encode_to_stream(const JB2Dict &dict, ByteStream *stream)
{
  GP<ByteStream> out;
  out = stream;
  dict.encode(out);
}
""")
        # A client of the page API may use all four returned layers without
        # guessing which declarations from other headers must precede it.
        subprocess.run([*compiler(ROOT, standard), "-"], text=True, check=True, input="""
#include "DjVuImage.h"
#ifdef HAVE_NAMESPACES
using namespace DJVU;
#endif
int page_info(const DjVuImage &page)
{
  GP<ByteStream> text = page.get_text();
  GP<GBitmap> bitmap = page.get_bitmap(GRect(0,0,1,1),1);
  GP<IW44Image> bg = page.get_bg44();
  GP<JB2Image> fg = page.get_fgjb();
  return (text ? text->tell() : 0) + (bitmap ? bitmap->rows() : 0) +
         (bg ? bg->get_width() : 0) + (fg ? fg->get_width() : 0);
}
""")
        # Both entry headers must support assignment of exposed smart
        # pointers without relying on another caller's include order.
        subprocess.run([*compiler(ROOT, standard), "-"], text=True, check=True, input="""
#include "DjVuDocument.h"
#ifdef HAVE_NAMESPACES
using namespace DJVU;
#endif
void attach(DjVuDocument::UnnamedFile &pending, DataPool *pool, DjVuFile *file)
{
  pending.file = file;
  pending.data_pool = pool;
}
""")
        subprocess.run([*compiler(ROOT, standard), "-"], text=True, check=True, input="""
#include "DjVuFile.h"
#ifdef HAVE_NAMESPACES
using namespace DJVU;
#endif
void attach(DjVuFile &f, IW44Image *bg, GPixmap *pm, JB2Image *jb, JB2Dict *jd,
            ByteStream *stream, DjVuNavDir *dir)
{
  f.bg44 = bg;
  f.fgpm = pm;
  f.bgpm = pm;
  f.fgjb = jb;
  f.fgjd = jd;
  f.anno = stream;
  f.meta = stream;
  f.text = stream;
  f.dir = dir;
}
""")
        # Use the layer interfaces from their own headers. An umbrella
        # translation unit can conceal a missing GPEnabled conversion.
        for header, client in (
            ("JB2Image", """
void set_bits(JB2Shape &shape, GBitmap *bits) { shape.bits = bits; }
"""),
            ("IW44Image", """
GP<IW44Image> encode(const GBitmap &pixels, GBitmap *mask)
{
  GP<GBitmap> layer;
  layer = mask;
  return IW44Image::create_encode(pixels, layer);
}
"""),
            ("DataPool", """
long stream_size(DataPool &pool) { return pool.get_stream()->size(); }
"""),
            ("DjVmDoc", """
void bind(DjVmDoc &doc, DataPool *data, DjVmNav *nav, ByteStream *stream)
{
  GP<DataPool> pool;
  GP<DjVmNav> bookmarks;
  GP<ByteStream> output;
  pool = data;
  bookmarks = nav;
  output = stream;
  doc.read(pool);
  doc.set_djvm_nav(bookmarks);
  doc.write(output);
}
"""),
            ("DjVuDocument", """
int count(DjVuDocument &doc)
{
  GP<DjVmDir> dir = doc.get_djvm_dir();
  GP<DjVmDir0> old = doc.get_djvm_dir0();
  GP<DjVmNav> nav = doc.get_djvm_nav();
  GP<DjVuImage> page = doc.get_page(0);
  return (dir ? dir->get_files_num() : 0) + (old ? old->get_files_num() : 0)
    + (nav ? nav->getBookMarkCount() : 0) + (page ? page->get_width() : 0);
}
"""),
            ("DjVuAnno", """
void append(DjVuANT &annotation, GMapArea *area)
{
  GP<GMapArea> entry;
  entry = area;
  annotation.map_areas.append(entry);
}
"""),
            ("XMLTags", """
using Index = xml_tags_detail::ChildIndex;
static_assert(sizeof(Index) == sizeof(void *), "Child index owns extra storage");
static_assert(alignof(Index) == alignof(void *), "Child index alignment");
const GPList<lt_XMLTags> &by_name(const lt_XMLTags &tags, const GUTF8String &key)
{
  return tags[tags.contains(key)];
}
"""),
            ("DjVuMessageLite", """
void load_messages(ByteStream *stream)
{
  GP<ByteStream> source;
  source = stream;
  DjVuMessageLite::AddByteStreamLater(source);
}
"""),
        ):
            subprocess.run([*compiler(ROOT, standard), "-"], text=True, check=True, input=f"""
#include "{header}.h"
#ifdef HAVE_NAMESPACES
using namespace DJVU;
#endif
{client}
""")
        current, sizes = layout(ROOT, standard)
        require(current == tables, f"Virtual tables changed in {standard}")
        original = [row for row in sizes if row[0] not in added]
        require(original == classes, f"Class size or alignment changed in {standard}")
        require(storage <= {row[0] for row in sizes}, f"Missing storage layouts in {standard}")
        if reference is None:
            reference = sizes
        require(reference == sizes, f"Storage layout changed in {standard}")
        print(f"PASS {standard}: {len(tables)} vtables and {len(classes)} original class layouts"
              f" and {len(added & storage)} new storage layouts")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--static", action="store_true", help="compare two .a installations")
    parser.add_argument("--layout", type=Path, nargs=2, metavar=("OLD_SOURCE", "BUILD"),
                        help="also compare internal C++ class dumps using GCC")
    parser.add_argument("--from-api-23", action="store_true",
                        help="compare an upstream API 23 shared build with master2")
    args = parser.parse_args()
    if args.from_api_23 and (args.static or args.layout):
        parser.error("--from-api-23 needs two installed shared libraries")
    old, new = args.baseline.resolve(), args.candidate.resolve()
    os.environ["LC_ALL"] = "C"
    if args.from_api_23:
        before, after = (p / "lib/libdjvulibre.so" for p in (old, new))
        require(not before.samefile(after), "Expected two separate installations")
        check_upstream(old, new, symbols(before, False), symbols(after, False))
        return
    check_headers(old, new)
    library = "lib/libdjvulibre." + ("a" if args.static else "so")
    before, after = old / library, new / library
    require(not before.samefile(after), "Expected two separate installations")
    previous, current = symbols(before, args.static), symbols(after, args.static)
    missing = previous - current
    require(not missing, f"Missing or changed symbol names/types: {sorted(missing)}")
    print(f"PASS {len(previous)} previous definitions, {len(current - previous)} additions")
    if args.layout:
        check_layout(*args.layout)
        if not args.static:
            check_zone_calls(*args.layout, old, new)
            check_annotation_calls(*args.layout, old, new)
            check_pixmap_calls(*args.layout, old, new)
    if not args.static:
        soname(before)
        soname(after)
        check_clients(old, new)


if __name__ == "__main__":
    try:
        main()
    except (OSError, subprocess.SubprocessError) as error:
        raise SystemExit(str(error)) from error

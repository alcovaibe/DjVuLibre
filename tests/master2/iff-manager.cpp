// SPDX-License-Identifier: GPL-2.0-or-later
// GIFF paths count matching siblings. Positions count all siblings.
#include "config.h"
#include "GIFFManager.h"
#include "DjVmDoc.h"
#include "DataPool.h"
#include "GURL.h"
#include "IFFByteStream.h"
#include <cstdlib>
#include "DjVuInfo.h"
#include "DjVuDumpHelper.h"
#include "GException.h"
#include <cstdio>
#include <cstring>
#include <type_traits>

namespace {
void check(bool ok, const char *why)
{
  if (!ok)
    G_THROW(why);
}

template<class Action>
void expect_error(Action action, const char *cause)
{
  G_TRY {
    action();
  } G_CATCH(ex) {
    if (std::strstr(ex.get_cause(), cause))
      return;
    G_RETHROW;
  } G_ENDCATCH;
  G_THROW(cause);
}

GP<GIFFChunk> leaf(const char *id, char marker)
{
  TArray<char> data(2);
  data[0] = marker;
  data[1] = 0;
  data[2] = '!';
  return GIFFChunk::create(id, data);
}

void check_tree(const GP<GIFFManager> &tree)
{
  check(tree->get_chunks_number() == 2 &&
        tree->get_chunks_number(".DJVM.DJVU") == 2, "root and child counts");
  check(tree->get_chunks_number("DJVU[1].BG44") == 2, "repeated chunks");
  int position = -1;
  GP<GIFFChunk> second = tree->get_chunk(".FORM:DJVM.DJVU[1].BG44[1]", &position);
  check(second && position == 2, "sibling index versus position");
  TArray<char> data = second->get_data();
  check(data.size() == 3 && data[0] == 'b' && data[1] == 0 && data[2] == '!',
        "binary payload");
  check(!tree->get_chunk("DJVU[1].BG44[2]"), "missing occurrence");
  check(tree->get_chunk("DJVU[1]")->get_chunks_number("X   ") == 1, "short name");
}

void paths_and_io()
{
  GP<GIFFManager> tree = GIFFManager::create("FORM:DJVM");
  tree->add_chunk(".DJVM.FORM:DJVU[1]", leaf("BG44", 'a'));
  tree->add_chunk("DJVU[1]", leaf("BG44", 'b'));
  tree->add_chunk("DJVU[1]", leaf("X", 'x'), 1);
  check_tree(tree);

  TArray<char> bytes;
  tree->save_file(bytes);
  check(bytes.size() >= 16 && !std::memcmp((const char *)bytes, "AT&TFORM", 8),
        "file signature");
  GP<GIFFManager> loaded = GIFFManager::create();
  loaded->load_file(bytes);
  check_tree(loaded);
  GP<ByteStream> stream = ByteStream::create();
  loaded->save_file(stream);
  const TArray<char> saved = stream->get_data();
  check(bytes.size() == saved.size() &&
        !std::memcmp((const char *)bytes, (const char *)saved, bytes.size()),
        "array and stream encodings differ");

  check(tree->get_chunk(".DJVM")->get_type() == "FORM", "absolute root");
  check(tree->get_chunk(".DJVM..DJVU[1].BG44")->get_data()[0] == 'a',
        "empty intermediate component");
  expect_error([&] { tree->get_chunk(".WRNG"); }, "GIFFManager.wrong_name2");
  expect_error([&] { tree->del_chunk(".WRNG.DATA"); }, "GIFFManager.wrong_name2");
  expect_error([&] { tree->del_chunk(".DJVM.NONE.DATA"); }, "GIFFManager.cant_find");
  expect_error([&] { tree->del_chunk("DJVU[1]."); }, "GIFFManager.malformed");
  expect_error([&] { tree->get_chunk("DJVU["); }, "GIFFManager.unmatched");
  expect_error([&] { tree->get_chunk("DJVU[1]x"); }, "GIFFManager.garbage");
  expect_error([&] { tree->get_chunks_number("DJVU[0]"); }, "GIFFManager.no_brackets");
  expect_error([&] { tree->del_chunk("DJVU[1].NONE"); }, "GIFFManager.no_chunk");
  expect_error([] { GIFFChunk::create("a.b"); }, "GIFFManager.bad_char");
  expect_error([] { GIFFChunk::create("X:Y:Z"); }, "GIFFManager.one_colon");
  tree->del_chunk(".DJVM");
  check(tree->get_chunks_number() == 0, "root deletion");
}

void load_open_form()
{
  GP<GIFFManager> tree = GIFFManager::create("FORM:TEST");
  tree->add_chunk("FORM:PAGE", leaf("DATA", 'a'));
  tree->add_chunk("", leaf("TAIL", 'b'));
  GP<ByteStream> bytes = ByteStream::create();
  tree->save_file(bytes);
  bytes->seek(0);
  GP<IFFByteStream> input = IFFByteStream::create(bytes);
  GUTF8String id;
  check(input->get_chunk(id) && id == "FORM:TEST" &&
        input->get_chunk(id) && id == "FORM:PAGE", "open nested FORM");

  GP<GIFFManager> reader = GIFFManager::create("FORM:KEEP");
  GP<GIFFChunk> page = GIFFChunk::create(id);
  using LoadChunk = void (GIFFManager::*)(IFFByteStream &, GP<GIFFChunk>);
  static_assert(std::is_same<decltype(&GIFFManager::load_chunk), LoadChunk>::value,
                "preserve public load_chunk member type");
  reader->load_chunk(*input, page);
  GP<GIFFChunk> child = page->get_chunk("DATA");
  check(child && child->get_data().size() == 3 && child->get_data()[0] == 'a' &&
        reader->get_chunk(".KEEP") && !reader->get_chunks_number(),
        "load_chunk fills only the caller's destination");
  input->close_chunk();
  check(input->get_chunk(id) == 3 && id == "TAIL" &&
        input->get_bytestream()->read8() == 'b', "caller can read the next sibling");
  input->close_chunk();
  input->close_chunk();
}

void array_bounds()
{
  TArray<char> data(4);
  data[0] = data[1] = 'x';
  data[2] = 'a';
  data[3] = 0;
  data[4] = '!';
  data.resize(2, 4);
  GP<GIFFManager> tree = GIFFManager::create("FORM:TEST");
  tree->add_chunk("", GIFFChunk::create("DATA", data));
  TArray<char> bytes;
  tree->save_file(bytes);
  GP<GIFFManager> reference = GIFFManager::create("FORM:TEST");
  reference->add_chunk("", leaf("DATA", 'a'));
  TArray<char> expected;
  reference->save_file(expected);
  check(bytes.size() == expected.size() && !std::memcmp(&bytes[0], &expected[0], bytes.size()),
        "save payload starting at the array lower bound");

  TArray<char> shifted(-2, expected.hbound());
  for (int i = 0; i < expected.size(); ++i)
    shifted[i - 2] = expected[i];
  shifted.resize(-2, expected.hbound() - 2);
  GP<GIFFManager> loaded = GIFFManager::create();
  void (GIFFManager::*load)(const TArray<char> &) = &GIFFManager::load_file;
  ((*loaded).*load)(shifted);
  GP<GIFFChunk> child = loaded->get_chunk(".TEST.DATA");
  check(child && child->get_data().size() == 3 &&
        !std::memcmp(&child->get_data()[0], "a\0!", 3),
        "read file starting at the array lower bound");

  TArray<char> empty(2, 1);
  tree->load_file(empty);
  check(tree->get_chunks_number() == 1, "empty input leaves the tree intact");
  tree->add_chunk("", GIFFChunk::create("ZERO", empty));
  tree->save_file(bytes);
  check(bytes.size() > expected.size() && !std::memcmp(&bytes[bytes.size() - 8], "ZERO\0\0\0\0", 8),
        "empty payload has a zero length");
}

void child_deletion()
{
  GP<GIFFChunk> root = GIFFChunk::create("FORM:TEST");
  root->add_chunk(leaf("DATA", 'a'));
  root->del_chunk("DATA");
  check(root->get_chunks_number() == 0, "only child removed");
  expect_error([&] { root->del_chunk("DATA"); }, "GIFFManager.no_chunk");

  GP<GIFFManager> tree = GIFFManager::create("FORM:TEST");
  tree->add_chunk("FORM:PAGE", leaf("DATA", 'a'));
  tree->add_chunk("PAGE", leaf("INFO", 'i'));
  tree->add_chunk("PAGE", leaf("DATA", 'b'));
  tree->add_chunk("PAGE", leaf("DATA", 'c'));
  tree->del_chunk(".TEST.PAGE.DATA[1]");
  expect_error([&] { tree->del_chunk("PAGE.DATA[2]"); }, "GIFFManager.no_chunk");
  int position = -1;
  GP<GIFFChunk> next = tree->get_chunk("PAGE.DATA[1]", &position);
  check(next && position == 2 && next->get_data()[0] == 'c' &&
        tree->get_chunks_number("PAGE.DATA") == 2, "delete by occurrence");
  tree->del_chunk("PAGE.DATA");
  tree->del_chunk("PAGE.DATA");
  check(tree->get_chunk("PAGE")->get_chunks_number() == 1 &&
        tree->get_chunk("PAGE.INFO", &position) && position == 0,
        "unrelated sibling survives first and last deletion");
}

void short_ids()
{
  GP<GIFFManager> tree = GIFFManager::create("FORM:TEST");
  tree->add_chunk("", leaf("X", 'a'));
  GP<GIFFChunk> root = tree->get_chunk(".TEST");
  check(root->get_chunk("X") && root->get_chunk("X")->get_name() == "X   " &&
        root->get_chunks_number("X") == 1, "one-byte child ID");
  tree->add_chunk("FORM:AB", leaf("XYZ", 'b'));
  tree->add_chunk("AB  ", leaf("X", 'c'));
  tree->add_chunk("AB", leaf("X   ", 'd'));
  check(tree->get_chunks_number(".TEST.AB") == 1 &&
        tree->get_chunks_number("AB.X") == 2 &&
        tree->get_chunks_number("AB  .X   ") == 2, "padded and unpadded paths");

  TArray<char> bytes;
  tree->save_file(bytes);
  GP<GIFFManager> loaded = GIFFManager::create();
  loaded->load_file(bytes);
  int position = -1;
  GP<GIFFChunk> second = loaded->get_chunk(".TEST.FORM:AB.X[1]", &position);
  check(second && position == 2 && second->get_data()[0] == 'd',
        "short indexed ID after reload");
  loaded->del_chunk("AB.X[1]");
  check(loaded->get_chunks_number("AB.X   ") == 1 &&
        !loaded->get_chunk("AB.X[1]") && !loaded->get_chunk("AB.Y"),
        "missing short IDs");
  expect_error([&] { loaded->del_chunk("AB.X[1]"); }, "GIFFManager.no_chunk");
  GP<GIFFChunk> other = loaded->get_chunk("AB.XYZ");
  check(other && other->get_name() == "XYZ " && !loaded->get_chunk("AB.XYZ Z"),
        "pad short IDs without truncating longer selectors");
}

void container_types()
{
  GP<GIFFChunk> chunk = GIFFChunk::create("AB");
  check(!chunk->is_container() && chunk->check_name("AB") && !chunk->check_name("FORM:AB"),
        "Plain IDs do not imply a form");
  chunk->add_chunk(leaf("DATA", 'a'));
  check(chunk->is_container() && chunk->check_name("AB") && chunk->check_name("FORM:AB"),
        "An implicit form accepts either spelling");
  chunk->set_name("CAT:ROOT");
  chunk->set_name("TOP");
  check(chunk->check_name("CAT:TOP") && !chunk->check_name("TOP") &&
        chunk->get_full_name() == "CAT:TOP ", "Renaming retains an explicit container type");
  chunk->add_chunk(GIFFChunk::create("PROP:TEST"));
  check(chunk->check_name("LIST:TOP") && !chunk->check_name("CAT:TOP"),
        "Properties promote explicit containers to lists");
}

void root_paths()
{
  GP<GIFFManager> tree = GIFFManager::create();
  expect_error([&] { tree->get_chunk(""); }, "GIFFManager.get_empty");
  expect_error([&] { tree->del_chunk(); }, "GIFFManager.del_empty");
  expect_error([&] { tree->del_chunk(""); }, "GIFFManager.del_empty");
  expect_error([&] { tree->add_chunk("", leaf("DATA", 'a')); }, "GIFFManager.no_top_name");
  expect_error([&] { tree->add_chunk(".", leaf("DATA", 'a')); }, "GIFFManager.no_top_cont");
  GP<GIFFChunk> root = GIFFChunk::create("FORM:TEST");
  tree->add_chunk(".", root);
  check(tree->get_chunk(".TEST") == root && tree->get_chunks_number(".TEST") == 1,
        "Install an existing root");
  expect_error([&] { tree->add_chunk(".NONE", leaf("DATA", 'a')); }, "GIFFManager.wrong_name");
  tree->del_chunk(".TEST");
  tree->add_chunk(".FORM:TEST..FORM:PAGE", leaf("DATA", 'x'));
  check(tree->get_chunk(".TEST.PAGE.DATA")->get_data()[0] == 'x',
        "Create root and skip empty intermediate path components");
  const TArray<char> data = leaf("DATA", 'i')->get_data();
  tree->add_chunk("INFO[1]", data);
  check(tree->get_chunk("INFO[1].INFO")->get_data()[0] == 'i',
        "Preserve the indexed parent in the legacy array overload");
  expect_error([&] { tree->add_chunk("INFO[", data); }, "GIFFManager.unmatched");
  expect_error([&] { tree->add_chunk("INFO[0]x", data); }, "GIFFManager.garbage");
}

void info_and_dump()
{
  unsigned char data[] = {0, 64, 0, 48, 24, 0xff, 0x90, 1, 22, 0};
  GP<DjVuInfo> info = DjVuInfo::create();
  const int orientations[] = {0, 0, 2, 0, 0, 3, 1, 0};
  for (int i=0; i<8; ++i)
    {
      data[9] = 0xa0 | i;
      info->decode(*ByteStream::create(data, sizeof(data)));
      check(info->orientation == orientations[i] && info->version == 24 && info->dpi == 400,
            "INFO orientation bits, version and dpi");
    }
  info->decode(*ByteStream::create(data, 5));
  check(info->width == 64 && info->height == 48 && info->dpi == 300 &&
        info->orientation == 0, "legacy INFO defaults");
  expect_error([&] { info->decode(*ByteStream::create(data, 4)); }, "DjVuInfo.corrupt_file");

  GP<GIFFManager> doc = GIFFManager::create("FORM:DJVM");
  TArray<char> payload(4);
  std::memcpy((char *)payload, data, 5);
  doc->add_chunk(".DJVM.FORM:DJVU[2]", GIFFChunk::create("INFO", payload));
  check(doc->get_chunks_number("DJVU") == 3 && !doc->get_chunk("DJVU[1].INFO") &&
        doc->get_chunk("DJVU[2].INFO"), "automatic creation of missing parent forms");
  expect_error([&] { doc->add_chunk("DJVU[", leaf("DATA", 'a')); }, "GIFFManager.unmatched");
  GP<ByteStream> stream = ByteStream::create();
  doc->save_file(stream);
  stream->seek(0);
  GP<ByteStream> dump = DjVuDumpHelper().dump(stream);
  dump->seek(0);
  check(dump->getAsUTF8().search("DjVu 64x48, v24") >= 0, "nested INFO dump");
}

void stdio_modes()
{
  FILE *file = std::tmpfile();
  check(file != nullptr, "stdio mode fixture");
  expect_error([&] { ByteStream::create(file, "b?", false); }, "ByteStream.bad_mode");
  GP<ByteStream> stream = ByteStream::create(file, "w+b", true);
  stream->write8('x');
  stream->seek(0);
  check(stream->read8() == 'x', "update mode after rejecting invalid borrowed mode");
}

GP<ByteStream> component(const char *form, const char *include)
{
  GP<ByteStream> bytes = ByteStream::create();
  GP<IFFByteStream> iff = IFFByteStream::create(bytes);
  iff->put_chunk(form, true);
  iff->put_chunk("INCL");
  iff->get_bytestream()->writall(include, std::strlen(include));
  iff->close_chunk();
  iff->close_chunk();
  bytes->seek(0);
  return bytes;
}

void rejected_component()
{
  typedef DjVmDir::File File;
  GP<DjVmDoc> doc = DjVmDoc::create();
  doc->insert_file(*component("FORM:DJVU", "b"), File::PAGE, "a", "same", "");
  expect_error([&] {
    doc->insert_file(*component("FORM:DJVI", "a"), File::INCLUDE, "b", "same", "");
  }, "DjVmDir.dupl_name2");
  expect_error([&] { doc->get_data("b"); }, "DjVmDoc.cant_find");
  doc->insert_file(*component("FORM:DJVI", "a"), File::INCLUDE, "b", "second", "");
  GP<ByteStream> bundle = ByteStream::create();
  doc->write(bundle);
  bundle->seek(0);
  GP<DjVmDoc> copy = DjVmDoc::create();
  copy->read(*bundle);
  check(copy->get_djvm_dir()->get_files_num() == 2 && copy->get_data("b"),
        "reuse a rejected component ID and read the complete bundle");
}

#ifdef UNIX
GUTF8String saved_include(const GURL &base, const char *name)
{
  const GP<ByteStream> stream = ByteStream::create(GURL::UTF8(name, base), "rb");
  const GP<IFFByteStream> iff = IFFByteStream::create(stream);
  GUTF8String id;
  check(iff->get_chunk(id) && iff->get_chunk(id) && id == "INCL", "saved INCL chunk");
  return iff->get_bytestream()->getAsUTF8();
}
#endif

void included_components()
{
#ifdef UNIX
  typedef DjVmDir::File File;
  GP<DjVmDoc> doc = DjVmDoc::create();
  doc->insert_file(*component("FORM:DJVU", "b"), File::PAGE, "a", "page", "");
  doc->insert_file(*component("FORM:DJVI", "c"), File::INCLUDE, "b", "shared", "");
  doc->insert_file(*component("FORM:DJVI", "b"), File::INCLUDE, "c", "leaf", "");
  char pattern[] = "iff-test-XXXXXX";
  check(mkdtemp(pattern), "create component fixture");
  const GURL::Filename::UTF8 root(pattern);
  GP<DjVmDir> dir = doc->get_djvm_dir();
  dir->set_file_name("b", "sub/shared");
  GP<File> page = dir->page_to_file(0);
  doc->save_file(root, *page);
  const bool single = root.listdir().size() == 1;
  GMap<GUTF8String, GUTF8String> saved;
  doc->save_page(root, *page, saved);
  const bool complete = saved.size() == 3 && saved["a"] == "page" &&
    saved["b"] == "shared" && saved["c"] == "leaf" && root.listdir().size() == 3 &&
    saved_include(root, "page") == "shared" && saved_include(root, "shared") == "leaf" &&
    saved_include(root, "leaf") == "shared";
  saved.empty();
  saved["b"] = "previous";
  doc->save_page(root, *page, saved);
  const bool reused = saved.size() == 2 && saved_include(root, "page") == "previous";
  dir->set_file_name("b", "sub/page");
  expect_error([&] { doc->save_page(root, *page); }, "DjVmDir.name_in_use");
  const bool intact = saved_include(root, "page") == "page";
  check(!root.cleardir() && !root.deletefile(), "remove component fixture");
  check(single && complete && reused && intact, "save_page follows each included component once");
#endif
}

void property_order()
{
  GP<GIFFManager> tree = GIFFManager::create("FORM:TEST");
  GP<GIFFChunk> list = GIFFChunk::create("DATA");
  list->add_chunk(leaf("BODY", 'b'));
  check(list->get_type() == "FORM", "automatic FORM");
  GP<GIFFChunk> props = GIFFChunk::create("PROP:DATA");
  props->add_chunk(leaf("INFO", 'i'));
  list->add_chunk(props);
  check(list->get_type() == "LIST", "automatic LIST");
  tree->add_chunk("", list);
  TArray<char> binary(3);
  const unsigned char marker[] = {0xff, 0xfe, 0x00, 0x81};
  std::memcpy((char *)binary, marker, sizeof(marker));
  tree->add_chunk("", GIFFChunk::create("TAIL", binary));
  GP<ByteStream> stream = ByteStream::create();
  tree->save_file(stream);
  stream->seek(0);
  GP<GIFFManager> loaded = GIFFManager::create();
  loaded->load_file(stream);
  int position = -1;
  GP<GIFFChunk> first = loaded->get_chunk("DATA.DATA", &position);
  check(first && position == 0 && first->get_type() == "PROP",
        "properties must precede ordinary children");
  GP<GIFFChunk> tail = loaded->get_chunk("TAIL", &position);
  check(tail && position == 1 && tail->get_data().size() == 4 &&
        !std::memcmp((const char *)tail->get_data(), marker, sizeof(marker)),
        "Binary payload after a nested LIST keeps its BOM-like bytes");
}
}

int main()
{
  G_TRY {
    paths_and_io();
    load_open_form();
    array_bounds();
    short_ids();
    container_types();
    root_paths();
    child_deletion();
    property_order();
    rejected_component();
    included_components();
    info_and_dump();
    stdio_modes();
  } G_CATCH(ex) {
    std::fprintf(stderr, "%s\n", ex.get_cause());
    return 1;
  } G_ENDCATCH;
  std::puts("PASS IFF paths, deletion, property order, INFO, chunk dumps and stdio modes");
  return 0;
}

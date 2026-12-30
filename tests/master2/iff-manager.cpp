// SPDX-License-Identifier: GPL-2.0-or-later
// GIFF paths count matching siblings. Positions count all siblings.
#include "config.h"
#include "GIFFManager.h"
#include "GException.h"
#include <cstdio>
#include <cstring>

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
  GP<ByteStream> stream = ByteStream::create();
  tree->save_file(stream);
  stream->seek(0);
  GP<GIFFManager> loaded = GIFFManager::create();
  loaded->load_file(stream);
  int position = -1;
  GP<GIFFChunk> first = loaded->get_chunk("DATA.DATA", &position);
  check(first && position == 0 && first->get_type() == "PROP",
        "properties must precede ordinary children");
}
}

int main()
{
  G_TRY {
    paths_and_io();
    short_ids();
    child_deletion();
    property_order();
  } G_CATCH(ex) {
    std::fprintf(stderr, "%s\n", ex.get_cause());
    return 1;
  } G_ENDCATCH;
  std::puts("PASS IFF paths, short IDs, deletion, property order and binary data");
  return 0;
}

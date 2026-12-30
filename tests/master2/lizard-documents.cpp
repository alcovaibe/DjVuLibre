// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"
#include "ByteStream.h"
#include "DataPool.h"
#include "DjVmDir0.h"
#include "DjVmDoc.h"
#include "DjVmNav.h"
#include "DjVuDocument.h"
#include "DjVuInfo.h"
#include "DjVuNavDir.h"
#include "IFFByteStream.h"
#include <cstdio>
#include <cstring>

namespace {
void check(bool ok, const char *why)
{
  if (!ok)
    G_THROW(why);
}

void sparse_reads()
{
  // Write into two holes, then span the known and unknown regions.
  GP<DataPool> pool = DataPool::create();
  pool->add_data("ij", 8, 2);
  pool->add_data("de", 3, 2);
  pool->add_data("fg", 5, 2);
  char bytes[16];
  check(!pool->has_data(2, 5) && !pool->has_data(6, 3) &&
        pool->get_data(bytes, 3, 7) == 4 && !std::memcmp(bytes, "defg", 4),
        "read stops at first hole");
  pool->add_data("cdefghi", 2, 7);
  pool->add_data("ab", 0, 2);
  pool->add_data("jk", 9, 2);
  pool->set_eof();
  check(pool->has_data(0, 11) && pool->get_data(bytes, 0, 16) == 11 &&
        !std::memcmp(bytes, "abcdefghijk", 11), "merge and extend sparse ranges");
  GP<DataPool> middle = DataPool::create(pool, 2, 7);
  GP<DataPool> inner = DataPool::create(middle, 1, 3);
  check(inner->get_data(bytes, 0, 16) == 3 && !std::memcmp(bytes, "def", 3) &&
        inner->get_data(bytes, 3, 1) == 0 && inner->get_data(bytes, 0, 0) == 0,
        "nested pool offset and end");
}

GP<DataPool> page()
{
  GP<ByteStream> bytes = ByteStream::create();
  GP<IFFByteStream> iff = IFFByteStream::create(bytes);
  iff->put_chunk("FORM:DJVU", true);
  iff->put_chunk("INFO");
  GP<DjVuInfo> info = DjVuInfo::create();
  info->width = 38;
  info->height = 21;
  info->encode(*iff->get_bytestream());
  iff->close_chunk();
  iff->close_chunk();
  bytes->seek(0);
  return DataPool::create(bytes);
}

void directory_positions()
{
  typedef DjVmDir::File File;
  GP<DjVmDir> dir = DjVmDir::create();
  GP<File> a = File::create("a", "a", "A", File::PAGE);
  GP<File> b = File::create("b", "b", "B", File::PAGE);
  GP<File> c = File::create("c", "c", "C", File::PAGE);
  GP<File> dict = File::create("dict", "dict", "Dictionary", File::INCLUDE);
  check(dir->insert_file(c) == 0 && dir->insert_file(dict, 0) == 0 &&
        dir->insert_file(a, 0) == 0 && dir->insert_file(b, 2) == 2,
        "physical insertion positions");
  check(dir->get_files_num() == 4 && dir->get_pages_num() == 3 &&
        dir->pos_to_file(1) == dict && dir->page_to_file(0) == a &&
        dir->page_to_file(1) == b && dir->page_to_file(2) == c &&
        a->get_page_num() == 0 && b->get_page_num() == 1 && c->get_page_num() == 2,
        "renumber pages across non-page components");
}

void legacy_directory()
{
  GP<DjVmDir0> dir = DjVmDir0::create();
  dir->add_file("a", true, 64, 10);
  dir->add_file("dict", false, 74, 20);
  GP<ByteStream> bytes = ByteStream::create();
  dir->encode(*bytes);
  check(bytes->size() == 27 && bytes->size() == dir->get_size(), "DIR0 serialized size");
  bytes->seek(0);
  GP<DjVmDir0> copy = DjVmDir0::create();
  copy->add_file("old", false);
  copy->decode(*bytes);
  check(copy->get_files_num() == 2 && !copy->get_file("old") && !copy->get_file(2) &&
        copy->get_file("a") == copy->get_file(0) && copy->get_file("a")->iff_file &&
        copy->get_file(1)->name == "dict" && !copy->get_file(1)->iff_file &&
        copy->get_file(1)->offset == 74 && copy->get_file(1)->size == 20,
        "DIR0 record order, flags and replacement");
  bool rejected = false;
  G_TRY { copy->add_file("nested/file", true); }
  G_CATCH(ex) { rejected = std::strstr(ex.get_cause(), "DjVmDir0.no_slash"); }
  G_ENDCATCH;
  check(rejected && copy->get_files_num() == 2, "Reject DIR0 paths before insertion");
}

void navigation_directory()
{
  const char pages[] = "one.djvu\n\ntwo pages.djvu\none.djvu\nlast.djvu";
  const GURL::UTF8 index("https://host/doc/index.djvu");
  GP<DjVuNavDir> dir = DjVuNavDir::create(*ByteStream::create(pages, sizeof(pages)-1), index);
  const GURL::UTF8 second("https://host/doc/two%20pages.djvu");
  check(dir->get_pages_num() == 3 && dir->page_to_url(1) == second &&
        dir->url_to_page(second) == 1 && dir->name_to_page("last.djvu") == 2 &&
        dir->name_to_page("unknown") == -1 && dir->url_to_page(index) == -1,
        "Navigation deduplication, final line and reverse indexes");
  dir->insert_page(1, "extra");
  check(dir->page_to_name(2) == "two pages.djvu" && dir->name_to_page("extra") == 1,
        "Insert a navigation entry");
  dir->delete_page(1);
  dir->insert_page(-1, "end");
  GP<ByteStream> out = ByteStream::create();
  dir->encode(*out);
  out->seek(0);
  check(out->getAsUTF8() == "one.djvu\ntwo pages.djvu\nlast.djvu\nend\n",
        "Navigation line order and separators");
  char line[1024] = {};
  std::memset(line, 'x', sizeof(line));
  bool rejected = false;
  G_TRY { dir->decode(*ByteStream::create(line, sizeof(line))); }
  G_CATCH(ex) { rejected = std::strstr(ex.get_cause(), "DjVuNavDir.long_line"); }
  G_ENDCATCH;
  check(rejected && dir->get_pages_num() == 4, "Reject overlong navigation lines before replacing pages");
}

void bookmarks()
{
  typedef DjVmNav::DjVuBookMark Mark;
  GP<DjVmNav> nav = DjVmNav::create();
  nav->append(Mark::create(1, "Part", "#top"));
  nav->append(Mark::create(0, "Intro", "#1"));
  GP<ByteStream> bytes = ByteStream::create();
  nav->encode(bytes);
  bytes->seek(0);
  GP<DjVmNav> copy = DjVmNav::create();
  copy->append(Mark::create(0, "old", "#0"));
  copy->decode(bytes);
  GP<Mark> mark;
  check(copy->getBookMarkCount() == 2 && copy->getBookMark(mark, 0) &&
        mark->count == 1 && mark->displayname == "Part" && mark->url == "#top" &&
        copy->getBookMark(mark, 1) && mark->count == 0 && mark->url == "#1" &&
        !copy->getBookMark(mark, 2) && !mark, "NAVM order, child counts and lookup miss");
  GP<ByteStream> dump = ByteStream::create();
  copy->dump(dump);
  dump->seek(0);
  check(dump->getAsUTF8() ==
        "2 bookmarks:\n\n  count=1\n  (4) Part\n  (4) #top\n\n  count=0\n  (5) Intro\n  (2) #1\n",
        "NAVM text dump");
}

void directory_names()
{
  typedef DjVmDir::File File;
  GP<DjVmDoc> doc = DjVmDoc::create();
  GP<File> a = File::create("upper.djvu", "Page.djvu", "Upper", File::PAGE);
  GP<File> b = File::create("lower.djvu", "page.djvu", "Lower", File::PAGE);
  doc->insert_file(a, page());
  doc->insert_file(b, page());
  GP<DjVmDir> dir = doc->get_djvm_dir();
  GPList<File> files = dir->resolve_duplicates(false);
  check(files.size() == 2 && a->get_save_name() == "Page.djvu" &&
        b->get_save_name() == "lower.djvu", "case collision uses the second load name");
  GP<ByteStream> index = ByteStream::create();
  doc->write_index(index);
  check(a->offset == 0 && b->offset == 0 && a->size > 0 && b->size > 0,
        "an indirect directory stores lengths without offsets");
  index->seek(0);
  GP<IFFByteStream> iff = IFFByteStream::create(index);
  GUTF8String id;
  check(iff->get_chunk(id) && id == "FORM:DJVM" && iff->get_chunk(id) && id == "DIRM",
        "indirect directory header");
  GP<DjVmDir> decoded = DjVmDir::create();
  decoded->decode(iff->get_bytestream());
  check(decoded->is_indirect() && decoded->get_pages_num() == 2 &&
        decoded->page_to_file(0)->get_title() == "Upper" &&
        decoded->page_to_file(1)->get_title() == "Lower", "indirect directory ordering");
  iff->close_chunk();
  iff->close_chunk();
  GP<ByteStream> bundle = ByteStream::create();
  doc->write(bundle);
  check(a->offset > 0 && b->offset >= a->offset + a->size && !(b->offset & 1),
        "reusing the indirect records for a bundle recomputes offsets");
}

void reserved_names()
{
  typedef DjVmDir::File File;
  GP<DjVmDoc> doc = DjVmDoc::create();
  doc->insert_file(File::create("a.djvu", "a.djvu", "First", File::PAGE), page());
  doc->insert_file(File::create("a_1.djvu", "a_1.djvu", "Next", File::PAGE), page());
  GMap<GUTF8String, void *> taken;
  taken["a.djvu"] = 0;
  taken["a_2.djvu"] = 0;
  GP<ByteStream> out = ByteStream::create();
  doc->write(out, taken);
  out->seek(0);
  GP<DjVmDoc> copy = DjVmDoc::create();
  copy->read(*out);
  GP<DjVmDir> dir = copy->get_djvm_dir();
  check(dir->get_pages_num() == 2, "bundle page count");
  GP<File> first = dir->page_to_file(0), second = dir->page_to_file(1);
  check(first->get_load_name() == "a_3.djvu" && first->get_title() == "First" &&
        second->get_load_name() == "a_1.djvu" && second->get_title() == "Next",
        "reserved names, extension and titles");
  check(first->offset > 0 && !(first->offset & 1) && !(second->offset & 1) &&
        second->offset >= first->offset + first->size &&
        copy->get_data(first->get_load_name())->get_length() == first->size,
        "bundle alignment and recorded size");
  out->seek(0);
  GP<DjVuDocument> bundle = DjVuDocument::create(out);
  bundle->wait_for_complete_init();
  check(bundle->is_init_ok() && bundle->get_doc_type() == DjVuDocument::BUNDLED,
        "initialize bundled document");
  GP<DataPool> component = bundle->request_data(0, bundle->page_to_url(1));
  check(component && component->get_length() == second->size,
        "read a page through the document component URL");
  bool rejected = false;
  G_TRY {
    bundle->request_data(0, GURL::UTF8("memory://other/a_1.djvu"));
  } G_CATCH(ex) {
    rejected = true;
  } G_ENDCATCH;
  check(rejected, "reject a component belonging to another bundle");
}
}

int main()
{
  G_TRY {
    sparse_reads();
    directory_positions();
    legacy_directory();
    navigation_directory();
    bookmarks();
    directory_names();
    reserved_names();
  } G_CATCH(ex) {
    std::fprintf(stderr, "%s\n", ex.get_cause());
    return 1;
  } G_ENDCATCH;
  std::puts("PASS sparse reads, nested pools, reserved component names and bundle offsets");
  return 0;
}

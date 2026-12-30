// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"
#include "ByteStream.h"
#include "DataPool.h"
#include "DjVmDoc.h"
#include "DjVuDocument.h"
#include "DjVuInfo.h"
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
    reserved_names();
  } G_CATCH(ex) {
    std::fprintf(stderr, "%s\n", ex.get_cause());
    return 1;
  } G_ENDCATCH;
  std::puts("PASS sparse reads, nested pools, reserved component names and bundle offsets");
  return 0;
}

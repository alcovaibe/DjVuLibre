// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"
#include "DjVuDocument.h"
#include "DjVuDocEditor.h"
#include "DataPool.h"
#include "DjVuFile.h"
#include "ByteStream.h"
#include "DjVmDir0.h"
#include "DjVmDoc.h"
#include "DjVmNav.h"
#include "DjVuInfo.h"
#include "DjVuNavDir.h"
#include "IFFByteStream.h"
#include <cstdlib>
#include <initializer_list>
#include <chrono>
#include <condition_variable>
#include <mutex>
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

// Initializing the first pending page calls the document back for data.
// A fresh request must finish while that callback waits. Bounded waits
// turn a reversed lock order into a test failure instead of hanging make.
class ConcurrentDocument : public DjVuDocument
{
  std::mutex guard;
  std::condition_variable changed;
  bool entered = false, requested = false, overlapped = false;
public:
  void open(const GP<DataPool> &input)
  {
    init_data_pool = input;
    start_init(GURL());
  }

  GP<DataPool> request_data(const DjVuPort *source, const GURL &url) override
  {
    if (url.fname() == "a.djvu")
      {
        std::unique_lock<std::mutex> lock(guard);
        entered = true;
        changed.notify_all();
        overlapped = changed.wait_for(lock, std::chrono::seconds(5),
                                      [this] { return requested; });
      }
    return DjVuDocument::request_data(source, url);
  }

  bool request_during_callback()
  {
    std::unique_lock<std::mutex> lock(guard);
    if (!changed.wait_for(lock, std::chrono::seconds(5), [this] { return entered; }))
      return false;
    lock.unlock();
    GP<DjVuFile> file = get_djvu_file(GUTF8String("c.djvu"));
    lock.lock();
    requested = !!file;
    changed.notify_all();
    return requested;
  }

  bool completed_together()
  {
    std::lock_guard<std::mutex> lock(guard);
    return overlapped;
  }
};

void deferred_components()
{
  // Withhold the directory so that both lookups must use temporary URLs.
  typedef DjVmDir::File File;
  GP<DjVmDoc> bundle = DjVmDoc::create();
  bundle->insert_file(File::create("a.djvu", "a.djvu", "A", File::PAGE), page());
  bundle->insert_file(File::create("b.djvu", "b.djvu", "B", File::PAGE), page());
  bundle->insert_file(File::create("c.djvu", "c.djvu", "C", File::PAGE), page());
  GP<ByteStream> bytes = ByteStream::create();
  bundle->write(bytes);
  bytes->seek(0);
  GP<DataPool> input = DataPool::create();
  GP<ConcurrentDocument> doc = new ConcurrentDocument;
  doc->open(input);
  const GUTF8String id("b.djvu");
  GP<DjVuFile> first = doc->get_djvu_file(0);
  GP<DjVuFile> second = doc->get_djvu_file(id);
  const bool reused = first && second && first != second &&
    first == doc->get_djvu_file(0) && second == doc->get_djvu_file(id);
  const TArray<char> data = bytes->get_data();
  input->add_data(&data[0], data.size());
  input->set_eof();
  const bool requested = doc->request_during_callback();
  check(doc->wait_for_complete_init() && doc->is_init_ok() && reused,
        "reuse pending requests by page number and component ID");
  check(requested && doc->completed_together(), "request another component while resolving a pending URL");
  check(first->get_url() == doc->page_to_url(0) &&
        second->get_url() == doc->page_to_url(1),
        "resolve both temporary URLs with the new directory");
  check(first->get_init_data_pool()->get_length() == bundle->get_data("a.djvu")->get_length() &&
        second->get_init_data_pool()->get_length() == bundle->get_data(id)->get_length(),
        "connect deferred readers to their component data");
}

TArray<char> pool_bytes(const GP<DataPool> &pool)
{
  GP<ByteStream> bytes = ByteStream::create();
  bytes->copy(*pool->get_stream());
  return bytes->get_data();
}

bool same_bytes(const TArray<char> &a, const TArray<char> &b)
{
  return a.size() > 0 && a.size() == b.size() && !std::memcmp(&a[0], &b[0], a.size());
}

void editor_includes()
{
  // Pool insertion takes only a single page. It must drop every INCL
  // without changing the order or payloads of other chunks.
  GP<ByteStream> bytes = ByteStream::create();
  GP<IFFByteStream> iff = IFFByteStream::create(bytes);
  iff->put_chunk("FORM:DJVU", true);
  iff->put_chunk("INFO");
  GP<DjVuInfo> info = DjVuInfo::create();
  info->width = 38;
  info->height = 21;
  info->encode(*iff->get_bytestream());
  iff->close_chunk();
  for (int i = 0; i < 2; ++i)
    {
      iff->put_chunk("INCL");
      iff->get_bytestream()->writestring(GUTF8String("missing.iff"));
      iff->close_chunk();
      iff->put_chunk(i ? "TWO2" : "ONE1");
      iff->get_bytestream()->writestring(GUTF8String(i ? "two" : "one"));
      iff->close_chunk();
    }
  iff->close_chunk();
  bytes->seek(0);
  GP<DataPool> pool = DataPool::create(bytes);
  GP<DjVuDocEditor> editor = DjVuDocEditor::create_wait();
  const GURL::UTF8 name("memory://doc/page.djvu");
  editor->insert_page(pool, name);
  GP<DjVuFile> file = editor->get_djvu_file(0);
  check(file && file->get_chunks_number() == 3 && file->get_chunk_name(0) == "INFO" &&
        file->get_chunk_name(1) == "ONE1" && file->get_chunk_name(2) == "TWO2",
        "strip all INCL chunks during pool insertion");
  const TArray<char> before = pool_bytes(file->get_init_data_pool());
  check(same_bytes(before, pool_bytes(DjVuFile::unlink_file(pool, "missing.iff"))),
        "legacy pool removal drops repeated references to the same include");
  editor->create_shared_anno_file();
  GP<DjVmDir::File> shared = editor->get_djvm_dir()->get_shared_anno_file();
  check(shared && file->get_chunks_number() == 4 && file->get_chunk_name(1) == "INCL",
        "insert a shared annotation reference after INFO");
  editor->simplify_anno();
  editor->remove_file(shared->get_load_name());
  check(file->get_chunks_number() == 3 && !editor->get_djvm_dir()->get_shared_anno_file() &&
        same_bytes(before, pool_bytes(file->get_init_data_pool())),
        "unlink shared annotations and retain every unrelated byte");
}

void batch_removal(bool remove_unref, bool rename=false)
{
  GP<DjVuDocEditor> editor = DjVuDocEditor::create_wait();
  for (int i = 0; i != 4; ++i)
    {
      GP<DataPool> data = page();
      editor->insert_page(data, GURL::UTF8("memory://doc/p" + GUTF8String(i) + ".djvu"));
    }
  editor->create_shared_anno_file();
  const auto directory = editor->get_djvm_dir();
  const auto shared = directory->get_shared_anno_file();
  check(!!shared, "shared annotation before batch removal");
  if (rename)
    {
      const auto shared_id = shared->get_load_name();
      editor->set_file_name(shared_id, "renamed.djvi");
      editor->set_page_name(0, "first.djvu");
      check(directory->name_to_file("renamed.djvi") == shared &&
            directory->id_to_file(shared_id) == shared &&
            directory->name_to_file("first.djvu") == directory->id_to_file("p0.djvu"),
            "save names must not replace the original component IDs");
    }

  GList<int> pages;
  pages.append(50);
  editor->remove_pages(pages, remove_unref);
  check(directory->get_pages_num() == 4, "skip a selection beyond the last page");
  pages.append(2);
  pages.append(0);
  pages.append(2);
  editor->remove_pages(pages, remove_unref);
  check(directory->get_pages_num() == 2 && editor->page_to_id(0) == "p1.djvu" &&
        editor->page_to_id(1) == "p3.djvu", "resolve unsorted duplicate pages before removal");
  check(directory->get_shared_anno_file() == shared &&
        editor->get_djvu_file(0)->get_chunk_name(1) == "INCL" &&
        editor->get_djvu_file(1)->get_chunk_name(1) == "INCL",
        "retain both surviving references to shared annotations");

  pages.empty();
  pages.append(1);
  pages.append(0);
  editor->remove_pages(pages, remove_unref);
  check(!directory->get_pages_num() &&
        directory->get_files_num() == (remove_unref ? 0 : 1) &&
        (!!directory->get_shared_anno_file() == !remove_unref),
        "only the final parent may retire the shared annotation");
}

void renamed_page_ids()
{
  const auto editor = DjVuDocEditor::create_wait();
  for (int i = 0; i != 2; ++i)
    {
      auto data = page();
      editor->insert_page(data, GURL::UTF8("memory://doc/p" + GUTF8String(i) + ".djvu"));
    }
  editor->create_shared_anno_file();
  const auto directory = editor->get_djvm_dir();
  const auto shared = directory->get_shared_anno_file();
  const auto first = editor->get_djvu_file(0);
  const auto second = editor->get_djvu_file(1);
  editor->set_page_name(0, "renamed.djvu");
  editor->set_page_name(1, "p0.djvu");
  check(first != second && second->get_url().fname() == editor->page_to_id(0),
        "cached save name can coincide with another load ID");
  GList<int> pages;
  pages.append(0);
  editor->remove_pages(pages);
  check(directory->get_pages_num() == 1 && editor->page_to_id(0) == "p1.djvu" &&
        directory->get_shared_anno_file() == shared && second->get_chunk_name(1) == "INCL",
        "retain the other parent when a save name matches a load ID");
}

void include_order()
{
  const auto editor = DjVuDocEditor::create_wait();
  for (int i = 0; i != 3; ++i)
    {
      auto data = page();
      editor->insert_page(data, GURL::UTF8("memory://doc/p" + GUTF8String(i) + ".djvu"));
    }
  const auto parent = editor->get_djvu_file(0);
  const auto first = editor->page_to_id(1);
  const auto second = editor->page_to_id(2);
  parent->insert_file(first, 1);
  parent->insert_file(second, 2);
  parent->insert_file(first, 3);
  auto snapshot = parent->get_included_files(false);
  check(snapshot.size() == 2 && snapshot[snapshot.nth(0)]->get_url().fname() == first &&
        snapshot[snapshot.nth(1)]->get_url().fname() == second,
        "reuse the first occurrence of a repeated include");
  check(!parent->find_ndir() && !parent->decode_ndir(), "visit children without navigation");
  parent->unlink_file(first);
  auto remaining = parent->get_included_files();
  check(remaining.size() == 1 && remaining[remaining.nth(0)] == snapshot[snapshot.nth(1)] &&
        snapshot.size() == 2 && snapshot[snapshot.nth(0)]->get_url().fname() == first &&
        parent->get_chunks_number() == 2, "unlink every occurrence and preserve prior snapshots");
}

void linked_page_removal()
{
  GP<DjVuDocEditor> editor = DjVuDocEditor::create_wait();
  for (int i = 0; i != 3; ++i)
    {
      GP<DataPool> data = page();
      editor->insert_page(data, GURL::UTF8("memory://doc/p" + GUTF8String(i) + ".djvu"));
    }
  editor->create_shared_anno_file();
  const auto parent = editor->get_djvu_file(1);
  parent->insert_file(editor->page_to_id(0), 1);
  check(parent->get_chunks_number() == 3, "one page also includes another page");
  GList<int> pages;
  pages.append(0);
  pages.append(2);
  editor->remove_pages(pages);
  check(editor->get_pages_num() == 1 && editor->page_to_id(0) == "p1.djvu" &&
        parent->get_chunks_number() == 2 && parent->get_chunk_name(1) == "INCL" &&
        editor->get_djvm_dir()->get_shared_anno_file(),
        "unlink a removed page but retain the surviving page's annotation");
}

void malformed_include()
{
#ifdef UNIX
  char pattern[] = "import-test-XXXXXX";
  check(mkdtemp(pattern), "create group import fixture");
  const GURL::Filename::UTF8 root(pattern);
  const GURL::UTF8 source("page.djvu", root);
  const GURL::UTF8 child("child.djvi", root);
  {
    GP<IFFByteStream> out = IFFByteStream::create(ByteStream::create(source, "wb"));
    out->put_chunk("FORM:DJVU", true);
    for (const char *name : {" \t\n ", " child.djvi\n"})
      {
        out->put_chunk("INCL");
        out->get_bytestream()->writall(name, std::strlen(name));
        out->close_chunk();
      }
    out->close_chunk();
    out = IFFByteStream::create(ByteStream::create(child, "wb"));
    out->put_chunk("FORM:DJVI", true);
    out->put_chunk("ANTa");
    out->close_chunk();
    out->close_chunk();
  }
  bool rejected = false, retained = false;
  {
    GP<DjVuDocEditor> editor = DjVuDocEditor::create_wait();
    G_TRY {
      editor->insert_page(source);
    } G_CATCH(ex) {
      rejected = std::strstr(ex.get_cause(), "DjVuFile.malformed");
    } G_ENDCATCH;
    if (editor->get_djvm_dir()->id_to_file("child.djvi"))
      {
        GP<DjVuFile> file = editor->get_djvu_file(0);
        retained = file && file->get_chunks_number() == 1 && file->get_chunk_name(0) == "INCL";
      }
  }
  check(!root.cleardir() && !root.deletefile(), "remove group import fixture");
  check(rejected && retained, "report empty INCL and retain the next valid child");
#endif
}

// Use protected entry points to hold one request pending while two adjacent
// stored requests finish. No download or asynchronous image decode is needed.
class ThumbnailDocument : public DjVuDocument
{
  struct Request : public ThumbReq
  {
    explicit Request(int number) : ThumbReq(number, DataPool::create()) {}
  };
public:
  void exercise()
  {
    init_data_pool = page();
    start_init(GURL());
    wait_for_complete_init();
    ::check(is_init_ok(), "initialize thumbnail queue");

    GP<ByteStream> bytes = ByteStream::create();
    {
      GP<IFFByteStream> iff = IFFByteStream::create(bytes);
      iff->put_chunk("FORM:THUM", true);
      for (int i = 0; i < 2; ++i)
        {
          iff->put_chunk("TH44");
          iff->get_bytestream()->write8(41 + i);
          iff->close_chunk();
        }
      iff->close_chunk();
    }
    bytes->seek(0);
    GP<DjVuFile> file = DjVuFile::create(bytes);
    GP<ThumbReq> wait = new Request(0);
    ::check(add_thumb_req(wait) == wait, "queue first thumbnail");
    GP<ThumbReq> ready[2];
    for (int i = 0; i < 2; ++i)
      {
        ready[i] = new Request(i + 1);
        ready[i]->thumb_file = file;
        ready[i]->thumb_chunk = i;
        add_thumb_req(ready[i]);
      }
    GP<ThumbReq> duplicate = new Request(2);
    ::check(add_thumb_req(duplicate) == ready[1] && get_thumbnail(2, true) == ready[1]->data_pool &&
          pending.thumbnails.size() == 3, "share the original pending pool by page number");
    process_threqs();
    ::check(pending.thumbnails.size() == 1 && get_thumbnail(0, true) == wait->data_pool &&
          !wait->data_pool->is_eof(), "incomplete thumbnail remains pending");
    for (int i = 0; i < 2; ++i)
      ::check(!ready[i]->thumb_file && ready[i]->data_pool->is_eof() &&
            ready[i]->data_pool->get_stream()->read8() == 41u + i,
            "finish consecutive stored requests without skipping a chunk");
    wait->thumb_file = file;
    wait->thumb_chunk = 1;
    process_threqs();
    ::check(pending.thumbnails.isempty() && wait->data_pool->is_eof() &&
          wait->data_pool->get_stream()->read8() == 42, "complete remaining thumbnail");
  }
};

void thumbnail_groups()
{
  // Exercise the first single-image group, a full group and a partial one.
  GP<DjVuDocEditor> editor = DjVuDocEditor::create_wait();
  for (int i = 0; i < 4; ++i)
    {
      GP<DataPool> data = page();
      editor->insert_page(data, GURL::UTF8("memory://doc/p" + GUTF8String(i) + ".djvu"), -3);
    }
  editor->generate_thumbnails(32);
  check(editor->get_thumbnails_num() == 4, "generate four thumbnails");
  GP<ByteStream> bytes = ByteStream::create();
  const int previous = DjVuDocEditor::thumbnails_per_file;
  DjVuDocEditor::thumbnails_per_file = 2;
  editor->write(bytes, true);
  DjVuDocEditor::thumbnails_per_file = previous;
  bytes->seek(0);
  GP<DjVuDocument> copy = DjVuDocument::create(bytes);
  copy->wait_for_complete_init();
  check(copy->is_init_ok() && copy->get_pages_num() == 4, "open thumbnail bundle");
  GP<DjVmDir> directory = copy->get_djvm_dir();
  check(directory->get_files_num() == 7 &&
        directory->pos_to_file(0)->get_load_name() == "p0.thumb" &&
        directory->pos_to_file(2)->get_load_name() == "p2.thumb" &&
        directory->pos_to_file(5)->get_load_name() == "p3.thumb",
        "thumbnail files precede their groups and use the final page basename");
  for (int i = 0; i < 4; ++i)
    check(!!copy->get_thumbnail(i, true), "read each thumbnail from its stored group");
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
    deferred_components();
    editor_includes();
    malformed_include();
    batch_removal(true);
    batch_removal(false);
    batch_removal(true, true);
    batch_removal(false, true);
    renamed_page_ids();
    include_order();
    linked_page_removal();
    GP<ThumbnailDocument> thumbnails = new ThumbnailDocument;
    thumbnails->exercise();
    thumbnail_groups();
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
  std::puts("PASS deferred component requests, include editing and thumbnail groups");
  std::puts("PASS sparse reads, nested pools, reserved component names and bundle offsets");
  return 0;
}

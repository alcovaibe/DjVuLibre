// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise both inline accessors and out-of-line methods across a library boundary.
#include "config.h"
#include "DjVuToPS.h"
#include "DjVmDir.h"
#include "DataPool.h"
#include "ByteStream.h"
#include "IFFByteStream.h"
#include "ZPCodec.h"
#include "JB2Image.h"
#include "GBitmap.h"
#include "DjVuDocument.h"
#include "DjVuDocEditor.h"
#include "GURL.h"
#include "DjVuImage.h"
#include "DjVuFile.h"
#include "DjVuInfo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void check(bool ok, const char *why)
{
  if (!ok)
    G_THROW(why);
}

static void directory_indexes()
{
  typedef DjVmDir::File File;
  GP<DjVmDir> dir = DjVmDir::create();
  GP<File> shared = File::create("a", "a.iff", "a", File::SHARED_ANNO);
  GP<File> extra = File::create("b", "b.iff", "b", File::SHARED_ANNO);
  dir->insert_file(shared);
  bool rejected = false;
  try { dir->insert_file(extra); }
  catch (const GException &ex) { rejected = strstr(ex.get_cause(), "DjVmDir.multi_save2"); }
  check(rejected && dir->get_files_num() == 1 && dir->get_shared_anno_file() == shared &&
        !dir->id_to_file("b") && !dir->name_to_file("b.iff"),
        "Rejected shared annotation must not reserve its ID or name");
  dir->delete_file("a");
  dir->insert_file(extra);
  GP<File> last = File::create("z", "z.djvu", "last", File::PAGE);
  GP<File> first = File::create("f", "f.djvu", "first", File::PAGE);
  dir->insert_file(last);
  dir->insert_file(first, 0);
  int page = -1;
  check(dir->pos_to_file(1, &page) == extra && page == 1 &&
        dir->get_page_pos(1) == 2 && last->get_page_num() == 1, "Physical and page order");
  dir->set_file_name("z", "new.djvu");
  dir->set_file_title("z", "end");
  check(!dir->name_to_file("z.djvu") && dir->name_to_file("new.djvu") == last &&
        dir->title_to_file("end") == last, "Directory rename and retitle");
  dir->delete_file("f");
  check(!dir->id_to_file("f") && !dir->name_to_file("f.djvu") &&
        dir->get_pages_num() == 1 && dir->get_page_pos(0) == 1 &&
        dir->page_to_file(0) == last && last->get_page_num() == 0, "Renumber after delete");
  GP<ByteStream> saved = ByteStream::create();
  dir->encode(saved, false, false);
  saved->seek(0);
  dir->decode(saved);
  check(dir->get_pages_num() == 1 && !dir->id_to_file("z") &&
        dir->page_to_file(0) == dir->id_to_file("new.djvu") &&
        dir->get_shared_anno_file() == dir->id_to_file("b.iff"), "Rebuild directory indexes");
  puts("PASS directory lookup, rejected inserts, renaming, reordering and decoding");
}

static void booklet()
{
  typedef DjVuToPS::Options Options;
  Options opts;
  check(opts.get_bookletmode() == Options::OFF && opts.get_bookletmax() == 0 &&
        opts.get_bookletalign() == 0 && opts.get_bookletfold() == 18 &&
        opts.get_bookletfold(3) == 19, "Default booklet options");
  opts.set_bookletmode(Options::RECTOVERSO);
  opts.set_bookletmax(9);
  opts.set_bookletalign(-3);
  opts.set_bookletfold(12, 250);
  Options copy = opts;
  opts.set_bookletmax(-1);
  copy.set_bookletfold(-1, -1);
  check(copy.get_bookletmode() == Options::RECTOVERSO && copy.get_bookletmax() == 12 &&
        copy.get_bookletalign() == -3 && copy.get_bookletfold(1) == 12 &&
        copy.get_bookletfold(2) == 13 && opts.get_bookletmax() == 0,
        "Booklet copy, sheet rounding and fold spacing");
  puts("PASS PostScript booklet settings");
}

static void count_trigger(void *arg)
{
  ++*static_cast<int *>(arg);
}

static bool stopped(DataPool &pool, int pos)
{
  char byte;
  G_TRY
    {
      pool.get_data(&byte, pos, 1);
    }
  G_CATCH(ex)
    {
      if (ex.cmp_cause(DataPool::Stop) != 0)
        G_RETHROW;
      return true;
    }
  G_ENDCATCH;
  return false;
}

static void pool_ranges()
{
  int hits = 0;
  GP<DataPool> source = DataPool::create();
  check(!source->is_eof() && source->get_length() == -1, "Initial pool state");
  source->add_trigger(1, 4, count_trigger, &hits);
  source->add_data("a?", 2);
  source->add_data("b", 1, 1);
  check(hits == 0 && !source->has_data(1, 4), "Partial range");
  source->add_data("cdef", 4);
  check(hits == 1 && source->has_data(1, 4), "Sequential append and trigger");
  source->set_eof();
  GP<DataPool> slice = DataPool::create(source, 1, 4);
  char bytes[8];
  check(source->get_length() == 6 && source->is_eof() && slice->is_eof() &&
        slice->get_data(bytes, 0, sizeof(bytes)) == 4 && !memcmp(bytes, "bcde", 4),
        "Offset, length and EOF propagation");
  GP<DataPool> stream = DataPool::create();
  stream->add_data("a", 1);
  stream->stop(true);
  check(stream->get_data(bytes, 0, 1) == 1 && bytes[0] == 'a' && stopped(*stream, 1),
        "Stop only blocked readers");
  stream->stop();
  check(stopped(*stream, 0), "Stop all readers");
  puts("PASS data pool ranges, trigger and stop modes");
}

static void file_pools(const char *path)
{
  const GURL url = GURL::Filename::UTF8(path);
  GP<DataPool> head = DataPool::create(url, 0, 4);
  GP<DataPool> form = DataPool::create(url, 4, 4);
  GP<DataPool> both = DataPool::create(url, 0, 8);
  check(head != form && both != head && head == DataPool::create(url, 0, 4) &&
        form == DataPool::create(url, 4, -1), "Pool selection by URL, offset and length");
  char bytes[8];
  check(form->get_data(bytes, 0, 4) == 4 && !memcmp(bytes, "FORM", 4), "File offset");
  // Each load unregisters a pool while the registry is iterating.
  DataPool::load_file(url);
  check(head != DataPool::create(url, 0, 4) && form != DataPool::create(url, 4, 4) &&
        both != DataPool::create(url, 0, 8), "Detach all live pools for this file");
  check(head->get_data(bytes, 0, 4) == 4 && !memcmp(bytes, "AT&T", 4),
        "Detached file contents");
  puts("PASS shared file ranges and reentrant pool removal");
}

static void zp_roundtrip()
{
  for (int compat = 0; compat <= 1; ++compat)
    {
      GP<ByteStream> stream = ByteStream::create();
      for (int pass = 0; pass <= 1; ++pass)
        {
          stream->seek(0);
          GP<ZPCodec> coder = ZPCodec::create(stream, pass == 0, compat != 0);
          BitContext context[5] = {0};
          for (int i = 0; i < 8192; ++i)
            {
              int bit = ((i * 13 + i / 7) >> (i % 5)) & 1;
              BitContext &ctx = context[i % 5];
              if (pass == 0)
                coder->encoder(bit, ctx);
              else
                check(coder->decoder(ctx) == bit, "ZP adaptive bit");
            }
        }
    }
  puts("PASS ZP context adaptation in both compatibility modes");
}

static void jb2_roundtrip()
{
  GP<JB2Image> image = JB2Image::create();
  image->set_dimension(60, 32);
  JB2Shape shape;
  shape.parent = -1;
  shape.userdata = 0;
  shape.bits = GBitmap::create(7, 5);
  for (int y = 0; y < 7; ++y)
    for (int x = 0; x < 5; ++x)
      (*shape.bits)[y][x] = (x == 0 || y == 0 || (x == 4 && y == 6));
  JB2Blit blit;
  blit.shapeno = image->add_shape(shape);
  for (int i = 0; i < 12; ++i)
    {
      blit.left = 2 + 9 * (i % 6);
      blit.bottom = 20 - 14 * (i / 6) + (i % 3);
      image->add_blit(blit);
    }
  GP<ByteStream> data = ByteStream::create();
  image->encode(data);
  data->seek(0);
  GP<JB2Image> copy = JB2Image::create();
  copy->decode(data);
  check(copy->get_blit_count() == 12 && copy->get_shape_count() == 1,
        "JB2 dictionary reuse");
  GP<GBitmap> a = image->get_bitmap(), b = copy->get_bitmap();
  check(a->rows() == b->rows() && a->columns() == b->columns(), "JB2 page size");
  for (unsigned int y = 0; y < a->rows(); ++y)
    check(!memcmp((*a)[y], (*b)[y], a->columns()), "JB2 glyph placement");
  puts("PASS JB2 repeated glyph and row transitions");
}

static void document(const char *path)
{
  GP<DjVuDocument> empty = DjVuDocument::create_noinit();
  check(!empty->is_init_complete() && !empty->needs_compression() &&
        !empty->needs_rename() && !empty->can_compress(), "Initial document flags");
  empty->set_needs_compression();
  check(empty->needs_compression(), "Document compression flag");
  GP<DjVuDocument> doc = DjVuDocument::create(GURL::Filename::UTF8(path));
  doc->wait_for_complete_init();
  check(doc->is_init_ok() && doc->is_bundled() && doc->get_pages_num() == 2,
        "Document initialization");
  for (int page = 0; page < 2; ++page)
    check(doc->url_to_page(doc->page_to_url(page)) == page &&
          doc->id_to_page(doc->page_to_id(page)) == page, "Page address");
  puts("PASS document initialization and page addresses");
}

static void page_files(const char *path)
{
  GP<DjVuDocument> doc = DjVuDocument::create(GURL::Filename::UTF8(path));
  doc->wait_for_complete_init();
  for (int page = 1; page >= 0; --page)
    {
      GP<DjVuImage> image = doc->get_page(page);
      check(!!image, "Synchronous page decode");
      GP<DjVuFile> file = image->get_djvu_file();
      check(file && file->is_decode_ok() && file->is_data_present() &&
            file->get_url() == doc->page_to_url(page), "Page file state");
      check(file->info && file->info->width == image->get_width() &&
            file->info->height == image->get_height(), "Public page information");
      file->set_modified(true);
      check(file->is_modified(), "File modification flag");
      file->set_modified(false);
    }
  puts("PASS page file state and public dimensions");
}

#ifdef UNIX
static void single_page_editor()
{
  char pattern[] = "editor-source-XXXXXX";
  check(mkdtemp(pattern), "Create single-page source directory");
  const GURL::Filename::UTF8 root(pattern);
  const GURL::UTF8 page("one.djvu", root);
  {
    const auto out = IFFByteStream::create(ByteStream::create(page, "wb"));
    out->put_chunk("FORM:DJVU", true);
    out->put_chunk("INFO");
    const auto info = DjVuInfo::create();
    info->width = 13;
    info->height = 17;
    info->encode(*out->get_bytestream());
    out->close_chunk();
    out->close_chunk();
  }
  {
    const auto converted = DjVuDocEditor::create_wait(page);
    check(converted->is_init_ok() && converted->get_doc_url() == page &&
          converted->get_orig_doc_type() == DjVuDocument::SINGLE_PAGE &&
          converted->get_save_doc_type() == DjVuDocument::SINGLE_PAGE &&
          converted->is_bundled() && converted->get_pages_num() == 1,
          "Single-page editing uses a bundle without changing the source identity");
    const auto data = converted->request_data(0, page);
    GUTF8String id;
    check(data && IFFByteStream::create(data->get_stream())->get_chunk(id) && id == "FORM:DJVM",
          "The source URL serves the converted stream after initialization");
  }
  check(!root.cleardir() && !root.deletefile(), "Remove single-page source directory");
}
#endif

static void editor_sources(const char *path)
{
  const auto empty = DjVuDocEditor::create_wait();
  check(empty->is_init_ok() && !empty->get_pages_num() &&
        empty->get_orig_doc_type() == DjVuDocument::UNKNOWN_TYPE && !empty->can_be_saved(),
        "A new editor has no source document");
  const GURL::Filename::UTF8 bundle(path);
  const auto loaded = DjVuDocEditor::create_wait(bundle);
  check(loaded->is_init_ok() && loaded->get_doc_url() == bundle &&
        loaded->get_orig_doc_type() == DjVuDocument::BUNDLED && loaded->get_pages_num() == 2,
        "Remember the original bundle");
#ifdef UNIX
  single_page_editor();
#endif
  puts("PASS editor source types and document URLs");
}

static void partial_import(const char *path)
{
  const auto editor = DjVuDocEditor::create_wait();
  GList<GURL> sources;
  // A regular file cannot also contain these two child paths.
  sources.append(GURL::Filename::UTF8(GUTF8String(path) + "/first.djvu"));
  sources.append(GURL::Filename::UTF8(path));
  sources.append(GURL::Filename::UTF8(GUTF8String(path) + "/last.djvu"));
  bool reported = false;
  G_TRY {
    editor->insert_group(sources);
  } G_CATCH(ex) {
    reported = strstr(ex.get_cause(), "\n\n") != 0;
  } G_ENDCATCH;
  check(reported && editor->get_pages_num() == 2,
        "Report both failed imports and retain the intervening bundle");

  const auto id = editor->page_to_id(0);
  const auto first = editor->get_djvu_file(0);
  const auto original = first->get_url();
  editor->set_file_name(id, "new-page.djvu");
  check(first->get_url().fname() == "new-page.djvu" && editor->get_djvu_file(0) == first &&
        editor->request_data(0, original) == first->get_init_data_pool() &&
        editor->request_data(0, first->get_url()) == first->get_init_data_pool(),
        "Resolve both the load ID and save name to the active component");
  editor->remove_thumbnails();
  check(editor->get_thumbnails_size() == -1 && editor->generate_thumbnails(96, 1) == 2 &&
        editor->get_thumbnails_num() == 1 && editor->get_thumbnails_size() == 96,
        "Find the first stored thumbnail when the leading page has none");
  puts("PASS partial import, renamed file cache and sparse thumbnails");
}

static void import_bundle(const char *path)
{
  GP<DjVuDocEditor> editor = DjVuDocEditor::create_wait();
  GList<GURL> sources;
  sources.append(GURL::Filename::UTF8(path));
  editor->insert_group(sources);
  check(editor->get_pages_num() == 2, "Import both bundled pages");
  const GUTF8String first = editor->page_to_id(0);
  const GUTF8String last = editor->page_to_id(1);
  editor->insert_group(sources, 1);
  check(editor->get_pages_num() == 4 && editor->page_to_id(0) == first &&
        editor->page_to_id(3) == last && editor->page_to_id(1) != first &&
        editor->page_to_id(2) != last, "Inserting a bundle preserves existing page IDs");

  GP<ByteStream> data = ByteStream::create();
  editor->write(data, true);
  data->seek(0);
  GP<DjVuDocument> copy = DjVuDocument::create(data);
  copy->wait_for_complete_init();
  check(copy->is_init_ok() && copy->get_pages_num() == 4, "Save and reopen a repeated bundle");
  for (int i=0; i<2; ++i)
    {
      GP<DjVuFile> original = copy->get_djvu_file(i ? 3 : 0);
      GP<DjVuFile> inserted = copy->get_djvu_file(i+1);
      GP<ByteStream> left = ByteStream::create(), right = ByteStream::create();
      left->write8(42);
      right->write8(42);
      original->get_text(*left);
      inserted->get_text(*right);
      check(left->tell() > 2 && left->tell() == right->tell(), "Copied text length");
      left->seek(0);
      right->seek(0);
      check(left->read8() == 42 && left->read8() == 0 &&
            right->read8() == 42 && right->read8() == 0, "Text separator after existing bytes");
      check(left->getAsUTF8() == right->getAsUTF8(), "Imported pages retain their OCR");
    }
  puts("PASS repeated bundle import, stable page IDs and appended OCR");
}

static void editor_roundtrip(const char *path)
{
  GP<DjVuDocEditor> editor = DjVuDocEditor::create_wait(GURL::Filename::UTF8(path));
  check(editor->is_init_ok() && editor->get_pages_num() == 2, "Two-page editor input");
  const GUTF8String first = editor->page_to_id(0);
  const GUTF8String second = editor->page_to_id(1);
  editor->remove_thumbnails();
  editor->generate_thumbnails(160);
  check(editor->get_thumbnails_num() == 2 && editor->get_thumbnails_size() == 160,
        "Generate both page thumbnails");
  DjVuDocument &doc = *editor;
  GP<DataPool> original[2] = { doc.get_thumbnail(0, true), doc.get_thumbnail(1, true) };
  GList<int> pages;
  pages.append(0);
  editor->move_pages(pages, 1);
  GP<ByteStream> data = ByteStream::create();
  editor->write(data, true);
  data->seek(0);
  GP<DjVuDocument> saved = DjVuDocument::create(data);
  saved->wait_for_complete_init();
  check(saved->is_init_ok() && saved->page_to_id(0) == second &&
        saved->page_to_id(1) == first, "Page IDs after moving and saving");
  for (int i = 0; i < 2; ++i)
    {
      GP<DataPool> thumbnail = saved->get_thumbnail(i, true);
      check(thumbnail && original[1-i], "Extract stored TH44");
      GP<ByteStream> before = original[1-i]->get_stream();
      GP<ByteStream> after = thumbnail->get_stream();
      char left[1024], right[1024];
      size_t size;
      do
        {
          size = before->readall(left, sizeof(left));
          check(after->readall(right, sizeof(right)) == size && !memcmp(left, right, size),
                "Thumbnail must follow its page ID");
        }
      while (size == sizeof(left));
      check(after->tell() > 0, "Empty TH44");
    }
  editor->remove_pages(pages);
  check(editor->get_pages_num() == 1 && editor->page_to_id(0) == first,
        "Remove the moved page's predecessor");
  puts("PASS editor thumbnail and page order round trip");
}

static void sparse_write()
{
  char bytes[8];
  int tail = 0, whole = 0;
  GP<DataPool> pool = DataPool::create();
  pool->add_trigger(4, 2, count_trigger, &tail);
  pool->add_trigger(0, 6, count_trigger, &whole);
  pool->add_data("ab", 2);
  pool->add_data("ef", 4, 2);
  check(tail == 1 && whole == 0 && pool->has_data(4, 2) && !pool->has_data(2, 2),
        "Padding must not count as data");
  check(pool->get_data(bytes, 4, 2) == 2 && !memcmp(bytes, "ef", 2),
        "Positioned write lost the bytes beyond the gap");
  pool->add_data("cd", 2);
  pool->set_eof();
  check(whole == 1 && tail == 1 && pool->get_length() == 6 &&
        pool->get_data(bytes, 0, 6) == 6 && !memcmp(bytes, "abcdef", 6),
        "Sequential fill must preserve the tail");
  puts("PASS positioned write beyond the end, gap and trigger ordering");
}

int main(int argc, char **argv)
{
  G_TRY
    {
      check(argc <= 2, "Pass only the optional path to lizard2002.djvu");
      directory_indexes();
      booklet();
      pool_ranges();
      zp_roundtrip();
      jb2_roundtrip();
      if (argc == 2)
        {
          file_pools(argv[1]);
          document(argv[1]);
          page_files(argv[1]);
          editor_roundtrip(argv[1]);
          editor_sources(argv[1]);
          partial_import(argv[1]);
          import_bundle(argv[1]);
        }
      sparse_write();
    }
  G_CATCH(ex)
    {
      ex.perror();
      return 1;
    }
  G_ENDCATCH;
  return 0;
}

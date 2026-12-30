// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the C++ page APIs on both shared and static library builds.
#include "config.h"
#include "ByteStream.h"
#include "DataPool.h"
#include "DjVuDocument.h"
#include "DjVuFile.h"
#include "DjVuImage.h"
#include "DjVuInfo.h"
#include "DjVuToPS.h"
#include "GRect.h"
#include "IFFByteStream.h"
#include <stdio.h>

static void check(bool ok, const char *why)
{
  if (!ok)
    G_THROW(why);
}

static GP<ByteStream> page_stream()
{
  GP<ByteStream> bytes = ByteStream::create();
  GP<IFFByteStream> iff = IFFByteStream::create(bytes);
  iff->put_chunk("FORM:DJVU", 1);
  iff->put_chunk("INFO");
  GP<DjVuInfo> info = DjVuInfo::create();
  info->width = 47;
  info->height = 29;
  info->encode(*iff->get_bytestream());
  iff->close_chunk();
  iff->put_chunk("METa");
  iff->get_bytestream()->writestring(GUTF8String("<title>test</title>"));
  iff->close_chunk();
  iff->put_chunk("ANTa");
  iff->get_bytestream()->writestring(GUTF8String("(zoom page)"));
  iff->close_chunk();
  iff->close_chunk();
  iff->flush();
  bytes->seek(0);
  return bytes;
}

static bool rejects_index(DjVuFile &file, int index)
{
  G_TRY
    {
      file.get_chunk_name(index);
    }
  G_CATCH(ex)
    {
      return !ex.cmp_cause(index < 0 ? ERR_MSG("DjVuFile.illegal_chunk")
                                    : ERR_MSG("DjVuFile.missing_chunk"));
    }
  G_ENDCATCH;
  return false;
}

static void chunks()
{
  for (int mode = DjVuPort::ABORT; mode <= DjVuPort::KEEP_ALL; ++mode)
    {
      const GURL url = GURL::UTF8("internal://test/page.djvu");
      GP<DjVuMemoryPort> source = new DjVuMemoryPort;
      source->add_data(url, DataPool::create(page_stream()));
      GP<DjVuFile> file = DjVuFile::create(url, (DjVuMemoryPort *)source,
          static_cast<DjVuPort::ErrorRecoveryAction>(mode));
      check(file->get_chunks_number() == 3 && file->contains_chunk("METa"),
            "Initial metadata chunk");
      file->remove_meta();
      // Removing a component invalidates the count. An early match must
      // not prevent the next lookup from reaching the final chunk.
      check(file->contains_chunk("INFO") && file->get_chunk_name(0) == "INFO" &&
            file->get_chunk_name(1) == "ANTa", "Early lookup truncated the page");
      check(!file->contains_chunk("METa") && file->get_chunks_number() == 2,
            "Incorrect count after removal");
      check(rejects_index(*file, -1) && rejects_index(*file, 2) &&
            rejects_index(*file, 3), "Chunk bounds");
      GList<GURL> ignore;
      ignore.append(file->get_url());
      check(file->get_merged_anno() && !file->get_merged_anno(ignore, 0),
            "Ignore current annotation source");
    }
  puts("PASS chunk lookup, count invalidation and ignored annotations");
}

class EventLog : public DjVuPort
{
public:
  int layouts, repaints;
  EventLog() : layouts(0), repaints(0) {}
  virtual void notify_relayout(const DjVuImage *) { ++layouts; }
  virtual void notify_redisplay(const DjVuImage *) { ++repaints; }
};

static void image_updates()
{
  GP<DjVuImage> image = DjVuImage::create();
  GP<EventLog> log = new EventLog;
  DjVuPort::get_portcaster()->add_route(image, log);
  image->notify_chunk_done(0, "BM44");
  check(log->layouts == 1 && log->repaints == 0, "Initial bitmap geometry");
  image->notify_chunk_done(0, "INFO");
  image->notify_chunk_done(0, "ANTa");
  image->notify_chunk_done(0, "PM44");
  image->notify_chunk_done(0, "Sjbz");
  image->notify_chunk_done(0, "FG44");
  image->notify_chunk_done(0, "BG44");
  check(log->layouts == 1 && log->repaints == 4, "Subsequent pixel updates");
  DjVuPort::get_portcaster()->del_route(image, log);
  check(!image->get_anno() && !image->get_meta() && !image->get_text(),
        "Empty image layers");

  GP<ByteStream> input = page_stream();
  image->decode(*input);
  check(image->get_real_width() == 47 && image->get_real_height() == 29,
        "Single page stream dimensions");
  GP<DjVuDocument> doc = DjVuDocument::create(page_stream());
  doc->wait_for_complete_init();
  image = doc->get_page(0, true);
  check(!!image, "Document page decode");
  GP<ByteStream> annotations = image->get_anno(), metadata = image->get_meta();
  check(annotations && metadata && !annotations->tell() && !metadata->tell() &&
        !image->get_text(), "Rewound page layers");
  for (int turn = 0; turn < 4; ++turn)
    {
      image->set_rotate(turn);
      GRect original(2, 4, 17, 7), area = original;
      int x = 7, y = 11;
      image->map(area);
      image->map(x, y);
      image->unmap(area);
      image->unmap(x, y);
      check(area == original && x == 7 && y == 11, "Inverse page coordinates");
    }
  puts("PASS image notifications, legacy stream, layers and rotations");
}

class DocumentLog : public DjVuSimplePort
{
public:
  int count;
  long masks[3];
  DocumentLog() : count(0) {}
  virtual void notify_doc_flags_changed(const DjVuDocument *, long added, long)
  {
    if (count < 3)
      masks[count] = added;
    ++count;
  }
};

static void initialization(const char *path)
{
  GP<DocumentLog> single = new DocumentLog;
  GP<DjVuDocument> page = DjVuDocument::create(page_stream(), (DocumentLog *)single);
  page->wait_for_complete_init();
  check(page->is_init_ok() && single->count == 3 &&
        single->masks[0] == DjVuDocument::DOC_TYPE_KNOWN &&
        single->masks[1] == DjVuDocument::DOC_NDIR_KNOWN &&
        single->masks[2] == DjVuDocument::DOC_INIT_OK, "Single page notifications");
  GP<DocumentLog> bundle = new DocumentLog;
  GP<DjVuDocument> doc = DjVuDocument::create_wait(GURL::Filename::UTF8(path),
                                                  (DocumentLog *)bundle);
  check(doc->is_init_ok() && bundle->count == 2 &&
        bundle->masks[0] == (DjVuDocument::DOC_TYPE_KNOWN | DjVuDocument::DOC_DIR_KNOWN) &&
        bundle->masks[1] == DjVuDocument::DOC_INIT_OK, "Bundled document notifications");
  puts("PASS document initialization order for single and bundled pages");
}

struct PrintLog
{
  int count;
  int pages[6];
};

static void on_page(int page, int, int, DjVuToPS::Stage stage, void *data)
{
  PrintLog &log = *static_cast<PrintLog *>(data);
  if (stage == DjVuToPS::PRINTING)
    {
      if (log.count < 6)
        log.pages[log.count] = page;
      ++log.count;
    }
}

static void print_order(const char *path)
{
  GP<DjVuDocument> doc = DjVuDocument::create_wait(GURL::Filename::UTF8(path));
  check(doc->is_init_ok() && doc->get_pages_num() == 2, "Two-page input");
  DjVuToPS ps;
  ps.options.set_mode(DjVuToPS::Options::BW);
  ps.options.set_text(true);
  PrintLog log = {0, {0}};
  ps.set_info_cb(on_page, &log);
  GP<ByteStream> output = ByteStream::create();
  ps.print(*output, doc, "$-1,0,2");
  check(log.count == 4 && log.pages[0] == 1 && log.pages[1] == 0 &&
        log.pages[2] == -1 && log.pages[3] == 1, "Reverse, blank and repeat pages");
  log.count = 0;
  ps.options.set_bookletmode(DjVuToPS::Options::RECTOVERSO);
  ps.options.set_bookletmax(4);
  output = ByteStream::create();
  ps.print(*output, doc, "1,2,2,1,2");
  const int expected[] = {0, 0, 1, 1, 1};
  check(log.count == 5, "Padding produced a page callback");
  for (int i = 0; i < log.count; ++i)
    check(log.pages[i] == expected[i], "Booklet order across signatures");
  puts("PASS PostScript reverse ranges, blank page with text and booklet order");
}

int main(int argc, char **argv)
{
  if (argc != 2)
    return 2;
  G_TRY
    {
      initialization(argv[1]);
      chunks();
      image_updates();
      print_order(argv[1]);
    }
  G_CATCH(ex)
    {
      ex.perror();
      return 1;
    }
  G_ENDCATCH;
  return 0;
}

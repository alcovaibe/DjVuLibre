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
#include "GURL.h"
#include "GOS.h"
#include "GPixmap.h"
#include "GBitmap.h"
#include "IW44Image.h"
#include "IFFByteStream.h"
#include <limits.h>
#include <stdio.h>

static void check(bool ok, const char *why)
{
  if (!ok)
    G_THROW(why);
}

static GP<ByteStream> page_stream(bool extra = false)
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
  if (extra)
    {
      iff->put_chunk("TXTa");
      iff->get_bytestream()->write24(3);
      iff->get_bytestream()->writestring(GUTF8String("abc"));
      iff->close_chunk();
      iff->put_chunk("TEST");
      iff->get_bytestream()->writestring(GUTF8String("xyz"));
      iff->close_chunk();
      iff->put_chunk("ANTa");
      iff->get_bytestream()->writestring(GUTF8String("(mode color)"));
      iff->close_chunk();
    }
  iff->close_chunk();
  iff->flush();
  bytes->seek(0);
  return bytes;
}

static void layer_round_trip()
{
  GP<DjVuDocument> doc = DjVuDocument::create(page_stream(true));
  doc->wait_for_complete_init();
  GP<DjVuImage> image = doc->get_page(0, true);
  check(image && image->get_text() && image->get_meta() && image->get_anno(),
        "Decoded page components");
  GP<DjVuFile> file = image->get_djvu_file();
  check(file && file->description.search("INFO") >= 0 &&
        file->description.search("TEST") > file->description.search("TXTa"),
        "Decoded chunk descriptions");
  GP<IFFByteStream> iff = IFFByteStream::create(file->get_djvu_bytestream(false));
  GUTF8String id;
  check(iff->get_chunk(id) && id == "FORM:DJVU", "Saved page form");
  // The merged annotations replace their first occurrence exactly once.
  const char *order[] = {"INFO", "METa", "ANTa", "ANTa", "TXTa", "TEST"};
  for (const char *expected : order)
    {
      check(iff->get_chunk(id) && id == expected, "Saved page layer order");
      if (id == "TEST")
        check(iff->get_bytestream()->read24() == 0x78797a, "Unknown chunk payload");
      iff->seek_close_chunk();
    }
  check(!iff->get_chunk(id), "Extra saved layer");
  iff->close_chunk();
  puts("PASS page layer descriptions, annotation merge and unknown data");
}

static void standalone_wavelet()
{
  GP<GPixmap> pixels = GPixmap::create(31, 53, &GPixel::RED);
  IWEncoderParms params[2];
  params[0].slices = 50;
  params[1].slices = 70;
  GP<ByteStream> bytes = ByteStream::create();
  GP<IFFByteStream> iff = IFFByteStream::create(bytes);
  IW44Image::create_encode(*pixels)->encode_iff(*iff, 2, params);
  iff->flush();
  bytes->seek(0);
  const GURL url = GURL::UTF8("internal://test/image.iw44");
  GP<DjVuMemoryPort> source = new DjVuMemoryPort;
  source->add_data(url, DataPool::create(bytes));
  GP<DjVuFile> file = DjVuFile::create(url, (DjVuMemoryPort *)source);
  file->resume_decode(true);
  check(file->is_decode_ok() && file->info && file->bg44 &&
        file->info->width == 53 && file->info->height == 31 && file->info->dpi == 100 &&
        file->mimetype == "image/x-iw44", "Standalone PM44 geometry");
  check(file->get_chunks_number() == 2 && file->description.search("PM44") >= 0,
        "Standalone PM44 refinement");
  puts("PASS standalone PM44 header and refinement chunks");
}

static void file_paths()
{
  const GUTF8String raw("two words/%?#");
  check(GURL::decode_reserved(GURL::encode_reserved(raw)) == raw,
        "Reserved character round trip");
#if defined(UNIX)
  check(GURL::expand_name("a/./b/../c", "/tmp") == "/tmp/a/c" &&
        GURL::expand_name("../../a", "/") == "/a" &&
        GURL::expand_name("/a//b/", "/tmp") == "/a/b", "Unix path components");
  const GUTF8String home = GOS::getenv("HOME");
  if (home.length() && home[0] == '/')
    check(GURL::expand_name("~/docs/../page") == GURL::expand_name("page", home),
          "Home directory expansion");
  check(GURL::UTF8("file://localhost/tmp/a%20b").UTF8Filename() == "/tmp/a b",
        "Local file authority");
#elif defined(_WIN32)
  check(GURL::expand_name("a/./b/../c", "C:\\tmp") == "C:\\tmp\\a\\c",
        "Windows path components");
#endif
  puts("PASS file URL conversion and path expansion");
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
  void notify_relayout(const DjVuImage *) override { ++layouts; }
  void notify_redisplay(const DjVuImage *) override { ++repaints; }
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
  // Check routing from the underlying file, including the first INFO
  // on a new listener and disconnecting a destination between events.
  GP<DjVuFile> source = image->get_djvu_file();
  GP<DjVuImage> listener = DjVuImage::create(source);
  GP<EventLog> events = new EventLog;
  DjVuPortcaster *caster = DjVuPort::get_portcaster();
  caster->add_route(listener, events);
  caster->notify_chunk_done(source, "INFO");
  caster->notify_chunk_done(source, "BM44");
  caster->del_route(listener, events);
  caster->notify_chunk_done(source, "PM44");
  check(events->layouts == 1 && events->repaints == 1, "File to image event routing");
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
  void notify_doc_flags_changed(const DjVuDocument *, long added, long) override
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

static GUTF8String export_xml(const DjVuDocument &doc, int page, int flags = 0)
{
  GP<ByteStream> out = ByteStream::create();
  doc.writeDjVuXML(out, flags, page);
  out->seek(0);
  return out->getAsUTF8();
}

static bool rejects_page(const DjVuDocument &doc, int page)
{
  G_TRY
    {
      export_xml(doc, page);
    }
  G_CATCH(ex)
    {
      return !ex.cmp_cause(ERR_MSG("DjVuDocument.big_num"));
    }
  G_ENDCATCH;
  return false;
}

static void xml_pages(const char *path)
{
  GP<DjVuDocument> single = DjVuDocument::create(page_stream(true));
  single->wait_for_complete_init();
  GP<DjVuFile> file = single->get_djvu_file(0);
  const GUTF8String first = export_xml(*single, 0);
  check(first == export_xml(*single, -1) && first.search("height=\"29\" width=\"47\"") >= 0 &&
        first.search("<title>test</title>") >= 0, "Single page XML geometry and metadata");
  check(!file->info && !file->is_decode_ok(), "XML selection started the page decoder");
  const GUTF8String plain = export_xml(*single, 0, DjVuImage::NOMETA | DjVuImage::NOMAP);
  check(plain.search("usemap=") < 0 && plain.search("<title>") < 0, "XML layer selection");
  GP<DjVuImage> decoded = single->get_page(0, true);
  check(decoded && file->is_decode_ok() && first == export_xml(*single, 0),
        "Identical XML after decoding");
  check(rejects_page(*single, 1) && rejects_page(*single, INT_MAX), "Out of range XML page");

  GP<DjVuDocument> book = DjVuDocument::create_wait(GURL::Filename::UTF8(path));
  const GUTF8String all = export_xml(*book, -1);
  const GUTF8String begin("<BODY>\n"), end("</BODY>");
  GUTF8String combined;
  for (int i = 0; i < 2; ++i)
    {
      const GUTF8String one = export_xml(*book, i);
      const int start = one.search(begin) + begin.length();
      const int stop = one.search(end);
      check(start >= (int)begin.length() && stop > start, "Missing XML body");
      combined += GUTF8String(one, start, stop - start);
    }
  check(all.search(begin + combined + end) >= 0, "Two-page XML order");
  puts("PASS XML selection, metadata, decoding and page order");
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
      xml_pages(argv[1]);
      chunks();
      layer_round_trip();
      file_paths();
      standalone_wavelet();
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

// SPDX-License-Identifier: GPL-2.0-or-later
// Check the C++ stream, directory, locale and selection APIs without external codecs.
#include "config.h"
#include "BSByteStream.h"
#include "DataPool.h"
#include "DjVmDir.h"
#include "DjVuMessage.h"
#include "DjVuText.h"
#include "GURL.h"
#include "IFFByteStream.h"
#include <stdio.h>
#include <string.h>
#include <string>
#ifdef UNIX
#if HAVE_PTHREAD
#include <atomic>
#include <thread>
#endif
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>
#endif

static void check(bool result, const char *why)
{
  if (!result)
    G_THROW(why);
}

static void check_url_arguments(const GURL &url)
{
  check(url.name() == "file%20x.djvu" && url.fname() == "file x.djvu" &&
        url.hash_argument() == "p 1" && url.cgi_arguments() == 5 &&
        url.cgi_value(0) == "1&2", "Path normalization and escaped arguments");
  const DArray<GUTF8String> names = url.djvu_cgi_names();
  const DArray<GUTF8String> values = url.djvu_cgi_values();
  check(url.djvu_cgi_arguments() == 3 && names.size() == 3 && values.size() == 3 &&
        names[0] == "zoom" && values[1] == "3=4" && names[2] == "flag" &&
        !values[2].length(), "Case-insensitive DJVUOPTS and empty values");
  check(url.djvu_cgi_name(1) == "page" && url.djvu_cgi_value(1) == "3=4" &&
        !url.djvu_cgi_name(-1).length() && !url.djvu_cgi_value(3).length(),
        "Indexed DjVu arguments");
}

static void url_arguments()
{
  GURL::UTF8 url("https://host/a//b/../file%20x.djvu#p%201?ref=1%262;dJvuOpts&zoom=125&page=3=4&&flag");
  check_url_arguments(url);
  url.add_djvu_cgi_argument("mode", "a & b");
  check(url.cgi_arguments() == 6 && url.djvu_cgi_value(3) == "a & b" &&
        url.get_string().search("&mode=a%20%26%20b") > 0, "Reuse existing options marker");
  url.clear_djvu_cgi_arguments();
  check(url.get_string() == "https://host/a/file%20x.djvu#p%201?ref=1%262" &&
        url.djvu_cgi_names().size() == 0 && !url.djvu_cgi_arguments(),
        "Keep the fragment and ordinary arguments");
  url.add_djvu_cgi_argument("fit");
  check(url.cgi_name(1) == "DJVUOPTS" && url.djvu_cgi_name(0) == "fit" &&
        !url.djvu_cgi_value(0).length(), "Insert a missing options marker");
  url.clear_all_arguments();
  check(!url.cgi_arguments() && url.get_string() == "https://host/a/file%20x.djvu" &&
        GURL::decode_reserved("%2f%GG%") == "/%GG%", "Clear arguments and preserve bad escapes");
  check(GURL::encode_reserved("\xd0\xaf") == "%D0%AF" &&
        GURL::decode_reserved("%D0%AF") == "\xd0\xaf", "UTF-8 octets in a URL");
  puts("PASS URL paths, fragments, escapes and DjVu arguments");
}

static void local_paths()
{
#ifdef UNIX
  char pattern[] = "url-test-XXXXXX";
  check(mkdtemp(pattern), "Create directory fixture");
  const GURL::Filename::UTF8 root(pattern);
  const GURL::UTF8 nested("sub folder", root);
  check(root.is_dir() && !root.is_file() && !nested.is_local_path() &&
        !nested.mkdir(), "Local directory status");
  const GURL::UTF8 file("a#b?.djvu", nested);
  ByteStream::create(file, "wb")->write8('x');
  const GList<GURL> entries = nested.listdir();
  check(entries.size() == 1 && entries[entries] == file && file.is_local_path() &&
        file.is_file() && !file.is_dir(), "List one local filename with reserved characters");
  check(!root.cleardir() && root.listdir().isempty() && !root.deletefile(),
        "Clear nested directories and remove the fixture");
  puts("PASS local path status, directory listing and recursive cleanup");
#endif
}

static void profile(const char *expected)
{
  GList<GURL> paths = DjVuMessage::GetProfilePaths();
  GPosition first = paths;
  check(first && paths[first] == GURL::Filename::UTF8(expected), "Message catalog priority");
  GList<GURL> cached = DjVuMessage::GetProfilePaths();
  check(cached.size() == paths.size() && cached[cached] == paths[first], "Cached catalog path");
  const GUTF8String message = DjVuMessage::LookUpUTF8(ERR_MSG("DjVmDir.bad_file") "\tpage01");
  check(message.search("12001") >= 0 && message.search("page01") >= 0 &&
        message.search(GURL::Filename::UTF8(expected).fname() == "de" ? "Datei-ID" : "File ID") >= 0,
        "Localized catalog and message arguments");
  check(&DjVuMessage::create_full() == &DjVuMessageLite::create_lite() &&
        DjVuMessage::LookUpUTF8(ERR_MSG("DjVmDir.bad_file") "\tpage01") == message,
        "Reuse the loaded catalog");
  GP<ByteStream> output = ByteStream::create();
  output->formatmessage(ERR_MSG("DjVmDir.bad_file") "\t%s", "page01");
  output->writemessage(ERR_MSG("DjVmDir.bad_file") "\tpage01");
  output->seek(0);
  check(output->getAsUTF8() == message + message, "Formatted and direct message output");
  puts("PASS profile directory, locale precedence and catalog lookup");
}

static void component_names()
{
  typedef DjVmDir::File File;
  GP<File> file = File::create("part\\nested/page.djvu", "", "", File::PAGE);
  check(file->get_load_name() == "page.djvu" && file->get_save_name() == "page.djvu" &&
        file->get_title() == "page.djvu" && file->is_page(), "Default component name");
  check(file->check_save_name(true) == "page.djvu" && !file->valid_name,
        "Bundled components skip native conversion");
  check(file->check_save_name(false) == "page.djvu" && file->valid_name &&
        file->check_save_name(false) == "page.djvu", "Cached native name");
  file = File::create("id", "file:///tmp/other.djvu", "Chapter", File::INCLUDE);
  check(file->get_load_name() == "id" && file->get_save_name() == "other.djvu" &&
        file->get_title() == "Chapter" && file->is_include(), "Separate id, URL and title");
  file = File::create("id", "chapter/first page.djvu", "", File::PAGE);
  check(file->get_save_name() == "first page.djvu", "Relative filename with spaces");
  bool rejected = false;
  G_TRY { File::safe_component("part\\.."); }
  G_CATCH(ex) { rejected = true; }
  G_ENDCATCH;
  check(rejected, "Degenerate component");
  puts("PASS bundled, indirect and native component names");
}

static void unicode()
{
  const char expected[] = "A\xd0\xaf";
  const unsigned char be[] = {0, 65, 4, 47};
  const unsigned char le[] = {65, 0, 47, 4};
  const uint16_t native16[] = {65, 0x42f};
  const uint32_t native32[] = {65, 0x42f};
  const unsigned char ucs4[][8] = {
    {0, 0, 0, 65, 0, 0, 4, 47}, {65, 0, 0, 0, 47, 4, 0, 0},
    {0, 0, 65, 0, 0, 0, 47, 4}, {0, 65, 0, 0, 4, 47, 0, 0}
  };
  const GStringRep::EncodeType formats[] = {GStringRep::XUCS4BE, GStringRep::XUCS4LE,
                                           GStringRep::XUCS4_2143, GStringRep::XUCS4_3412};
  const unsigned char markers[][4] = {
    {0, 0, 0xfe, 0xff}, {0xff, 0xfe, 0, 0}, {0, 0, 0xff, 0xfe}, {0xfe, 0xff, 0, 0}
  };
  for (int i = 0; i < 4; ++i)
    {
      check(GUTF8String::create(ucs4[i], 8, formats[i]) == expected, "UCS-4 byte order");
      const GUTF8String mark = GUTF8String::create(markers[i], 4, GStringRep::XUTF8);
      check(!mark.length() && GUTF8String::create(ucs4[i], 8, mark.get_remainder()) == expected,
            "UCS-4 byte order carried to the next buffer");
    }
  check(GUTF8String::create(native32, sizeof(native32), GStringRep::XUCS4) == expected &&
        GUTF8String::create(native16, sizeof(native16), GStringRep::XUTF16) == expected &&
        GUTF8String::create(be, 4, GStringRep::XUTF16BE) == expected &&
        GUTF8String::create(le, 4, GStringRep::XUTF16LE) == expected &&
        GUTF8String::create(expected, 3, GStringRep::XUTF8) == expected, "UTF conversions");
  const unsigned char lead[] = {65, 0xd0};
  const unsigned char tail[] = {0xaf};
  const GUTF8String prefix = GUTF8String::create(lead, 2, GStringRep::XUTF8);
  check(prefix == "A" && prefix + GUTF8String::create(tail, 1, prefix.get_remainder()) == expected,
        "UTF-8 sequence split over two buffers");
  puts("PASS Unicode byte orders and split input");
}

static void iff_chunks()
{
  const char data[] = "SDJVAT&TFORM\0\0\0\x1a" "DJVUTEST\0\0\0\1x\0NEXT\0\0\0\4" "done";
  GP<IFFByteStream> iff = IFFByteStream::create(ByteStream::create(data, sizeof(data)-1));
  GUTF8String id;
  int start = -1, size = -1;
  check(iff->get_chunk(id, &start, &size) == 26 && id == "FORM:DJVU" &&
        iff->has_magic_att && iff->has_magic_sdjv && start == 0 && size == 42, "IFF magic and form");
  check(iff->get_chunk(id, &start, &size) == 1 && id == "TEST" &&
        start == 20 && size == 10, "Odd IFF payload");
  iff->seek_close_chunk();
  check(iff->get_chunk(id, &start, &size) == 4 && id == "NEXT" &&
        start == 30 && size == 12 && iff->get_bytestream()->read32() == 0x646f6e65, "IFF padding");
  iff->close_chunk();
  check(!iff->get_chunk(id), "IFF form end");
  iff->close_chunk();
  check(!iff->get_chunk(id), "IFF file end");
  puts("PASS IFF composite boundaries, magic, deferred seek and padding");
}

static void compare_chunks()
{
  // Exercise a payload spanning the comparison buffer and a short final read.
  char bytes[8+4099] = {'T','E','S','T', 0,0,16,3};
  const auto stream = [&]() {
    return IFFByteStream::create(ByteStream::create(bytes, sizeof(bytes)));
  };
  GP<IFFByteStream> original = stream();
  check(original->compare(*original) && !original->tell(), "IFF self comparison");
  check(original->compare(*stream()), "IFF complete payload");
  original = stream();
  bytes[sizeof(bytes)-1] = 'x';
  check(!original->compare(*stream()), "IFF differing tail");
  original = stream();
  bytes[0] = 'B';
  check(!original->compare(*stream()), "IFF differing ID");
  original = stream();
  bytes[7] = 2;
  check(!original->compare(*stream()), "IFF differing size");
  puts("PASS IFF identity, header and payload comparisons");
}

static void native_exceptions()
{
  bool caught = false;
  try
    {
      G_TRY
        { G_THROW("native exception"); }
      G_CATCH(ex)
        check(!strcmp(ex.get_cause(), "native exception"), "Exception cause");
        G_RETHROW;
      G_ENDCATCH
    }
  catch (const GException &ex)
    {
      caught = !strcmp(ex.get_cause(), "native exception");
    }
  check(caught, "G_RETHROW to C++ catch");
  puts("PASS native C++ exceptions and legacy handlers");
}

static void stream_factories()
{
  char data[] = "abcdef";
  GP<ByteStream> copy = ByteStream::create(data, 6);
  GP<ByteStream> view = ByteStream::create_static(data, 6);
  data[0] = 'z';
  check(copy->read8() == 'a' && view->read8() == 'z', "Copied and borrowed input");
  const TArray<char> snapshot = copy->get_data();
  check(snapshot.size() == 6 && !memcmp((const char *)snapshot, "abcdef", 6) &&
        copy->tell() == 1, "Snapshot must preserve stream position");
  GP<ByteStream> out = ByteStream::create();
  check(!out->get_data().size() && out->copy(*view, 2) == 2 && out->copy(*view) == 3,
        "Empty snapshot and bounded copy");
  out->seek(0);
  check(out->getAsUTF8() == "bcdef", "Read copied bytes as UTF-8");
  out->seek(0);
  check(out->getAsNative() == "bcdef", "Read copied bytes in native encoding");

  GP<ByteStream> raw = ByteStream::create();
  raw->cp = ByteStream::RAW;
  raw->writestring(GUTF8String("raw"));
  raw->writestring(GNativeString(" bytes"));
  raw->seek(0);
  check(raw->cp == ByteStream::RAW && raw->getAsUTF8() == "raw bytes", "Raw string output");
  GP<ByteStream> utf = ByteStream::create(), native = ByteStream::create();
  utf->writestring(GUTF8String("left"));
  utf->writestring(GNativeString("right"));
  native->writestring(GNativeString("left"));
  native->writestring(GUTF8String("right"));
  check(utf->cp == ByteStream::UTF8 && native->cp == ByteStream::NATIVE,
        "First write chooses encoding");
  utf->seek(0);
  native->seek(0);
  check(utf->getAsUTF8() == "leftright" && native->getAsNative() == "leftright",
        "Mixed string encodings");
  FILE *file = tmpfile();
  check(file != nullptr, "Stdio fixture");
  {
    GP<ByteStream> writer = ByteStream::create(file, "wb", false);
    check(writer->format("n=%d", 17) == 4, "Formatted output");
    writer->flush();
  }
  rewind(file);
  GP<ByteStream> reader = ByteStream::create(file, "rb", true);
  check(reader->getAsUTF8() == "n=17", "Stdio ownership and readback");
  puts("PASS memory, views, snapshots, encoding and stdio streams");
}

static void count_trigger(void *context)
{
  ++*static_cast<int *>(context);
}

static void trigger_queues()
{
  GP<DataPool> source = DataPool::create();
  GP<DataPool> window = DataPool::create();
  int ready = 0, canceled = 0, full = 0, done = 0;
  window->add_trigger(1, count_trigger, &ready);
  window->add_trigger(-1, count_trigger, &full);
  window->connect(source, 2, 4);
  window->add_trigger(1, 2, count_trigger, &canceled);
  window->add_trigger(-1, count_trigger, &canceled);
  window->del_trigger(count_trigger, &canceled);
  source->add_trigger(-1, count_trigger, &done);
  source->add_data("abc", 3);
  check(!ready && !full, "A forwarded threshold is relative to the window");
  source->add_data("d", 1);
  check(ready == 1 && !full, "Forwarded threshold waits for the last requested byte");
  source->add_data("ef", 2);
  check(ready == 1 && full == 1 && !done && !canceled && window->is_eof(),
        "A bounded window completes before its source");
  int immediate = 0;
  source->add_trigger(2, 4, count_trigger, &immediate);
  check(immediate == 1, "An available range invokes the callback immediately");
  source->set_eof();
  source->set_eof();
  check(done == 1 && ready == 1 && full == 1 && !canceled,
        "Fire each trigger once and remove all registrations with matching data");
}

#if defined(UNIX) && HAVE_PTHREAD
static void waiting_readers()
{
  GP<DataPool> source = DataPool::create();
  std::atomic<int> ready(0);
  char bytes[2] = {};
  auto read = [&](int index) {
    ++ready;
    source->get_data(&bytes[index], index * 3, 1);
  };
  std::thread first(read, 0), second(read, 1);
  while (ready != 2)
    std::this_thread::yield();
  source->add_data("d", 3, 1);
  source->add_data("a", 0, 1);
  first.join();
  second.join();
  check(bytes[0] == 'a' && bytes[1] == 'd', "Wake readers for separate sparse writes");

  bool stopped = false;
  std::thread blocked([&] {
    ++ready;
    G_TRY { source->get_data(bytes, 2, 1); }
    G_CATCH(ex) { stopped = ex.cmp_cause(DataPool::Stop) == 0; }
    G_ENDCATCH;
  });
  while (ready != 3)
    std::this_thread::yield();
  source->stop(true);
  blocked.join();
  check(stopped && source->get_data(bytes, 3, 1) == 1 && bytes[0] == 'd',
        "Cancel a missing byte without interrupting available reads");
}
#endif

static void file_windows()
{
#ifdef UNIX
  char path[] = "pool-window-XXXXXX";
  const int fd = mkstemp(path);
  check(fd >= 0, "Create file window fixture");
  const bool written = write(fd, "0123456789", 10) == 10;
  close(fd);
  const GURL::Filename::UTF8 file(path);
  check(written, "Write file window fixture");
  auto slice = DataPool::create(file, 3, 4);
  auto tail = DataPool::create(file, 8, 7);
  auto empty = DataPool::create(file, 2, 0);
  auto nested = DataPool::create(slice, 1, 2);
  auto none = DataPool::create(slice, 1, 0);
  char bytes[10];
  const bool ready = slice->get_size() == 4 && slice->has_data(0, 4) &&
                     !slice->has_data(1, 4) && nested->get_size() == 2;
  const bool at_end = empty->get_data(bytes, 0, 1) == 0;
  const bool bounded = DataPool::create(nested, 0, 10)->get_size() == 2 && !nested->has_data(0, 3) &&
                       none->get_size() == 0 && !none->has_data(0, 1) &&
                       none->get_data(bytes, 0, 1) == 0;
  DataPool::load_file(file);
  check(!file.deletefile(), "Remove detached file");
  check(ready, "File window availability uses relative offsets");
  check(bounded, "Nested windows honor empty and explicit bounds");
  check(at_end && !empty->get_size(), "Empty file window stays empty");
  check(!slice->is_connected() && slice->get_data(bytes, 0, 10) == 4 &&
        !memcmp(bytes, "3456", 4), "Detach only the selected file window");
  check(nested->get_data(bytes, 0, 10) == 2 && !memcmp(bytes, "45", 2),
        "Nested file window survives detachment");
  check(tail->get_data(bytes, 0, 10) == 2 && !memcmp(bytes, "89", 2),
        "Clip detached file window at EOF");
#endif
}

static void descriptors()
{
#ifdef UNIX
  FILE *file = tmpfile();
  check(file && fwrite("abcd", 1, 4, file) == 4 && !fflush(file), "Descriptor fixture");
  rewind(file);
  const int fd = fileno(file);
  {
    GP<ByteStream> input = ByteStream::create(fd, "rb", false);
    check(input->read32() == 0x61626364, "Read descriptor");
  }
  check(!fseek(file, 0, SEEK_SET) && fgetc(file) == 'a', "Borrowed descriptor closed");
  fclose(file);
  int ends[2];
  check(!pipe(ends), "Pipe creation");
  {
    GP<ByteStream> output = ByteStream::create(ends[1], "wb", true);
    output->writall("pipe", 4);
  }
  check(fcntl(ends[1], F_GETFD) == -1 && errno == EBADF, "Owned output still open");
  {
    GP<ByteStream> input = ByteStream::create(ends[0], "rb", true);
    check(input->read32() == 0x70697065, "Pipe fallback");
  }
  check(fcntl(ends[0], F_GETFD) == -1 && errno == EBADF, "Owned input still open");
  puts("PASS descriptor ownership and pipe fallback");
#endif
}

static void directory(bool legacy, bool bundled, bool bom)
{
  GP<ByteStream> stream = ByteStream::create();
  stream->write8((bundled ? 128 : 0) | (legacy ? 0 : 1));
  stream->write16(2);
  if (bundled)
    for (int i = 0; i < 2; ++i)
      {
        stream->write32(100 + i * 50);
        if (legacy)
          stream->write24(30 + i);
      }
  {
    GP<ByteStream> body = BSByteStream::create(stream, 10);
    if (!legacy)
      {
        body->write24(30);
        body->write24(31);
      }
    body->write8(0);
    body->write8(legacy ? 7 : 0xc1);
    const char names[] = "dict\0page\0leaf.djvu";
    body->writall(names, sizeof(names));
    if (bom)
      body->writall("\357\273\277", 3);
    body->writall("Title", sizeof("Title"));
  }
  stream->seek(0);
  GP<DjVmDir> dir = DjVmDir::create();
  dir->decode(stream);
  GP<DjVmDir::File> page = dir->page_to_file(0);
  check(page && page->is_page() && page->get_page_num() == 0 &&
        dir->name_to_file("leaf.djvu") == page && dir->id_to_file("page") == page &&
        page->get_title() == "Title" && dir->id_to_file("dict")->is_include(),
        "Directory flags and indexes");
  check(page->offset == (bundled ? 150 : 0) && page->size == (legacy && !bundled ? 0 : 31),
        "Directory offsets and sizes");
}

// Feed raw DIRM strings so that legacy missing terminators and padding
// are independent of what the current writer happens to produce.
static GP<ByteStream> directory_strings(const std::string &names)
{
  GP<ByteStream> stream = ByteStream::create();
  stream->write8(1);
  stream->write16(2);
  {
    GP<ByteStream> body = BSByteStream::create(stream, 10);
    body->write24(7);
    body->write24(23);
    body->write8(0);
    body->write8(0xc1);
    body->writall(names.data(), names.size());
  }
  stream->seek(0);
  return stream;
}

static void directory_boundaries()
{
  const auto dir = DjVmDir::create();
  for (int length : {4094, 4095, 4096, 4097, 10313})
    {
      std::string id(length, 'd');
      std::string names = id + '\0' + "page" + '\0' + "p.djvu" + '\0';
      std::string title(12773, 't');
      names += "\357\273\277" + title;
      if (length % 2)
        names += '\0' + std::string(12003, 'p');
      dir->decode(directory_strings(names));
      auto page = dir->id_to_file("page");
      check(dir->id_to_file(id.c_str()) && page && page == dir->page_to_file(0) &&
            page == dir->name_to_file("p.djvu") && page->get_title() == title.c_str() &&
            page->size == 23, "DIRM boundary, long final field and padding");
    }
  dir->decode(directory_strings(std::string("dict\0page", 9)));
  auto page = dir->page_to_file(0);
  check(page && page->get_title() == "page" && page->get_save_name() == "page",
        "DIRM tolerates omitted final optional strings");

  bool missing = false;
  try { dir->decode(directory_strings(std::string("dict\0", 5))); }
  catch (const GException &error) { missing = !strcmp(error.get_cause(), ByteStream::EndOfFile); }
  check(missing, "DIRM still requires the next component ID");
  check(!dir->get_files_num() && !dir->get_pages_num(), "No partial DIRM after missing ID");
  bool duplicate = false;
  try { dir->decode(directory_strings(std::string("dict\0page\0dict\0Title", 20))); }
  catch (const GException &error) { duplicate = strstr(error.get_cause(), "DjVmDir.dupl_name"); }
  check(duplicate && !dir->get_files_num() && !dir->get_pages_num() &&
        !dir->name_to_file("dict") && !dir->id_to_file("page"),
        "Discard partial page and name indexes after a duplicate");
  dir->decode(directory_strings(std::string("dict\0page\0file\0Title", 20)));
  check(dir->get_files_num() == 2 && dir->page_to_file(0) == dir->name_to_file("file"),
        "Retry the same directory after a failed decode");
}

static void page_positions()
{
  using File = DjVmDir::File;
  auto dir = DjVmDir::create();
  auto a = File::create("a", "", "Title", File::PAGE);
  auto b = File::create("b", "", "Title", File::PAGE);
  dir->insert_file(a);
  dir->insert_file(b);
  int page = -1;
  check(dir->get_page_pos(1) == 1 && dir->pos_to_file(1, &page) == b && page == 1 &&
        dir->get_page_pos(2) == -1 && !dir->pos_to_file(2, &page) && page == 1,
        "Page-only directory positions and out-of-range lookup");
  auto extra = File::create("dict", "", "Title", File::INCLUDE);
  dir->insert_file(extra, 0);
  check(dir->get_page_pos(1) == 2 && dir->pos_to_file(2, &page) == b && page == 1 &&
        dir->title_to_file("Title") == a, "First page wins, even after a matching dictionary");
  dir->delete_file("dict");
  // The same record may have a different position in another document.
  auto other = DjVmDir::create();
  other->insert_file(b);
  other->insert_file(a);
  check(a->get_page_num() == 1, "Shared page number was overwritten");
  dir->delete_file("a");
  check(dir->title_to_file("Title") == b && dir->get_page_pos(0) == 0,
        "Indexed lookup after reverting to page-only order");
}

static void directory_index_edits()
{
  using File = DjVmDir::File;
  const auto dir = DjVmDir::create();
  check(dir->is_bundled() && !dir->is_indirect(), "Empty directory defaults to bundled");

  // A name can equal another component's ID. Each lookup must use its own index.
  const auto dict = File::create("a", "b", "dictionary", File::INCLUDE);
  const auto page = File::create("b", "a", "original", File::PAGE);
  dir->insert_file(dict);
  dir->insert_file(page);
  check(dir->is_indirect() && dir->id_to_file("a") == dict && dir->name_to_file("a") == page,
        "DIRM independent ID and name keys");
  dir->set_file_title("b", "updated");
  dir->set_file_name("b", "new");
  check(dir->title_to_file("updated") == page && !dir->name_to_file("a") &&
        dir->name_to_file("new") == page, "Rename and retitle by ID");
  bool missing = false;
  try { dir->set_file_title("new", "wrong"); }
  catch (const GException &error) { missing = strstr(error.get_cause(), "DjVmDir.no_info"); }
  check(missing && page->get_title() == "updated", "A save name is not a load ID");

  page->offset = 64;
  bool mixed = false;
  try { dir->encode(ByteStream::create()); }
  catch (const GException &error) { mixed = strstr(error.get_cause(), "DjVmDir.bad_dir"); }
  check(mixed && dir->is_indirect(), "Encoding validates offsets beyond the first component");
  dir->delete_file("a");
  check(dir->is_bundled() && !dir->name_to_file("b") && dir->id_to_file("b") == page &&
        dir->get_page_pos(0) == 0, "Remove an include while retaining its namesake page");
  dir->delete_file("new");
  check(dir->get_files_num() == 1, "Removal requires the load ID");
  dir->delete_file("b");
  check(!dir->get_files_num() && !dir->get_pages_num() && !dir->name_to_file("new"),
        "Empty indexes after removing the last page");
}

static void directory_insertion()
{
  typedef DjVmDir::File File;
  GP<DjVmDir> dir = DjVmDir::create();
  for (int i = 0; i < 128; ++i)
    {
      const GUTF8String id(i);
      GP<File> file = File::create(id, id, id, i % 2 ? File::PAGE : File::INCLUDE);
      check(dir->insert_file(file, i % 3 ? -1 : i) == i, "Append position");
      check(dir->pos_to_file(i) == file && dir->id_to_file(id) == file &&
            dir->name_to_file(id) == file, "Append component indexes");
      if (i % 2)
        check(dir->page_to_file(i / 2) == file && file->get_page_num() == i / 2,
              "Append page index");
    }

  // An explicit position beyond the end is returned unchanged.
  GP<File> last = File::create("last", "tail", "", File::PAGE);
  check(dir->insert_file(last, 999) == 999 && dir->pos_to_file(128) == last &&
        last->get_page_num() == 64, "Append beyond end");
  GP<File> middle = File::create("middle", "insert", "", File::PAGE);
  check(dir->insert_file(middle, 3) == 3 && dir->get_page_pos(1) == 3 &&
        dir->page_to_file(1) == middle && last->get_page_num() == 65,
        "Interior insertion between include and page");
  dir->delete_file("middle");
  dir->delete_file("last");
  check(dir->insert_file(last) == 128 && dir->get_pages_num() == 65 &&
        dir->page_to_file(64) == last, "Append after deletion");

  GP<ByteStream> encoded = ByteStream::create();
  dir->encode(encoded);
  encoded->seek(0);
  dir->decode(encoded);
  check(dir->get_files_num() == 129 && dir->get_pages_num() == 65 &&
        dir->page_to_file(64) == dir->id_to_file("tail") &&
        dir->page_to_file(63)->get_load_name() == "127", "Rebuild directory indexes");
}

static DjVuTXT::Zone *child(DjVuTXT::Zone &parent, DjVuTXT::ZoneType type, const GRect &rect)
{
  DjVuTXT::Zone *zone = parent.append_child();
  zone->ztype = type;
  zone->rect = rect;
  return zone;
}

static void selection(bool paragraphs)
{
  GP<DjVuTXT> page = DjVuTXT::create();
  DjVuTXT::Zone *root = &page->page_zone;
  root->ztype = DjVuTXT::PAGE;
  if (paragraphs)
    {
      DjVuTXT::Zone *other = child(*root, DjVuTXT::PARAGRAPH, GRect(0, 0, 200, 200));
      child(*other, DjVuTXT::LINE, GRect(0, 0, 100, 10));
      root = child(*root, DjVuTXT::PARAGRAPH, GRect(0, 0, 100, 50));
    }
  for (int row = 0; row < 3; ++row)
    {
      DjVuTXT::Zone *line = child(*root, DjVuTXT::LINE, GRect(0, row * 20, 100, 10));
      for (int col = 0; col < 3; ++col)
        child(*line, DjVuTXT::WORD, GRect(col * 40, row * 20, 20, 10))->text_start = row * 3 + col;
    }
  GUTF8String text;
  GList<DjVuTXT::Zone *> words = page->find_text_in_rect(GRect(42, 0, 15, 50), text);
  // The final line is returned from the last intersecting word backwards.
  const int expected[] = {1, 2, 3, 4, 5, 7, 6};
  check(words.size() == 7, "Multi-line selection count");
  int i = 0;
  for (GPosition pos = words; pos; ++pos)
    check(words[pos]->text_start == expected[i++], "Selected word order");
  words = page->find_text_in_rect(GRect(42, 20, 15, 6), text);
  check(words.size() == 1 && words[words]->text_start == 4, "Single-line selection");
  check(page->find_text_in_rect(GRect(42, 20, 15, 5), text).isempty(), "Half-line threshold");
}

int main(int argc, char **argv)
{
  G_TRY
    {
      if (argc == 2)
        profile(argv[1]);
      else
        {
          component_names();
          url_arguments();
          local_paths();
          unicode();
          iff_chunks();
          compare_chunks();
          native_exceptions();
          stream_factories();
          trigger_queues();
#if defined(UNIX) && HAVE_PTHREAD
          waiting_readers();
#endif
          file_windows();
          descriptors();
          for (int format = 0; format < 4; ++format)
            {
              directory(format & 1, format & 2, false);
              directory(format & 1, format & 2, true);
            }
          puts("PASS DIRM versions 0 and 1, bundled and indirect, plain and BOM titles");
          directory_boundaries();
          directory_index_edits();
          directory_insertion();
          page_positions();
          selection(false);
          selection(true);
          puts("PASS single and multi-line OCR with and without paragraphs");
        }
    }
  G_CATCH(ex)
    {
      ex.perror();
      return 1;
    }
  G_ENDCATCH;
  return 0;
}

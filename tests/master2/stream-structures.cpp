// SPDX-License-Identifier: GPL-2.0-or-later
// Check the C++ stream, directory, locale and selection APIs without external codecs.
#include "config.h"
#include "BSByteStream.h"
#include "DjVmDir.h"
#include "DjVuMessage.h"
#include "DjVuText.h"
#include "GURL.h"
#include "IFFByteStream.h"
#include <stdio.h>
#include <string.h>
#ifdef UNIX
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#endif

static void check(bool result, const char *why)
{
  if (!result)
    G_THROW(why);
}

static void profile(const char *expected)
{
  GList<GURL> paths = DjVuMessage::GetProfilePaths();
  GPosition first = paths;
  check(first && paths[first] == GURL::Filename::UTF8(expected), "Message catalog priority");
  GList<GURL> cached = DjVuMessage::GetProfilePaths();
  check(cached.size() == paths.size() && cached[cached] == paths[first], "Cached catalog path");
  puts("PASS profile directory and locale precedence");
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

static void directory(bool legacy, bool bundled)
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
    const char names[] = "dict\0page\0leaf.djvu\0Title";
    body->writall(names, sizeof(names));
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
          unicode();
          iff_chunks();
          compare_chunks();
          native_exceptions();
          descriptors();
          for (int format = 0; format < 4; ++format)
            directory(format & 1, format & 2);
          puts("PASS DIRM versions 0 and 1, bundled and indirect");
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

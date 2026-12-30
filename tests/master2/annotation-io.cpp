// SPDX-License-Identifier: GPL-2.0-or-later
// Check the public annotation and hidden-text APIs on mixed page chunks.
#include "config.h"
#include "BSByteStream.h"
#include "DjVuAnno.h"
#include "DjVuText.h"
#include "IFFByteStream.h"
#include <cstdio>
#include <cstring>

namespace {
void check(bool ok, const char *why)
{
  if (!ok)
    G_THROW(why);
}

void chunk(IFFByteStream &iff, const char *id, const char *data)
{
  iff.put_chunk(id);
  {
    GP<ByteStream> out = iff.get_bytestream();
    if (id[3] == 'z')
      out = BSByteStream::create(out, 50);
    if (!std::strncmp(id, "TXT", 3))
      out->write24(std::strlen(data));
    out->writall(data, std::strlen(data));
  }
  iff.close_chunk();
}

void expect_id(const GP<ByteStream> &stream, const char *id)
{
  stream->seek(0);
  GP<IFFByteStream> iff = IFFByteStream::create(stream);
  GUTF8String name;
  check(iff->get_chunk(name) && name == id, "unexpected output chunk");
  iff->close_chunk();
  check(!iff->get_chunk(name), "extra output chunk");
  stream->seek(0);
}

void mixed_page(bool compressed_first)
{
  const GP<ByteStream> page = ByteStream::create();
  {
    GP<IFFByteStream> iff = IFFByteStream::create(page);
    chunk(*iff, compressed_first ? "ANTz" : "ANTa", "(mode bw)(zoom width)");
    chunk(*iff, "JUNK", "odd");
    chunk(*iff, compressed_first ? "TXTz" : "TXTa", "page text");
    chunk(*iff, compressed_first ? "ANTa" : "ANTz",
          "(zoom page)(metadata (Title \"a\\042b\"))");
  }
  page->seek(0);
  GP<DjVuAnno> anno = DjVuAnno::create();
  anno->decode(page);
  check(anno->ant && anno->ant->mode == DjVuANT::MODE_BW &&
        anno->ant->zoom == DjVuANT::ZOOM_PAGE, "annotation merge order");
  check(anno->ant->metadata["Title"] == "a\"b", "nested metadata escape");
  GP<ByteStream> encoded = ByteStream::create();
  anno->encode(encoded);
  expect_id(encoded, "ANTz");
  GP<DjVuAnno> copy = DjVuAnno::create();
  copy->decode(encoded);
  check(copy->ant && copy->ant->encode_raw() == anno->ant->encode_raw(),
        "annotation round trip");

  page->seek(0);
  GP<DjVuText> text = DjVuText::create();
  text->decode(page);
  check(text->txt && text->txt->textUTF8 == "page text", "reading text");
  encoded = ByteStream::create();
  text->encode(encoded);
  expect_id(encoded, "TXTz");
  GP<DjVuText> decoded = DjVuText::create();
  decoded->decode(encoded);
  check(decoded->txt && decoded->txt->textUTF8 == text->txt->textUTF8,
        "text round trip");
}

void annotation_syntax()
{
  // Legacy files sometimes omit the final closing parenthesis.
  GP<ByteStream> input = ByteStream::create();
  chunk(*IFFByteStream::create(input), "ANTa", "(mode bw)(zoom width ");
  input->seek(0);
  GP<DjVuAnno> anno = DjVuAnno::create();
  anno->decode(input);
  check(anno->ant && anno->ant->zoom == DjVuANT::ZOOM_WIDTH,
        "unfinished annotation list");

  const struct { const char *expression; const char *error; } cases[] = {
    {"(metadata ( Title))", "DjVuAnno.paren"},
    {"(metadata ())", "DjVuAnno.no_paren"},
    {"(metadata (17))", "DjVuAnno.no_number"},
    {"(metadata (\"Title\"))", "DjVuAnno.no_string"}
  };
  for (const auto &test : cases)
    {
      input = ByteStream::create();
      chunk(*IFFByteStream::create(input), "ANTa", test.expression);
      input->seek(0);
      bool rejected = false;
      G_TRY {
        DjVuAnno::create()->decode(input);
      } G_CATCH(ex) {
        rejected = std::strstr(ex.get_cause(), test.error) &&
                   std::strstr(ex.get_cause(), "metadata");
      } G_ENDCATCH;
      check(rejected, test.error);
    }
}

struct CountingStream : ByteStream::Wrapper
{
  explicit CountingStream(int &count) : Wrapper(ByteStream::create()), calls(count) {}
  long tell() const override
  {
    ++calls;
    return Wrapper::tell();
  }
  int &calls;
};

void empty_page()
{
  int calls = 0;
  GP<ByteStream> stream = new CountingStream(calls);
  DjVuText::create()->encode(stream);
  check(calls == 0, "Empty text must not access the stream");
  DjVuAnno::create()->encode(stream);
  check(calls == 1 && stream->tell() == 0, "Empty annotation probes without writing");
}

void duplicate_text(bool compressed_first)
{
  GP<ByteStream> page = ByteStream::create();
  {
    GP<IFFByteStream> iff = IFFByteStream::create(page);
    chunk(*iff, compressed_first ? "TXTz" : "TXTa", "first");
    chunk(*iff, compressed_first ? "TXTa" : "TXTz", "second");
  }
  page->seek(0);
  GP<DjVuText> text = DjVuText::create();
  bool rejected = false;
  G_TRY {
    text->decode(page);
  } G_CATCH(ex) {
    rejected = std::strstr(ex.get_cause(), "DjVuText.dupl_text") != 0;
  } G_ENDCATCH;
  check(rejected && text->txt && text->txt->textUTF8 == "first",
        "duplicate text handling");
}
}

int main()
{
  G_TRY {
    empty_page();
    annotation_syntax();
    mixed_page(false);
    mixed_page(true);
    duplicate_text(false);
    duplicate_text(true);
  } G_CATCH(ex) {
    std::fprintf(stderr, "%s\n", ex.get_cause());
    return 1;
  } G_ENDCATCH;
  std::puts("PASS mixed annotation and text chunks, nested lists and duplicate text");
  return 0;
}

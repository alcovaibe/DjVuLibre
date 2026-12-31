// SPDX-License-Identifier: GPL-2.0-or-later
// Check the public annotation and hidden-text APIs on mixed page chunks.
#include "config.h"
#include "BSByteStream.h"
#include "DjVuAnno.h"
#include "DjVuText.h"
#include "GMapAreas.h"
#include "IFFByteStream.h"
#include "ddjvuapi.h"
#include "miniexp.h"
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

void annotation_copy()
{
  GP<DjVuANT> source = DjVuANT::create();
  source->metadata["Title"] = "One \"page\"";
  source->xmpmetadata = "<title>Two</title>";
  source->mode = DjVuANT::MODE_BW;
  for (int i = 0; i != 2; ++i)
    {
      GP<GMapArea> area(GMapRect::create(GRect(i + 1, 2, 10, 20)));
      area->url = i ? "#2" : "#1";
      source->map_areas.append(area);
    }
  GP<DjVuANT> copy = source->copy();
  const GUTF8String raw = copy->encode_raw();
  source->map_areas[source->map_areas.firstpos()]->url = "#changed";
  source->metadata["Title"] = "Changed";
  check(copy->encode_raw() == raw && source->encode_raw() != raw,
        "independent hyperlinks and metadata");
  GP<ByteStream> bytes = ByteStream::create((const char *)raw, raw.length());
  GP<DjVuANT> result = DjVuANT::create();
  result->decode(*bytes);
  const auto &areas = result->map_areas;
  check(result->mode == DjVuANT::MODE_BW && areas.size() == 2 &&
        areas[areas.firstpos()]->url == "#1" && areas[areas.lastpos()]->url == "#2" &&
        result->metadata["Title"] == "One \"page\"" &&
        result->xmpmetadata == "<title>Two</title>", "annotation record order and quoting");
}

void polygon_coordinates()
{
  const int x[] = {-4, 0, 5, 5, -4};
  const int y[] = {2, 2, 2, 6, 6};
  GP<GMapPoly> poly = GMapPoly::create(x, y, 5);
  check(poly->get_points_num() == 4 && poly->get_sides_num() == 4 &&
        poly->get_xmin() == -4 && poly->get_xmax() == 6 &&
        poly->get_ymin() == 2 && poly->get_ymax() == 7, "Polygon collinear point and bounds");
  GP<GMapArea> copy = poly->get_copy();
  poly->move(7, -3);
  poly->resize(20, 10);
  check(poly->get_x(0) == 3 && poly->get_y(0) == -1 &&
        poly->get_x(2) == 21 && poly->get_y(2) == 7, "Resize translated polygon");
  poly->transform(GRect(10, 20, 38, 27));
  check(poly->get_x(0) == 10 && poly->get_y(0) == 20 &&
        poly->get_x(2) == 46 && poly->get_y(2) == 44, "Independent polygon axes");
  poly->move_vertex(2, 48, 47);
  check(poly->get_xmax() == 49 && poly->get_ymax() == 48 &&
        copy->get_xmin() == -4 && copy->get_ymin() == 2 &&
        copy->get_xmax() == 6 && copy->get_ymax() == 7, "Independent polygon copy");
}

void wide_annotation(const char *id)
{
  GP<ByteStream> page = ByteStream::create();
  {
    GP<IFFByteStream> iff = IFFByteStream::create(page);
    iff->put_chunk(id);
    {
      GP<ByteStream> out = iff->get_bytestream();
      if (id[3] == 'z') out = BSByteStream::create(out, 50);
      out->write16(0xfeff);
      const char prefix[] = "(metadata (Title \"";
      for (unsigned int i = 0; i < sizeof(prefix)-1; ++i) out->write16(prefix[i]);
      out->write16(0x042f);
      const char suffix[] = "\\320\\257\\000\\377Z\"))(xmp \"ok\")";
      for (unsigned int i = 0; i < sizeof(suffix)-1; ++i) out->write16(suffix[i]);
    }
    iff->close_chunk();
  }
  page->seek(0);
  minivar_t data = ddjvu_get_anno_from_ByteStream(page);
  const char *title = ddjvu_anno_get_metadata(data, miniexp_symbol("Title"));
  const char *xmp = ddjvu_anno_get_xmp(data);
  check(title && !std::strcmp(title, "\xd0\xaf\xd0\xaf\xef\xbf\xbd\xef\xbf\xbdZ") &&
        xmp && !std::strcmp(xmp, "ok"), "C API wide annotations and byte escapes");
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

void text_selection(bool vertical)
{
  GP<DjVuTXT> page = DjVuTXT::create();
  page->textUTF8 = "word";
  DjVuTXT::Zone &root = page->page_zone;
  root.rect = GRect(0,0,100,100);
  root.text_length = 4;
  DjVuTXT::Zone *line = root.append_child();
  line->ztype = DjVuTXT::LINE;
  line->rect = vertical ? GRect(20,0,20,90) : GRect(0,20,90,20);
  line->text_length = 4;
  DjVuTXT::Zone *word = line->append_child();
  word->ztype = DjVuTXT::WORD;
  word->rect = GRect(23,25,10,9);
  word->text_length = 4;

  GList<DjVuTXT::Zone *> words;
  words.append(word);
  page->get_zones(DjVuTXT::WORD, &root, words);
  check(words.size() == 1 && words[words] == word, "preselected word must not be repeated");
  GList<DjVuTXT::Zone *> partial;
  root.find_zones(partial, 1, 3);
  check(partial.size() == 1 && partial[partial] == word, "range partly inside a word");
  GUTF8String text;
  GList<GRect> boxes = page->find_text_with_rect(word->rect, text, -1);
  check(text == "word" && boxes.size() == 1 && boxes[boxes] == word->rect,
        "unexpanded selection uses word bounds");
  boxes = page->find_text_with_rect(word->rect, text, 2);
  const GRect padded = vertical ? GRect(18,23,24,13) : GRect(21,18,14,24);
  check(boxes.size() == 1 && boxes[boxes] == padded, "expanded selection follows the line");
  check(page->find_text_with_rect(GRect(95,95,3,3), text, 0).isempty() && !text.length(),
        "selection outside text resets the result");
}

void selection_order()
{
  GP<DjVuTXT> page = DjVuTXT::create();
  page->textUTF8 = "abcdef";
  auto &root = page->page_zone;
  root.rect = GRect(0,0,80,60);
  root.text_length = 6;
  auto para = root.append_child();
  para->ztype = DjVuTXT::PARAGRAPH;
  para->rect = GRect(0,0,60,30);
  para->text_length = 6;
  DjVuTXT::Zone *words[6];
  for (int row = 0; row < 2; ++row)
    {
      auto line = para->append_child();
      const int y = 20 - 20 * row;
      line->ztype = DjVuTXT::LINE;
      line->rect = GRect(0,y,60,10);
      line->text_start = 3 * row;
      line->text_length = 3;
      for (int col = 0; col < 3; ++col)
        {
          const int index = 3 * row + col;
          auto word = words[index] = line->append_child();
          word->ztype = DjVuTXT::WORD;
          word->rect = GRect(20 * col,y,10,10);
          word->text_start = index;
          word->text_length = 1;
        }
    }

  GList<DjVuTXT::Zone *> list;
  list.append(words[4]);
  list.append(words[1]);
  list.append(words[4]);
  page->get_zones(DjVuTXT::WORD, &root, list);
  const int order[] = {4,1,4,0,2,3,5};
  check(list.size() == 7, "keep existing duplicates and skip preselected words");
  int i = 0;
  for (GPosition pos = list; pos; ++pos)
    check(list[pos] == words[order[i++]], "append new words in document order");

  GUTF8String text;
  const GRect middle(22,0,4,30);
  const auto boxes = page->find_text_with_rect(middle, text, -1);
  check(text == "bcde" && boxes.size() == 4, "continuous range across two lines");
  i = 1;
  for (GPosition pos = boxes; pos; ++pos)
    check(boxes[pos] == words[i++]->rect, "word bounds in text order");

  // An empty paragraph with identical coverage must lose the tie.
  auto second = root.append_child();
  second->ztype = DjVuTXT::PARAGRAPH;
  second->rect = para->rect;
  const auto selected = page->find_text_in_rect(middle, text);
  const int edge_order[] = {1,2,4,3};
  check(text == "bcde" && selected.size() == 4, "first paragraph wins a tie");
  i = 0;
  for (GPosition pos = selected; pos; ++pos)
    check(selected[pos] == words[edge_order[i++]], "last line prefix runs backwards");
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
    polygon_coordinates();
    annotation_copy();
    wide_annotation("ANTa");
    wide_annotation("ANTz");
    mixed_page(false);
    mixed_page(true);
    text_selection(false);
    text_selection(true);
    selection_order();
    duplicate_text(false);
    duplicate_text(true);
  } G_CATCH(ex) {
    std::fprintf(stderr, "%s\n", ex.get_cause());
    return 1;
  } G_ENDCATCH;
  std::puts("PASS mixed annotation and text chunks, nested lists and duplicate text");
  return 0;
}

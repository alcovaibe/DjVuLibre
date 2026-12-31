// SPDX-License-Identifier: GPL-2.0-or-later
// Text and annotation conventions shared by the library and command line tools.
#include "config.h"
#include "BSByteStream.h"
#include "ByteStream.h"
#include "DjVuAnno.h"
#include "DjVuDocument.h"
#include "DjVuImage.h"
#include "DjVuInfo.h"
#include "DjVuText.h"
#include "DjVuToPS.h"
#include "IFFByteStream.h"
#include "DjVuMessageLite.h"
#include "GMapAreas.h"
#include "XMLTags.h"
#include "miniexp.h"
#include <climits>
#include <cstdio>
#include <cstring>
#include <string>

namespace {
void check(bool ok, const char *why)
{
  if (!ok)
    G_THROW(why);
}

void string_ranges()
{
  const GUTF8String word("abcdef");
  check(word.substr(-3, -1) == "def" && word.substr(-8, 2) == "ab" &&
        word.substr(2, -2) == "cdef" && word.substr(3, 10) == "def",
        "relative substring bounds");
  check(!GStringRep::UTF8::create("abcdef", 3, -5) && !word.substr(9, 2).length() &&
        !word.substr(0, 0).length(), "empty substring ranges");
  GP<GStringRep> range = GStringRep::UTF8::create("abcdef", 2, -2);
  check(range && range->cmp("cde") == 0, "relative end in the byte-string factory");
  const char bytes[] = {'a', 'b', 'c'};
  check(GUTF8String(bytes, sizeof(bytes)) == "abc", "bounded byte string");
}

void unicode()
{
  // Legacy input also accepts five- and six-byte sequences. A partial
  // character must remain available when the next block arrives.
  const unsigned char bytes[] = {
    'A', 0xc3, 0xa9, 0xe2, 0x82, 0xac, 0xf0, 0x9f, 0x98, 0x80,
    0xf8, 0x88, 0x80, 0x80, 0x80, 0xfc, 0x84, 0x80, 0x80, 0x80, 0x80
  };
  const uint32_t expected[] = {'A', 0xe9, 0x20ac, 0x1f600, 0x200000, 0x4000000};
  const unsigned char *p = bytes;
  for (int n = 1; n <= 6; ++n)
    {
      const unsigned char *start = p;
      for (int k = 0; k < n; ++k)
        check(!GStringRep::UTF8toUCS4(p, start + k) && p == start, "partial UTF-8");
      check(GStringRep::UTF8toUCS4(p, start + n) == expected[n-1] && p == start + n,
            "UTF-8 character width");
    }
  const unsigned char invalid[] = {0xe2, 0x82, 'A'};
  p = invalid;
  check(GStringRep::UTF8toUCS4(p, invalid + 3) == 0xffffffffu - 0xe2 && p == invalid+1,
        "bad continuation consumes the lead byte only");
  const uint16_t wide[] = {'A', 0x20ac};
  check(GUTF8String::create(wide, sizeof(wide), GUTF8String("ucs-2")) == "A\xe2\x82\xac",
        "named UCS-2 encoding");
  const uint32_t words[] = {0xe9, 'B'};
  check(GUTF8String::create(words, sizeof(words), GUTF8String("uCs4")) == "\xc3\xa9" "B",
        "named UCS-4 encoding");
}

// The zone coordinates in the file describe the original bytes, including
// any signature. Replace a same-size placeholder so NULs survive encoding.
GP<ByteStream> ocr_chunk(const char *data, int size, int bom, int unit, bool compressed)
{
  GP<DjVuTXT> page = DjVuTXT::create();
  page->textUTF8 = std::string(size, 'x').c_str();
  DjVuTXT::Zone &root = page->page_zone;
  root.rect = GRect(0, 0, 100, 10);
  root.text_length = size;
  const int bounds[] = {bom, bom + unit, size - unit, size};
  for (int i=0; i<3; ++i)
    {
      DjVuTXT::Zone *word = root.append_child();
      word->ztype = DjVuTXT::WORD;
      word->rect = GRect(i*20, 0, 10, 10);
      word->text_start = bounds[i];
      word->text_length = bounds[i+1] - bounds[i];
    }
  // An empty, out-of-order annotation shares its start with the second word.
  DjVuTXT::Zone *empty = root.append_child();
  empty->ztype = DjVuTXT::WORD;
  empty->rect = GRect(60, 0, 10, 10);
  empty->text_start = bounds[1];
  GP<ByteStream> body = ByteStream::create();
  page->encode(body);
  body->seek(3);
  body->writall(data, size);
  body->seek(0);
  GP<ByteStream> chunks = ByteStream::create();
  GP<IFFByteStream> iff = IFFByteStream::create(chunks);
  iff->put_chunk(compressed ? "TXTz" : "TXTa");
  {
    GP<ByteStream> out = compressed ? BSByteStream::create(iff->get_bytestream(), 50)
                                    : iff->get_bytestream();
    out->copy(*body);
  }
  iff->close_chunk();
  chunks->seek(0);
  return chunks;
}

void check_ocr(const DjVuTXT &page, const char *middle)
{
  const int width = std::strlen(middle);
  const DjVuTXT::Zone &root = page.page_zone;
  check(page.textUTF8 == GUTF8String("A") + middle + "B" &&
        root.text_start == 0 && root.text_length == width + 2 && root.children.size() == 4,
        "decoded OCR page covers the UTF-8 bytes");
  const int starts[] = {0, 1, 1 + width, 1};
  const int lengths[] = {1, width, 1, 0};
  int i = 0;
  for (GPosition pos=root.children; pos; ++pos, ++i)
    {
      const DjVuTXT::Zone &word = root.children[pos];
      check(word.text_start == starts[i] && word.text_length == lengths[i] &&
            word.get_parent() == &root && word.rect == GRect(i*20, 0, 10, 10),
            "OCR word boundaries, parent and geometry");
    }
  GUTF8String selection;
  page.find_text_with_rect(GRect(22, 2, 4, 4), selection);
  check(selection == middle, "selected OCR text after conversion");
}

template<size_t N>
void ocr_case(const char (&bytes)[N], int bom, int unit, const char *middle)
{
  for (int compressed=0; compressed<2; ++compressed)
    {
      GP<DjVuText> text = DjVuText::create();
      text->decode(ocr_chunk(bytes, N-1, bom, unit, compressed));
      check_ocr(*text->txt, middle);
      GP<ByteStream> utf8 = ByteStream::create();
      text->encode(utf8);
      utf8->seek(0);
      GP<DjVuText> copy = DjVuText::create();
      copy->decode(utf8);
      check_ocr(*copy->txt, middle);
    }
}

void ocr_encodings()
{
  const char *face = "\xf0\x9f\x98\x80";
  ocr_case("A\xf0\x9f\x98\x80" "B", 0, 1, face);
  ocr_case("\xef\xbb\xbf" "A\xf0\x9f\x98\x80" "B", 3, 1, face);
  ocr_case("\xff\xfe" "A\0\x3d\xd8\0\xde" "B\0", 2, 2, face);
  ocr_case("\xfe\xff\0A\xd8\x3d\xde\0\0B", 2, 2, face);
  ocr_case("\xff\xfe\0\0" "A\0\0\0\0\xf6\x01\0B\0\0\0", 4, 4, face);
  ocr_case("\0\0\xfe\xff\0\0\0A\0\x01\xf6\0\0\0\0B", 4, 4, face);
  ocr_case("\0\0\xff\xfe\0\0A\0\x01\0\0\xf6\0\0B\0", 4, 4, face);
  ocr_case("\xfe\xff\0\0\0A\0\0\xf6\0\0\x01\0B\0\0", 4, 4, face);
  const char *replacement = "\xef\xbf\xbd";
  ocr_case("A\xff" "B", 0, 1, replacement);
  ocr_case("A\0B", 0, 1, replacement);
  ocr_case("\xff\xfe" "A\0\0\xd8" "B\0", 2, 2, replacement);
}

template<size_t N>
void plain_ocr(DjVuTXT &page, const char (&bytes)[N], const char *expected)
{
  GP<ByteStream> body = ByteStream::create();
  body->write24(N-1);
  body->writall(bytes, N-1);
  body->seek(0);
  page.decode(body);
  check(page.textUTF8 == expected && !page.has_valid_zones() &&
        page.page_zone.children.isempty(), "unzoned OCR and stale zone removal");
}

void ocr_ranges()
{
  GP<DjVuText> text = DjVuText::create();
  text->decode(ocr_chunk("ABC", 3, 0, 1, false));
  plain_ocr(*text->txt, "\xff\xfe" "A\0B\0", "AB");
  plain_ocr(*text->txt, "A\0B\0", "A\xef\xbf\xbd" "B");
  plain_ocr(*text->txt, "\xef\xbb\xbf" "A\0", "A");
  plain_ocr(*text->txt, "\xef\xbb\xbf", "");
  plain_ocr(*text->txt, "\xfe\xff\0A\0", "A\xef\xbf\xbd");
  plain_ocr(*text->txt, "A\xe2\x82", "A\xef\xbf\xbd");

  // The first word can be represented in the original file but not after
  // replacement triples the byte count in the preceding unzoned gap.
  std::string gap(11000, static_cast<char>(0xff));
  gap += "ABC";
  text = DjVuText::create();
  text->decode(ocr_chunk(gap.data(), gap.size(), 11000, 1, false));
  const GList<DjVuTXT::Zone> &words = text->txt->page_zone.children;
  check(words[words].text_start == 33000, "wide OCR gap after conversion");
  bool rejected = false;
  G_TRY {
    text->txt->encode(ByteStream::create());
  } G_CATCH(ex) {
    rejected = !!std::strstr(ex.get_cause(), "DjVuText.corrupt_text");
  } G_ENDCATCH;
  check(rejected, "refuse to truncate a signed OCR zone offset");
}

int read_char(miniexp_io_t *io)
{
  char *s = static_cast<char *>(io->data[0]);
  if (!*s)
    return EOF;
  io->data[0] = s + 1;
  return static_cast<unsigned char>(*s);
}

int put_back(miniexp_io_t *io, int c)
{
  if (c != EOF)
    io->data[0] = static_cast<char *>(io->data[0]) - 1;
  return c;
}

int write_text(miniexp_io_t *io, const char *s)
{
  static_cast<std::string *>(io->data[1])->append(s);
  return 0;
}

void expressions()
{
  char input[] = "(a |b c| \"\\101\\x42\\n\\u00E9\\uD83D\\uDE00\\0007\\x\\\r\nZ\" . 3)";
  miniexp_io_t io;
  miniexp_io_init(&io);
  std::string out;
  int flags = miniexp_io_print7bits | miniexp_io_u4escape;
  io.p_flags = &flags;
  io.fgetc = read_char;
  io.ungetc = put_back;
  io.fputs = write_text;
  io.data[0] = input;
  io.data[1] = &out;
  minivar_t list = miniexp_read_r(&io);
  miniexp_prin_r(&io, list);
  check(out == "(a |b c| \"AB\\n\\u00E9\\uD83D\\uDE00\\0007xZ\" . 3)",
        "MiniExp escaped string and dotted tail");
  out.clear();
  flags = miniexp_io_print7bits | miniexp_io_u6escape;
  miniexp_pprin_r(&io, list, 10);
  check(out == "(a |b c| \n  \"AB\\n\\U0000E9\\U01F600\\0007xZ\" \n  . 3 )",
        "MiniExp wrapped list and long escapes");
  char tokens[] = "(alpha(12 -3)42abc|x y|\"tail\")";
  io.data[0] = tokens;
  list = miniexp_read_r(&io);
  out.clear();
  miniexp_prin_r(&io, list);
  check(out == "(alpha (12 -3) 42abc |x y| \"tail\")",
        "adjacent MiniExp symbols, numbers and delimiters");
  char truncated[] = "\"unterminated\n123";
  io.data[0] = truncated;
  check(miniexp_read_r(&io) == miniexp_dummy, "unterminated MiniExp string");
  miniexp_t next = miniexp_read_r(&io);
  check(miniexp_numberp(next) && miniexp_to_int(next) == 123,
        "read the expression after a malformed string");
}

void xml_index_access()
{
  const auto root = lt_XMLTags::create("root");
  const auto first = lt_XMLTags::create("item id='a'");
  root->addtag(first);
  const GUTF8String name("item");
  const GPosition position = root->contains(name);
  check(position, "XML position for existing child");
  const auto &children = (*root)[position];
  const auto snapshot = root->get_Tags("item");
  check(&children == &(*root)[name] && &children == &root->get_allTags()[position],
        "XML index by name and position shares the original list");
  root->addtag(lt_XMLTags::create("item id='b'"));
  check(children.size() == 2 && children[children.firstpos()] == first && snapshot.size() == 1,
        "XML borrowed list tracks appends while snapshot stays unchanged");
#if GCONTAINER_BOUNDS_CHECK
  bool rejected = false;
  try { (void)(*root)[GUTF8String("missing")]; }
  catch (const GException &ex) {
    rejected = std::strstr(ex.get_cause(), "GContainer.cannot_add") != nullptr;
  }
  check(rejected && !root->contains("missing"), "XML missing key throws without insertion");
  rejected = false;
  try { (void)(*root)[GPosition()]; }
  catch (const GException &) { rejected = true; }
  check(rejected, "XML invalid child position");
#endif
}

void mixed_xml_content()
{
  const char xml[] = "<p>A<i/>B<b/>C<i/>D</p>";
  GP<lt_XMLTags> root = lt_XMLTags::create(ByteStream::create(xml, sizeof(xml) - 1));
  check(root->get_Tags("i").size() == 2 && root->get_Tags("missing").isempty() &&
        !root->contains("missing"), "named children and missing tag lookup");
  GP<ByteStream> result = ByteStream::create();
  root->write(*result, false);
  result->seek(0);
  check(result->getAsUTF8() == xml, "text stays after its own XML element");
}

// Lookup returns a snapshot, while text belongs to the preceding child
// (or to its parent before the first child).
void mixed_elements()
{
  const char source[] = "<?other a > b?><root>head<!-- > -->line"
    "<item ID='A'>one</item>tail<item id='B'/>end</root>";
  const GP<lt_XMLTags> root = lt_XMLTags::create(ByteStream::create(source, sizeof(source)-1));
  GPList<lt_XMLTags> snapshot = root->get_Tags("item");
  root->addtag(lt_XMLTags::create("item id='A'"));
  root->addraw("more");
  root->addraw(" text");
  GMap<GUTF8String, GP<lt_XMLTags> > entries;
  GPList<lt_XMLTags> parents;
  parents.append(root);
  lt_XMLTags::get_Maps("item", "id", parents, entries);
  if (snapshot.size() != 2 || root->get_Tags("item").size() != 3 ||
      entries.size() != 2 || !entries.contains("A") || !entries.contains("B") ||
      entries["A"] != root->get_content()[root->get_content().lastpos()].tag)
    G_THROW("XML child order, snapshot or duplicate attribute lookup");
  const GP<ByteStream> out = ByteStream::create();
  root->write(*out, false);
  out->seek(0);
  if (out->getAsUTF8() != "<root>headline<item id=\"A\">one</item>tail"
                          "<item id=\"B\"/>end<item id=\"A\"/>more text</root>")
    G_THROW("XML processing instructions, mixed elements and trailing text");
}

void catalogue_entries()
{
  // Lookup must prefer the last named entry across all BODY elements.
  const char source[] = "<ROOT><BODY><MESSAGE name=\"title\" value=\"first\"/>"
    "<MESSAGE value=\"unnamed\"/></BODY><BODY>"
    "<MESSAGE NAME=\"title\" number=\"9\" value=\"%0!d! &amp; %1!s!\"/>"
    "<MESSAGE name=\"plain\">\nA &amp; B</MESSAGE></BODY></ROOT>";
  GP<lt_XMLTags> root = lt_XMLTags::create(ByteStream::create(source, sizeof(source)-1));
  GMap<GUTF8String, GP<lt_XMLTags> > entries;
  lt_XMLTags::get_Maps("MESSAGE", "name", root->get_Tags("BODY"), entries);
  check(entries.size() == 2 && entries.contains("title") && entries.contains("plain"),
        "catalogue keys across sections");
  check(entries["title"]->get_args()["number"] == "9", "last named entry wins");
  GP<ByteStream> copy = ByteStream::create();
  root->write(*copy);
  copy->seek(0);
  const char previous[] = "<ROOT><BODY><MESSAGE name=\"title\" value=\"old\"/>"
                          "<MESSAGE name=\"unique\" value=\"saved\"/></BODY></ROOT>";
  DjVuMessageLite::AddByteStreamLater(ByteStream::create(previous, sizeof(previous)-1));
  DjVuMessageLite::AddByteStreamLater(copy);
  const DjVuMessageLite &messages = DjVuMessageLite::create_lite();
  check(messages.LookUp(ERR_MSG("unique")) == "saved" &&
        &messages == &DjVuMessageLite::create_lite(), "catalogue queue retains prior entries");
  check(messages.LookUp(ERR_MSG("title") "\titem") == "9 & item",
        "escaped value and message number survive XML serialization");
  check(messages.LookUp(ERR_MSG("plain")) == "A & B", "catalogue text without a value attribute");
}

void catalogue_retry()
{
  struct CatalogueProbe : DjVuMessageLite
  {
    static int pending() { return getByteStream().size(); }
  };
  auto first = ByteStream::create();
  const char broken[] = "<ROOT><CHILD></ROOT>";
  first->writall(broken, sizeof(broken)-1);
  first->seek(0);
  const char last[] = "<ROOT><BODY><MESSAGE name=\"retry\" value=\"last\"/></BODY></ROOT>";
  DjVuMessageLite::AddByteStreamLater(first);
  DjVuMessageLite::AddByteStreamLater(ByteStream::create(last, sizeof(last)-1));
  bool failed = false;
  G_TRY {
    DjVuMessageLite::create_lite();
  } G_CATCH(ex) {
    failed = std::strstr(ex.get_cause(), "XMLTags.unmatched_end") != nullptr;
  } G_ENDCATCH;
  check(failed && CatalogueProbe::pending() == 2, "Keep failed catalogue and its successor");

  const char repaired[] = "<ROOT><BODY><MESSAGE name=\"retry\" value=\"first\"/>"
                          "<MESSAGE name=\"repair\" value=\"loaded\"/></BODY></ROOT>";
  first->seek(0);
  first->writall(repaired, sizeof(repaired)-1);
  first->seek(0);
  const auto &messages = DjVuMessageLite::create_lite();
  check(!CatalogueProbe::pending() &&
        messages.LookUp("\n" ERR_MSG("repair") "\n\n" ERR_MSG("retry") "\n") ==
        "\nloaded\n\nlast\n", "Retry catalogues in order and preserve line breaks");
}

void message_fields()
{
  const char xml[] = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
    "<ROOT><!-- > --><BODY><?skip > ?>"
    "<MESSAGE name=\"format\" value=\"%1!+05d! %2!6.3s! %3!#x!\"/>"
    "<MESSAGE name=\"refs\" number=\"17\" value=\"%0!d! %2!s! %1!s! %3!s! %a %1!\"/>"
    "<MESSAGE name=\"wide\" value=\"%1!99999s!\"/></BODY></ROOT>";
  DjVuMessageLite::AddByteStreamLater(ByteStream::create(xml, sizeof(xml)-1));
  const DjVuMessageLite &messages = DjVuMessageLite::create_lite();
  check(messages.LookUp(ERR_MSG("format") "\t42\tabcdef\t31") == "+0042    abc 0x1f",
        "message field flags, width and precision");
  check(messages.LookUp(ERR_MSG("wide") "\tx").length() == 512, "bounded message width");
  check(messages.LookUp(ERR_MSG("refs") "\t%2!s!\tend") == "17 end %2!s! %3!s! %a %1!",
        "missing, literal and unfinished fields, no rescan");
  const char mismatch[] = "<ROOT><CHILD></ROOT>";
  bool rejected = false;
  G_TRY {
    lt_XMLTags::create(ByteStream::create(mismatch, sizeof(mismatch)-1));
  } G_CATCH(ex) {
    rejected = std::strstr(ex.get_cause(), "XMLTags.unmatched_end") != nullptr;
  } G_ENDCATCH;
  check(rejected, "mismatched closing tag");
}

void wide_segments()
{
  // A right angle with determinant 2^32 must not become a straight line.
  const int x[] = {0, 65536, 65536}, y[] = {0, 0, 65536};
  check(GMapPoly::create(x, y, 3, true)->get_points_num() == 3,
        "Large non-parallel polygon edges");

  const int large_x[] = {-65536, 65536, 65536, -65536};
  const int large_y[] = {-65536, -65536, 65536, 65536};
  const auto box = GMapPoly::create(large_x, large_y, 4);
  check(box->is_point_inside(0, 0) && box->is_point_inside(-65536, 17) &&
        !box->is_point_inside(0, 65537) &&
        box->does_side_cross_rect(GRect(-10, -65537, 20, 2), 0) &&
        !box->does_side_cross_rect(GRect(-10, -2, 20, 4), 0),
        "Wide polygon crossing and hit testing");

  // Test simplification without computing an int-sized bounding box.
  const int diagonal[] = {INT_MIN, INT_MAX, INT_MIN + 1};
  const int reverse[] = {INT_MAX, INT_MIN, INT_MAX - 1};
  check(GMapPoly::create(diagonal, reverse, 3, true)->get_points_num() == 2,
        "Parallel edges across the signed coordinate range");
  const int turn[] = {INT_MAX, INT_MIN, INT_MIN + 1};
  check(GMapPoly::create(diagonal, turn, 3, true)->get_points_num() == 3,
        "Unequal products across the signed coordinate range");
}

void polygon_edits()
{
  // A repeated closing vertex removes the first entry. The resulting
  // rotation is visible both through the getters and in serialized text.
  const int x[] = {0, 0, 2, 4, 4, 0, 0}, y[] = {0, 0, 0, 0, 5, 5, 0};
  GP<GMapPoly> closed = GMapPoly::create(x, y, 7);
  check(closed->get_points_num() == 4 && closed->get_sides_num() == 4 &&
        std::strstr(closed->print(), "(poly 4 0 4 5 0 5 0 0)"),
        "Closed polygon keeps its original wrap order");

  GP<GMapPoly> line = GMapPoly::create(x+3, y+3, 3, true);
  check(line->get_bound_rect() == GRect(0, 0, 5, 6), "Original polygon bounds");
  line->add_vertex(-1, 0);
  check(line->get_xmin() == -1, "Appending a vertex updates cached bounds");

  GP<GMapPoly> edit = GMapPoly::create();
  check(edit->get_bound_rect() == GRect(0, 0, 0, 0), "Empty polygon bounds");
  edit->add_vertex(0, 0);
  for (int i = 1; i <= 1024; ++i)
    {
      edit->add_vertex(i, 0);
      edit->add_vertex(i, 0);
    }
  edit->add_vertex(5, 0);
  edit->add_vertex(5, 5);
  check(edit->get_xmax() == 1025, "Unoptimized polygon bounds");
  edit->optimize_data();
  check(edit->get_points_num() == 3 && edit->get_sides_num() == 2 &&
        edit->get_x(1) == 5 && edit->get_y(1) == 0 &&
        edit->get_bound_rect() == GRect(0, 0, 6, 6),
        "Simplify open path in order and refresh its bounds");
  edit->close_poly();
  check(edit->get_sides_num() == 3 && edit->is_point_inside(4, 1),
        "Closing an incrementally built polygon");
}

void annotation_geometry()
{
  const int xx[] = {0, 10, 0}, yy[] = {0, 0, 10};
  GP<GMapPoly> tri = GMapPoly::create(xx, yy, 3);
  check(tri->does_side_cross_rect(GRect(10, 0, 1, 1), 0) &&
        tri->does_side_cross_rect(GRect(4, 4, 2, 2), 1) &&
        tri->does_side_cross_rect(GRect(-1, -1, 1, 1), 2) &&
        !tri->does_side_cross_rect(GRect(1, 1, 2, 2), 1),
        "closed rectangle edges, crossing and disjoint sides");
  GP<DjVuANT> anno = DjVuANT::create();
  anno->hor_align = DjVuANT::ALIGN_RIGHT;
  anno->ver_align = DjVuANT::ALIGN_BOTTOM;
  anno->zoom = DjVuANT::ZOOM_WIDTH;
  const GUTF8String raw = anno->encode_raw();
  GP<DjVuANT> copy = DjVuANT::create();
  copy->decode(*ByteStream::create((const char *)raw, raw.length()));
  check(copy->hor_align == anno->hor_align && copy->ver_align == anno->ver_align &&
        copy->zoom == anno->zoom, "alignment and zoom round trip");
}

void annotation_fields()
{
  // Scalar settings take the last entry. Metadata merges by key and XMP
  // takes the first valid string. Malformed lists are skipped independently.
  const char source[] =
    "(background #123ABC)(zoom page)(zoom d125)(mode color)(mode bw)(align left bottom)"
    "(metadata (Title \"Old\") (Author \"A\\\"B\"))"
    "(metadata (Invalid 1) (Ignored \"bad\"))"
    "(metadata (Title \"New\"))"
    "(xmp 2)(xmp \"first\")(xmp \"second\")";
  GP<DjVuANT> anno = DjVuANT::create();
  anno->decode(*ByteStream::create(source, sizeof(source)-1));
  check(anno->bg_color == 0x123abc && anno->zoom == 125 && anno->mode == DjVuANT::MODE_BW &&
        anno->hor_align == DjVuANT::ALIGN_LEFT && anno->ver_align == DjVuANT::ALIGN_BOTTOM,
        "Annotation scalar precedence");
  check(anno->metadata.size() == 2 && anno->metadata["Title"] == "New" &&
        anno->metadata["Author"] == "A\"B" && anno->xmpmetadata == "first",
        "Metadata key override and XMP order");
  const char parameters[] =
    "<PARAM name=\"zoom\" value=\"125\" />\n"
    "<PARAM name=\"mode\" value=\"bw\" />\n"
    "<PARAM name=\"halign\" value=\"left\" />\n"
    "<PARAM name=\"valign\" value=\"bottom\" />\n"
    "<PARAM name=\"background\" value=\"#123ABC\" />\n";
  auto output = ByteStream::create();
  anno->writeParam(*output);
  output->seek(0);
  check(anno->get_paramtags() == parameters && output->getAsUTF8() == parameters,
        "Parameter order and streamed XML values");
  const char extra[] = "(zoom width)(align top right)(metadata (Title \"Merged\"))(xmp \"later\")";
  anno->merge(*ByteStream::create(extra, sizeof(extra)-1));
  check(anno->zoom == DjVuANT::ZOOM_WIDTH && anno->hor_align == DjVuANT::ALIGN_UNSPEC &&
        anno->ver_align == DjVuANT::ALIGN_UNSPEC && anno->metadata["Title"] == "Merged" &&
        anno->metadata["Author"] == "A\"B" && anno->xmpmetadata == "first",
        "Annotation merge and invalid alignment axes");
  check(anno->get_paramtags().search("value=\"width\"") >= 0, "Named zoom parameter");
}

void interleaved_annotations()
{
  const char mixed[] =
    "(zoom width)(metadata (Title \"first\") (Bad 2) (Skip \"ignored\"))"
    "(maparea \"#a\" \"first\" (rect 1 2 3 4))(xmp 2)(mode color)"
    "(align right bottom)(zoom 9)(xmp \"\")(metadata (Author \"A\"))"
    "(maparea \"#bad\" \"skip\" (unknown 1 2))(align left 2)(xmp \"later\")"
    "(maparea \"#b\" \"second\" (oval 1 2 3 4))(metadata (Title \"last\"))";
  auto anno = DjVuANT::create();
  anno->decode(*ByteStream::create(mixed, sizeof(mixed)-1));
  check(anno->zoom == DjVuANT::ZOOM_UNSPEC && anno->mode == DjVuANT::MODE_COLOR &&
        anno->hor_align == DjVuANT::ALIGN_LEFT && anno->ver_align == DjVuANT::ALIGN_UNSPEC,
        "Last record wins even when only one alignment axis is valid");
  check(!anno->xmpmetadata.length() && anno->metadata.size() == 2 &&
        anno->metadata["Author"] == "A" && anno->metadata["Title"] == "last",
        "Empty XMP wins and a bad metadata item only ends its group");
  const auto &links = anno->map_areas;
  GPosition pos = links;
  check(links.size() == 2 && links[pos]->url == "#a", "Keep first valid link");
  ++pos;
  check(links[pos]->url == "#b", "Keep second valid link after bad record");
  const char more[] = "(align 7 top)(zoom page)(metadata (Title \"merged\"))";
  anno->merge(*ByteStream::create(more, sizeof(more)-1));
  check(anno->zoom == DjVuANT::ZOOM_PAGE && anno->hor_align == DjVuANT::ALIGN_UNSPEC &&
        anno->ver_align == DjVuANT::ALIGN_TOP && anno->map_areas.size() == 2 &&
        anno->metadata["Title"] == "merged", "Merge preserves unrelated records");
  anno->decode(*ByteStream::create());
  check(anno->is_empty(), "A fresh decode clears all previous records");
}

void annotation_encoding()
{
  auto anno = DjVuANT::create();
  auto out = ByteStream::create();
  anno->encode(*out);
  check(anno->is_empty() && !out->size() && !anno->encode_raw().length(),
        "Default annotations emit no bytes");
  anno->zoom = INT_MIN;
  check(!anno->get_paramtags().length() && anno->is_empty(), "Ignore unknown zoom presets");
  anno->mode = 10000;
  check(anno->is_empty(), "Ignore a mode with no corresponding record");
  anno->metadata["Title"] = "page \"one\"";
  check(!anno->is_empty(), "Metadata alone emits an annotation");
  anno->zoom = 125;
  // Cross a ByteStream::copy block boundary with a single record.
  anno->xmpmetadata = std::string(225000, 'a').c_str();
  anno->xmpmetadata += "\n\xc3\xa9";
  const auto raw = anno->encode_raw();
  out->write8('!');
  anno->encode(*out);
  check(out->tell() == long(raw.length()) + 1, "Write annotations at the current position");
  out->seek(1);
  std::string bytes(raw.length(), 0);
  check(out->readall(&bytes[0], bytes.size()) == bytes.size() &&
        !std::memcmp(bytes.data(), (const char *)raw, bytes.size()),
        "Streamed and raw annotations have identical bytes");
  out->seek(1);
  auto copy = DjVuANT::create();
  copy->decode(*out);
  check(copy->zoom == 125 && copy->xmpmetadata == anno->xmpmetadata &&
        copy->metadata["Title"] == anno->metadata["Title"], "Annotation encoding round trip");
}

void invalid_annotation_options()
{
  GP<DjVuANT> anno = DjVuANT::create();
  const char invalid[] = "(zoom 7)(mode color bw)(background no color)(align left)";
  anno->decode(*ByteStream::create(invalid, sizeof(invalid)-1));
  check(anno->zoom == DjVuANT::ZOOM_UNSPEC && anno->mode == DjVuANT::MODE_UNSPEC &&
        anno->bg_color == 0xffffffff && anno->hor_align == DjVuANT::ALIGN_UNSPEC &&
        anno->ver_align == DjVuANT::ALIGN_UNSPEC, "Malformed scalar defaults");
}

template<class Print>
void expect_print_error(Print print, const char *reason)
{
  G_TRY {
    print();
  } G_CATCH(ex) {
    if (std::strstr(ex.get_cause(), reason))
      return;
    G_RETHROW;
  } G_ENDCATCH;
  G_THROW(reason);
}

void print_inputs()
{
  DjVuToPS printer;
  GP<ByteStream> out = ByteStream::create();
  const GRect frame(0, 0, 32, 48);
  expect_print_error([&] { printer.print(*out, GP<DjVuImage>(), frame, frame); },
                     "DjVuToPS.empty_image");
  expect_print_error([&] { printer.print(*out, DjVuImage::create(), GRect(), frame); },
                     "DjVuToPS.empty_rect");
  GP<ByteStream> data = ByteStream::create();
  GP<IFFByteStream> iff = IFFByteStream::create(data);
  iff->put_chunk("FORM:DJVU", true);
  iff->put_chunk("INFO");
  GP<DjVuInfo> info = DjVuInfo::create();
  info->width = 32;
  info->height = 48;
  info->encode(*iff->get_bytestream());
  iff->close_chunk();
  iff->close_chunk();
  data->seek(0);
  GP<DjVuDocument> doc = DjVuDocument::create(data);
  doc->wait_for_complete_init();
  check(doc->is_init_ok(), "PostScript input");
  printer.options.set_format(DjVuToPS::Options::EPS);
  expect_print_error([&] { printer.print(*out, doc, "1,1"); }, "DjVuToPS.only_one_page");
  expect_print_error([&] { printer.print(*out, doc, "0"); }, "DjVuToPS.no_image");
  check(!out->size(), "Validate EPS source before writing its header");
}

void polygon_map()
{
  const int x[] = {2, 8, 6}, y[] = {3, 5, 11};
  GP<GMapPoly> poly = GMapPoly::create(x, y, 3);
  poly->url = "#2";
  poly->comment = "A&B";
  GP<DjVuANT> anno = DjVuANT::create();
  anno->map_areas.append(GP<GMapArea>(poly));
  const GUTF8String map = anno->get_xmlmap("A&B", 20);
  check(std::strstr(map, "<MAP name=\"A&amp;B\" >\n") &&
        std::strstr(map, "coords=\"2,16,8,14,6,8\"") &&
        std::strstr(map, "alt=\"A&amp;B\"") && std::strstr(map, "href=\"#2\""),
        "Polygon XML origin, vertex order and escaping");
  GP<ByteStream> out = ByteStream::create();
  anno->writeMap(*out, "A&B", 20);
  out->seek(0);
  check(out->getAsUTF8() == map, "String and stream map writers");
  GP<DjVuANT> copy = anno->copy();
  poly->move_vertex(0, 3, 4);
  check(copy->get_xmlmap("A&B", 20) == map && anno->get_xmlmap("A&B", 20) != map,
        "Deep copy of annotation vertices");
}

// XML reads the virtual list exactly once, even when it differs from
// the stored geometry. Preserve a final unpaired x supplied by a subclass.
class CustomPolygon : public GMapPoly
{
public:
  mutable int calls = 0;
  void get_coords(GList<int> &coords) const override
  {
    ++calls;
    coords.append(INT_MIN);
    coords.append(INT_MAX);
    coords.append(INT_MAX);
    coords.append(INT_MIN);
    coords.append(0);
  }
};

// A previous client can call both the virtual slot and the qualified
// implementation. The latter must enumerate the stored vertices, even
// when a subclass exports a different list through the virtual interface.
void polygon_coordinate_dispatch()
{
  CustomPolygon poly;
  poly.add_vertex(1, 2);
  poly.add_vertex(3, 5);
  poly.add_vertex(7, 4);
  GMapArea &area = poly;
  GList<int> overridden;
  area.get_coords(overridden);
  check(poly.calls == 1 && overridden.size() == 5 && overridden[overridden.firstpos()] == INT_MIN,
        "Override coordinates through the map area interface");

  const auto copy = area.get_copy();
  GRectMapper mapper;
  mapper.set_input(GRect(0, 0, 10, 10));
  mapper.set_output(GRect(-5, 1, 20, 30));
  area.map(mapper);
  GList<int> stored;
  stored.append(42);
  poly.GMapPoly::get_coords(stored);
  const int expected[] = {42, -3, 7, 1, 16, 9, 13};
  check(poly.calls == 1 && stored.size() == 7, "Append actual vertices after mapping");
  GPosition pos = stored;
  for (int value : expected)
    {
      check(stored[pos] == value, "Coordinate order in the qualified polygon call");
      ++pos;
    }
  check(poly.get_x(0) == -3 && poly.get_y(1) == 16 &&
        area.get_bound_rect() == GRect(-3, 7, 13, 10),
        "Inline access and bounding box agree after mapping");
  GList<int> original;
  copy->get_coords(original);
  check(original.size() == 6 && original[original.firstpos()] == 1 && original[original.lastpos()] == 4,
        "A polygon copy retains its own coordinates");
  area.unmap(mapper);
  check(poly.get_x(1) == 3 && poly.get_y(1) == 5 &&
        area.get_bound_rect() == copy->get_bound_rect(), "Restore vertices and cached bounds");
}

void polygon_text()
{
  CustomPolygon custom;
  check(std::strstr(custom.get_xmltag(0),
        "coords=\"-2147483648,-2147483648,2147483647,2147483647,0\"") &&
        custom.calls == 1, "Virtual polygon coordinates, sign and integer range");
  check(!GMapPoly::create()->get_xmltag(1).length(), "Empty polygon XML");

  const int x[] = {-4, 0, 5}, y[] = {2, -2, 6};
  GP<GMapPoly> poly = GMapPoly::create(x, y, 3, true);
  std::string raw = "(poly -4 2 0 -2 5 6";
  std::string xml = "coords=\"-4,17,0,21,5,13";
  for (int i = 6; i <= 1024; ++i)
    {
      poly->add_vertex(i, -i);
      char pair[64];
      std::snprintf(pair, sizeof(pair), " %d %d", i, -i);
      raw += pair;
      std::snprintf(pair, sizeof(pair), ",%d,%d", i, 19 + i);
      xml += pair;
    }
  raw += ") (none)";
  xml += "\" shape=\"poly\"";
  check(std::strstr(poly->print(), raw.c_str()) &&
        std::strstr(poly->get_xmltag(20), xml.c_str()),
        "Long polygon ANTa and XML separators, origin and vertex order");
}

void links()
{
  const char data[] =
    "(maparea (url \"#1\" \"_blank\") \"first\" (rect 1 2 3 4)"
    " (border #123456) (border_avis) (hilite #abcdef))"
    "(maparea \"#bad\" \"skip\" (unknown 1 2))"
    "(maparea \"#2\" \"second\" (poly 0 0 10 5 5 10) (xor))"
    "(maparea \"#3\" \"last\" (oval 1 2 3 4) (none))";
  GP<DjVuANT> anno = DjVuANT::create();
  anno->decode(*ByteStream::create(data, sizeof(data)-1));
  const GPList<GMapArea> &areas = anno->map_areas;
  check(areas.size() == 3, "skip unknown shape and keep following links");
  GPosition pos = areas;
  const GMapArea &rect = *areas[pos];
  check(rect.get_shape_type() == GMapArea::RECT && rect.target == "_blank" &&
        rect.border_type == GMapArea::SOLID_BORDER && rect.border_color == 0x123456 &&
        rect.border_always_visible && rect.hilite_color == 0xabcdef, "rectangle options");
  ++pos;
  check(areas[pos]->get_shape_type() == GMapArea::POLY && areas[pos]->target == "_self" &&
        areas[pos]->border_type == GMapArea::XOR_BORDER, "polygon options");
  ++pos;
  check(areas[pos]->get_shape_type() == GMapArea::OVAL && areas[pos]->url == "#3" &&
        areas[pos]->border_type == GMapArea::NO_BORDER, "oval options");
}
}

int main()
{
  G_TRY {
    string_ranges();
    unicode();
    ocr_encodings();
    ocr_ranges();
    expressions();
    message_fields();
    catalogue_entries();
    catalogue_retry();
    xml_index_access();
    mixed_xml_content();
    mixed_elements();
    links();
    annotation_geometry();
    wide_segments();
    polygon_edits();
    annotation_fields();
    interleaved_annotations();
    annotation_encoding();
    invalid_annotation_options();
    polygon_map();
    polygon_coordinate_dispatch();
    polygon_text();
    print_inputs();
  } G_CATCH(ex) {
    std::fprintf(stderr, "%s\n", ex.get_cause());
    return 1;
  } G_ENDCATCH;
  std::puts("PASS UTF-8 ranges, MiniExp tokens, XML message fields and annotation geometry");
  return 0;
}

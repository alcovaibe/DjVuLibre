// SPDX-License-Identifier: GPL-2.0-or-later
// Text and annotation conventions shared by the library and command line tools.
#include "config.h"
#include "ByteStream.h"
#include "DjVuAnno.h"
#include "DjVuMessageLite.h"
#include "GMapAreas.h"
#include "XMLTags.h"
#include "miniexp.h"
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
    expressions();
    message_fields();
    links();
    annotation_geometry();
  } G_CATCH(ex) {
    std::fprintf(stderr, "%s\n", ex.get_cause());
    return 1;
  } G_ENDCATCH;
  std::puts("PASS UTF-8 ranges, MiniExp tokens, XML message fields and annotation geometry");
  return 0;
}

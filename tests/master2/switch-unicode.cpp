// SPDX-License-Identifier: GPL-2.0-or-later
// Check XML four-byte prefix detection and the restart point after a BOM.
#include "config.h"
#include "UnicodeByteStream.h"
#include "XMLTags.h"
#include "DjVuAnno.h"
#include "DjVmNav.h"
#if HAS_ICONV
# include <iconv.h>
#endif
#include <stdio.h>
#include <string.h>

static bool
check_xml(bool swapped, bool bom)
{
  const GStringRep::EncodeType encoding =
    swapped ? GStringRep::XUCS4_2143 : GStringRep::XUCS4BE;
  const unsigned int text[] = {0xfeff, '<', 'x', '>', 0x042f, '<', '/', 'x', '>', '\n'};
  const char expected[] = "<x>\xd0\xaf</x>\n";
  GP<ByteStream> input = ByteStream::create();
  // Start inside a larger stream to distinguish relative and absolute seeks.
  input->writall("head", 4);
  const long start = input->tell();
  for (size_t i = bom ? 0 : 1; i < sizeof(text)/sizeof(text[0]); ++i)
    {
      const unsigned char high = text[i] >> 8, low = text[i] & 255;
      const unsigned char bytes[4] = {0, 0, swapped ? low : high, swapped ? high : low};
      input->writall(bytes, sizeof(bytes));
    }
  input->seek(start);
  GP<XMLByteStream> xml = XMLByteStream::create(input);
  if (xml->tell() != start+4 || strcmp(xml->gets(), expected) ||
      xml->get_lines_read() != 1 || xml->gets().length())
    return false;
  xml->set_encodetype(encoding);
  return xml->tell() == start+(bom ? 4 : 0) && !strcmp(xml->gets(), expected);
}

static void require_text(bool success, const char *why)
{
  if (!success) G_THROW(why);
}

static GUTF8String continued(const unsigned char *data, unsigned int size,
                             unsigned int block, GStringRep::EncodeType type)
{
  GUTF8String state = GUTF8String::create(0, 0, type), answer;
  for (unsigned int i = 0; i < size; i += block)
    {
      state = GUTF8String::create(data+i, size-i < block ? size-i : block, state.get_remainder());
      answer += state;
    }
  return answer + GUTF8String::create(0, 0, state.get_remainder());
}

static void check_marks()
{
  // A, Cyrillic Ya and U+1F600. Check both split marks and split scalars.
  const unsigned char samples[][16] = {
    {0xef,0xbb,0xbf,65,0xd0,0xaf,0xf0,0x9f,0x98,0x80},
    {0xfe,0xff,0,65,4,47,0xd8,0x3d,0xde,0},
    {0xff,0xfe,65,0,47,4,0x3d,0xd8,0,0xde},
    {0,0,0xfe,0xff,0,0,0,65,0,0,4,47,0,1,0xf6,0},
    {0xff,0xfe,0,0,65,0,0,0,47,4,0,0,0,0xf6,1,0},
    {0,0,0xff,0xfe,0,0,65,0,0,0,47,4,1,0,0,0xf6},
    {0xfe,0xff,0,0,0,65,0,0,4,47,0,0,0xf6,0,0,1}
  };
  const GUTF8String expected("A\xd0\xaf\xf0\x9f\x98\x80");
  for (unsigned int i = 0; i < 7; ++i)
    {
      const unsigned int size = i < 3 ? 10 : 16;
      require_text(GUTF8String::create(samples[i], size, GStringRep::XUTF8) == expected,
                   "BOM must not swallow the rest of the block");
      for (unsigned int block = 1; block <= size; ++block)
        require_text(continued(samples[i], size, block, GStringRep::XUTF8) == expected,
                     "split BOM or supplementary character");
    }
  const unsigned char more[] = {65,0xef,0xbb,0xbf,66};
  require_text(continued(more, sizeof(more), 1, GStringRep::XUTF8) == "A\xef\xbb\xbf" "B",
               "interior U+FEFF is text");
}

static void check_saved_decoder()
{
  // The mark and high surrogate produce no text, but the next block still
  // needs both the byte order and the unfinished scalar.
  const unsigned char first[] = {0xfe, 0xff, 0xd8, 0x3d};
  const unsigned char last[] = {0xde, 0, 0, '!'};
  GUTF8String partial = GUTF8String::create(first, sizeof(first), GStringRep::XUTF8);
  require_text(!partial.length() && partial.get_remainder(), "empty decoder state");
  GUTF8String copy(partial), assigned;
  assigned = copy;
  partial = "plain";
  copy.empty();
  require_text(!copy.get_remainder() && !partial.get_remainder(),
               "ordinary strings have no decoder state");
  const GP<GStringRep::Unicode> saved = assigned.get_remainder();
  assigned.empty();
  require_text(GUTF8String::create(last, sizeof(last), saved) ==
               "\xf0\x9f\x98\x80!", "resume after releasing the partial string");
}

static void check_utf8_values()
{
  const uint16_t u16[] = {'A', 0x42f, 'B', 0};
  const uint32_t u32[] = {'A', 0x42f, 'B', 0};
  const unsigned char bytes[] = "A\xd0\xaf" "B";
  const GUTF8String full(bytes);
  const GUTF8String head("A\xd0\xaf");
  require_text(GUTF8String(u16) == full && GUTF8String(u32) == full &&
               GUTF8String(u16, 2) == head && GUTF8String(u32, 2) == head,
               "bounded and terminated UTF-16 and UTF-32 input");
  require_text(GUTF8String((const char *)full, ~0u) == full &&
               GUTF8String(full, 1, -2) == "\xd0\xaf" "B",
               "negative string lengths select the remaining bytes");
  GUTF8String value('A');
  value += value;
  value += (const char *)value + 1;
  value += '\0';
  value += '!';
  require_text(value == "AAA!" && value.length() == 4, "aliased and single byte appends");
  require_text(GUTF8String(-42) == "-42" && GUTF8String(0.5) == "0.500000",
               "numeric UTF-8 constructors");
}

static void check_invalid()
{
  const char *bad[] = {"\x80","\xc0\x80","\xe0\x80\x80","\xed\xa0\x80",
                       "\xf4\x90\x80\x80","\xf8\x88\x80\x80\x80","\xe2\x82"};
  for (auto s : bad)
    {
      require_text(!GUTF8String(s).is_valid(), "reject non-scalar UTF-8");
      const GUTF8String decoded = continued(reinterpret_cast<const unsigned char *>(s),
                                            strlen(s), 1, GStringRep::XUTF8);
      require_text(decoded.is_valid() && decoded.length() && decoded[0] == char(0xef),
                   "repair malformed and incomplete UTF-8");
    }
  const unsigned char wide[] = {0xd8,0,0,65,0xdc,0,0,66,0};
  require_text(continued(wide, sizeof(wide), 1, GStringRep::XUTF16BE) ==
               "\xef\xbf\xbd" "A\xef\xbf\xbd" "B\xef\xbf\xbd", "invalid UTF-16 recovery");
  const unsigned char above[] = {0,17,0,0,0,0,0,65};
  require_text(continued(above, sizeof(above), 2, GStringRep::XUCS4BE) == "\xef\xbf\xbd" "A",
               "invalid UTF-32 recovery");
}

static void check_named()
{
  const unsigned char be[] = {0,65,4,47};
  require_text(GUTF8String::create(be, 4, GUTF8String("uTf-16BE")) == "A\xd0\xaf",
               "named big-endian UTF-16");
  const unsigned char rus[] = {0xcf,0xf0,0xe8,0xe2,0xe5,0xf2};
  require_text(GUTF8String::create(rus, 6, GUTF8String("windows-1251")) ==
               "\xd0\x9f\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82", "legacy Cyrillic");
  const char latin[] = "caf\xe9";
  require_text(GUTF8String::create(latin, 4, GUTF8String("ISO-8859-1")) ==
               "caf\xc3\xa9", "Latin-1 expansion");
  const unsigned char ebcdic[] = {0xc1,0x81,0xf1};
  require_text(GUTF8String::create(ebcdic, 3, GStringRep::XEBCDIC) == "Aa1", "EBCDIC");
  GP<UnicodeByteStream> stream = UnicodeByteStream::create(ByteStream::create(be, sizeof(be)));
  stream->set_encoding("UTF-16BE");
  require_text(stream->gets() == "A\xd0\xaf" && !stream->gets().length(), "named stream");
}

static void check_xml_input(const char *data, unsigned int size, const char *expected)
{
  GP<ByteStream> in = ByteStream::create_static(data, size);
  const GP<lt_XMLTags> tag = lt_XMLTags::create(in);
  require_text(tag && tag->get_name() == "x" && tag->get_raw() == expected,
               "XML declaration or transport order");
}

static void check_xml_text()
{
  const char cp[] = "<?xml version='1.0' encoding='windows-1251'?><x>\xdf</x>";
  check_xml_input(cp, sizeof(cp)-1, "\xd0\xaf");
  const char latin[] = "<?xml version=\"1.0\" encoding = \"ISO-8859-1\"?><x>caf\xe9</x>";
  check_xml_input(latin, sizeof(latin)-1, "caf\xc3\xa9");
  const char marked[] = "\xef\xbb\xbf<?xml version='1.0' encoding='windows-1251'?><x>\xd0\xaf</x>";
  check_xml_input(marked, sizeof(marked)-1, "\xd0\xaf");
  const char no_mark[] = "\0<\0x\0>\4/\0<\0/\0x\0>";
  check_xml_input(no_mark, sizeof(no_mark)-1, "\xd0\xaf");
  const char wide[] = "<?xml version='1.0' encoding='UTF-16'?><x>A</x>";
  char bytes[sizeof(wide)*2];
  bytes[0] = char(0xfe);
  bytes[1] = char(0xff);
  for (size_t i = 0; i < sizeof(wide)-1; ++i)
    {
      bytes[i*2+2] = 0;
      bytes[i*2+3] = wide[i];
    }
  check_xml_input(bytes, sizeof(bytes), "A");
  const char tiny[] = "<x";
  for (int n = 0; n < 3; ++n)
    {
      GP<XMLByteStream> xml = XMLByteStream::create(ByteStream::create_static(tiny, n));
      require_text(xml->gets().length() == unsigned(n), "short XML prefix");
    }
  bool rejected = false;
  G_TRY {
    const char name[] = "<?xml version='1.0' encoding='not-a-real-charset'?><x>A</x>";
    lt_XMLTags::create(ByteStream::create_static(name, sizeof(name)-1));
  } G_CATCH(ex) {
    rejected = true;
  } G_ENDCATCH;
  require_text(rejected, "explicitly unsupported encoding must fail");
}

static void check_stream_text()
{
  const unsigned char mixed[] = {0xff,0xfe,'A',0,0x3d,0xd8,0,0xde,0,0,'Z',0};
  const unsigned char copy[] = {0xff,0xfe,'A',0,0x3d,0xd8,0,0xde,0,0,'Z',0};
  GP<ByteStream> in = ByteStream::create_static(mixed, sizeof(mixed));
  require_text(in->getAsUTF8() == "A\xf0\x9f\x98\x80\xef\xbf\xbdZ" &&
               !memcmp(copy, mixed, sizeof(copy)), "UTF-8 view must preserve source");
  GP<ByteStream> bytes = ByteStream::create();
  for (int i = 0; i < 32767; ++i) bytes->write8('a');
  bytes->writall("\xf0\x9f\x98\x80\nok", 7);
  bytes->seek(0);
  GP<UnicodeByteStream> stream = UnicodeByteStream::create(bytes);
  const GUTF8String line = stream->gets();
  require_text(line.length() == 32772 && line.is_valid() && stream->get_lines_read() == 1 &&
               stream->gets() == "ok" && !stream->gets().length(), "cross-block UTF-8 line");
  const char cut[] = "A\xe2\x82";
  stream = UnicodeByteStream::create(ByteStream::create_static(cut, 3));
  require_text(stream->gets() == "A\xef\xbf\xbd" && !stream->gets().length(),
               "finalize incomplete character once");
}

static void check_limits()
{
  const char mixed[] = "A\xd0\xaf\xf0\x9f\x98\x80\n";
  GP<UnicodeByteStream> stream = UnicodeByteStream::create(
      ByteStream::create_static(mixed, sizeof(mixed)-1));
  require_text(stream->gets(2) == "A" && stream->gets(1) == "\xd0\xaf" &&
               stream->gets(2) == "\xf0\x9f\x98\x80" && stream->gets() == "\n",
               "byte limits must not split UTF-8 characters");
  const char lines[] = "A(B\xe2\x80\xa8" "C";
  stream = UnicodeByteStream::create(ByteStream::create_static(lines, sizeof(lines)-1));
  require_text(stream->gets(0, 0x2028, false) == "A(B" &&
               stream->gets(0, 0x2028) == "\xe2\x80\xa8" && stream->gets() == "C",
               "multibyte delimiter and exclusive read");
}

#if HAS_ICONV
static void check_iconv()
{
  iconv_t probe = iconv_open("UTF-8", "SHIFT_JIS");
  if (probe != (iconv_t)-1)
    {
      iconv_close(probe);
      const unsigned char pair[] = {0x82, 0xa0};
      GUTF8String lead = GUTF8String::create(pair, 1, GUTF8String("SHIFT_JIS"));
      require_text(!lead.length() && GUTF8String::create(pair+1, 1, lead.get_remainder())
                   == "\xe3\x81\x82", "split iconv sequence");
      const unsigned char bad[] = {0xff, 'A'};
      require_text(GUTF8String::create(bad, 2, GUTF8String("SHIFT_JIS")) ==
                   "\xef\xbf\xbd" "A", "iconv must progress after an invalid byte");
    }
  probe = iconv_open("UTF-8", "UTF-7");
  if (probe != (iconv_t)-1)
    {
      iconv_close(probe);
      const char sample[] = "X+2D3eAAQv-";
      GUTF8String state = GUTF8String::create(0, 0, GUTF8String("UTF-7"));
      GUTF8String text;
      for (unsigned int i = 0; i < sizeof(sample)-1; ++i)
        {
          state = GUTF8String::create(sample+i, 1, state.get_remainder());
          text += state;
        }
      require_text(text == "X\xf0\x9f\x98\x80\xd0\xaf", "split shifted supplementary scalar");
      const char nested[] = "A+/v8AAA-X";
      state = GUTF8String::create(nested, 4, GUTF8String("UTF-7"));
      text = state + GUTF8String::create(nested+4, sizeof(nested)-5, state.get_remainder());
      require_text(text == "A\xef\xbb\xbf\xef\xbf\xbdX", "preserve interior FEFF after conversion");
    }
  probe = iconv_open("UTF-8", "ISO-2022-JP");
  if (probe != (iconv_t)-1)
    {
      iconv_close(probe);
      const char jis[] = "AB\033$B$\x22";
      GP<UnicodeByteStream> stream = UnicodeByteStream::create(
          ByteStream::create_static(jis, sizeof(jis)-1));
      stream->set_encoding("ISO-2022-JP");
      require_text(stream->gets(2) == "AB", "start in ASCII mode");
      stream->seek(0);
      require_text(stream->gets() == "AB\xe3\x81\x82", "reset shift state on seek");
    }
}
#endif

static void check_fields()
{
  const char title[] = "\xfe\xff\4/\xd8\x3d\xde\0";
  const char url[] = "\xff\xfe#\0" "1\0";
  GP<ByteStream> bytes = ByteStream::create();
  bytes->write16(0);
  bytes->write16(sizeof(title)-1);
  bytes->writall(title, sizeof(title)-1);
  bytes->write24(sizeof(url)-1);
  bytes->writall(url, sizeof(url)-1);
  bytes->seek(0);
  GP<DjVmNav::DjVuBookMark> bm = DjVmNav::DjVuBookMark::create();
  bm->decode(bytes);
  require_text(bm->displayname == "\xd0\xaf\xf0\x9f\x98\x80" && bm->url == "#1",
               "separately marked bookmark text and URL");
  const char annotation[] = "(metadata (Title \"\\320\\257\") (Invalid \"A\\377B\\000C\"))";
  bytes = ByteStream::create();
  bytes->write16(0xfeff);
  for (size_t i = 0; i < sizeof(annotation)-1; ++i) bytes->write16(annotation[i]);
  bytes->seek(0);
  GP<DjVuANT> ant = DjVuANT::create();
  ant->decode(*bytes);
  require_text(ant->metadata["Title"] == "\xd0\xaf" &&
               ant->metadata["Invalid"] == "A\xef\xbf\xbd" "B\xef\xbf\xbd" "C",
               "annotation byte escapes form a complete text field");
}

int
main()
{
  G_TRY
    {
      check_marks();
      check_saved_decoder();
      check_utf8_values();
      check_invalid();
      check_named();
      check_xml_text();
      check_stream_text();
      check_limits();
      check_fields();
#if HAS_ICONV
      check_iconv();
#endif
      puts("PASS Unicode marks, continuations, legacy names and invalid text");
      for (int swapped = 0; swapped <= 1; ++swapped)
        for (int bom = 0; bom <= 1; ++bom)
          if (!check_xml(swapped, bom))
            {
              fprintf(stderr, "XML failed for UCS-4 %s, BOM=%d\n",
                      swapped ? "2143" : "BE", bom);
              return 1;
            }
      puts("PASS XML UCS-4 BE and 2143, with and without BOM, text and restart offsets");
    }
  G_CATCH(exc)
    {
      exc.perror();
      return 1;
    }
  G_ENDCATCH;
  return 0;
}

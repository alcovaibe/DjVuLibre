// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise both string representations and the rules shared by their searches.
#include "GString.h"
#include "GContainer.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static void
check(bool ok, const char *reason)
{
  if (!ok)
    G_THROW(reason);
}

static void
check_entities()
{
  const GUTF8String text("<&>'\"\n~\xd0\xaf");
  const GUTF8String escaped("&lt;&amp;&gt;&apos;&quot;&#10;&#126;&#1071;");
  check(text.toEscaped(true) == escaped, "seven-bit XML output");
  check(text.toEscaped() == "&lt;&amp;&gt;&apos;&quot;&#10;&#126;\xd0\xaf",
        "UTF-8 XML output");
  check(escaped.fromEscaped() == text, "XML round trip");
  check(GUTF8String("&#1071;&#x42f;&#X42F;").fromEscaped() ==
        "\xd0\xaf\xd0\xaf\xd0\xaf", "decimal and hexadecimal references");
  const char *invalid[] = {"&#0;", "&#xD800;", "&#x110000;", "&#x100000041;",
                           "&#999999999999999999999999999999;"};
  for (const char *ref : invalid)
    check((GUTF8String(ref) + "Y").fromEscaped() == "\xef\xbf\xbdY",
          "XML character reference must produce a scalar");
  check(GUTF8String("&#x1F600;").fromEscaped() == "\xf0\x9f\x98\x80",
        "XML supplementary scalar");
  check(GUTF8String("a&#65junk;&#X42x;b").fromEscaped() == "aABb",
        "legacy numeric prefixes");
  check(GUTF8String("a&unknown;&;b&amp;&tail").fromEscaped() ==
        "a&unknown;&;b&&tail", "unresolved, empty and unfinished entities");

  GMap<GUTF8String, GUTF8String> map;
  map[""] = "empty";
  map["#65"] = "num";
  map["lt"] = "less";
  map["amp"] = "";
  map["extra"] = "X&amp;";
  check(GUTF8String("&lt;&amp;&gt;&extra;&missing;").fromEscaped(map) ==
        "less>X&amp;&missing;", "custom entities, precedence and single pass");
  check(GUTF8String("&;&#65;").fromEscaped(map) == "&;A",
        "empty and numeric references bypass the custom map");
  check(GUTF8String("&lt;&amp;").fromEscaped() == "<&",
        "custom entities must not affect the default table");
}

static void
check_search(const GBaseString &text)
{
  check(text.search("ab", -5) == 3 && text.search("ab", -6) == 0 &&
        text.rsearch("ab", -6) == 3 && text.rsearch('a', -2) == -1 &&
        text.contains("bc", -3) == 4 && text.contains("a", 6) == -1,
        "relative search offsets");
  // Forward character search has always returned -1 for this case.
  check(text.search('a', -7) == -1, "negative character search");
  for (int i = 0; i < 4; ++i)
    {
      bool caught = false;
      G_TRY
        {
          switch (i)
            {
            case 0: text.search("a", -7); break;
            case 1: text.rsearch("a", -7); break;
            case 2: text.rsearch('a', -7); break;
            case 3: text.contains("a", -7); break;
            }
        }
      G_CATCH(ex)
        {
          caught = strstr(ex.get_cause(), "GString.bad_subscript") != 0;
        }
      G_ENDCATCH;
      check(caught, "out-of-range search must throw GString.bad_subscript");
    }
}

template<class String>
static void
check_buffers()
{
  String text("AbcD");
  const String original(text);
  char *copy = text.getbuf(6);
  check(copy && !strcmp(copy, "AbcD") && !copy[5], "resize and pad a copy");
  memcpy(copy + 2, "cdeF", 4);
  check(text == "AbcdeF" && original == "AbcD", "write into detached copy");
  check(text.upcase() == "ABCDEF" && text.downcase() == "abcdef",
        "mixed case with an unchanged prefix");
  check(text.getbuf(2) && text == "Ab", "truncate a copy");
  String empty;
  check(!empty.getbuf(0) && empty.getbuf(3), "allocate from an empty string");
}

static void
check_wide_ranges()
{
  const uint16_t words[] = { 'A', 0xd83d, 0xde03, 'Z', 0 };
  const uint32_t points[] = { 'A', 0x1f603, 'Z', 0 };
  const GUTF8String face("A\xf0\x9f\x98\x83");
  check(GUTF8String(words, 3) == face, "bounded UTF-16 pair");
  check(GUTF8String(words, 2) == "A", "stop at an incomplete pair");
  check(GUTF8String(points, 2) == face, "bounded UTF-32 input");
  check(GUTF8String(words) == face + "Z" && GUTF8String(points) == face + "Z",
        "unbounded wide strings");
  check(face.toEscaped(true) == "A&#128515;", "non-BMP character reference");
  check(face.getUTF82Native(GBaseString::IS_ESCAPED) == "A&#128515;" &&
        face.getUTF82Native(GBaseString::NOT_ESCAPED) == "A?",
        "native conversion in the C locale");
  const uint32_t bounded[] = { 'a', 'b', 'c' };
  const GUTF8String part(GStringRep::UTF8::create(bounded, 1, 3));
  check(part == "bc", "wide end index without a terminator");
}

template<class String>
static String
from_args(const char *format, ...)
{
  String result;
  va_list args;
  va_start(args, format);
  result.vformat(String(format), args);
  va_end(args);
  return result;
}

int
main()
{
  G_TRY
    {
      check_entities();
      check_buffers<GUTF8String>();
      check_buffers<GNativeString>();
      check_wide_ranges();
      check_search(GUTF8String("abcabc"));
      check_search(GNativeString("abcabc"));
      GUTF8String utf8;
      GNativeString native;
      check(utf8.format("%s %04d %.2f", "value", 7, 1.25) == "value 0007 1.25" &&
            native.format("%s %04d %.2f", "value", 7, 1.25) == "value 0007 1.25",
            "UTF-8 and native numeric formatting in the C locale");
      check(from_args<GUTF8String>("%d:%s", 9, "ok") == "9:ok" &&
            from_args<GNativeString>("%d:%s", 9, "ok") == "9:ok",
            "format strings passed through vformat");
      check(!utf8.format("").length() && !native.format("").length(),
            "empty format must clear the previous result");
      puts("PASS string entities, relative searches and numeric formatting");
    }
  G_CATCH(ex)
    {
      ex.perror();
      return 1;
    }
  G_ENDCATCH;
  return 0;
}

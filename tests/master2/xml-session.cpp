// SPDX-License-Identifier: GPL-2.0-or-later
// Run from xml-regression.py on three disposable copies of a blank page.
#include "XMLParser.h"
#include "XMLTags.h"
#include "ByteStream.h"
#include "DjVuImage.h"
#include <string.h>

static GP<ByteStream>
xml(const char *text)
{
  return ByteStream::create(text,strlen(text));
}

static GP<ByteStream>
recognize(void *arg, const GUTF8String &value, const GP<DjVuImage> &image)
{
  ++*static_cast<int *>(arg);
  if (!image)
    G_THROW("Missing OCR input image");
  if (value == "empty")
    return ByteStream::create();
  if (value != "yes")
    G_THROW("Unexpected OCR parameter");
  return xml("<HIDDENTEXT><LINE coords=\"1,1,14,14\">recognized</LINE></HIDDENTEXT>");
}

static const char first[] =
  "<DjVuXML><BODY><OBJECT data=\"ignored.djvu\">"
  "<PARAM name=\"OCR\" value=\"FaLsE\"/>"
  "<HIDDENTEXT><LINE coords=\"1,1,14,14\">first</LINE></HIDDENTEXT>"
  "<HIDDENTEXT><LINE coords=\"1,1,14,14\">second</LINE></HIDDENTEXT>"
  "<METADATA><TITLE>one</TITLE></METADATA>"
  "<METADATA><TITLE>two</TITLE></METADATA>"
  "</OBJECT></BODY></DjVuXML>";

static const char replace_text[] =
  "<DjVuXML><BODY><OBJECT data=\"ignored.djvu\">"
  "<PARAM name=\"OCR\" value=\"yes\"/>"
  "<HIDDENTEXT><LINE coords=\"1,1,14,14\">manual</LINE></HIDDENTEXT>"
  "</OBJECT></BODY></DjVuXML>";

static const char retain_text[] =
  "<DjVuXML><BODY><OBJECT data=\"ignored.djvu\">"
  "<PARAM name=\"OCR\" value=\"empty\"/>"
  "</OBJECT></BODY></DjVuXML>";

int
main(int argc, char **argv)
{
  if (argc != 4)
    return 2;
  int calls=0;
  G_TRY
    {
      GURL replace=GURL::Filename::UTF8(argv[1]);
      GURL retain=GURL::Filename::UTF8(argv[2]);
      GURL discard=GURL::Filename::UTF8(argv[3]);
      GP<lt_XMLParser> parser=lt_XMLParser::create();
      lt_XMLParser::setOCRcallback(&calls,recognize);
      parser->parse(xml(first),&discard);
      parser->empty();
      parser->save();
      // Reuse one parser across both input overloads and both URLs.
      parser->parse(xml(first),&replace);
      parser->parse(*lt_XMLTags::create(xml(first)),&retain);
      if (calls)
        G_THROW("OCR ran when disabled");
      parser->parse(xml(replace_text),&replace);
      if (calls != 1)
        G_THROW("Expected one OCR replacement");
      parser->parse(xml(retain_text),&retain);
      if (calls != 2)
        G_THROW("Expected a second OCR request");
      parser->save();
      parser->save();
    }
  G_CATCH(ex)
    {
      lt_XMLParser::setOCRcallback(0,0);
      ex.perror();
      return 1;
    }
  G_ENDCATCH;
  lt_XMLParser::setOCRcallback(0,0);
  return 0;
}

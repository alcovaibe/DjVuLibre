// SPDX-License-Identifier: GPL-2.0-or-later
// Run from xml-regression.py on three disposable copies of a blank page.
#include "XMLParser.h"
#include "XMLTags.h"
#include "ByteStream.h"
#include "DjVuImage.h"
#include <string.h>
#include <thread>

static GP<ByteStream>
xml(const char *text)
{
  return ByteStream::create(text,strlen(text));
}

static GP<ByteStream>
recognize(void *arg, const GUTF8String &value, const GP<DjVuImage> &image)
{
  if (!arg || !image)
    G_THROW("Missing OCR context or input image");
  ++*static_cast<int *>(arg);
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

struct CallbackState
{
  int first_calls;
  int next_calls;
};

static GP<ByteStream>
change_callback(void *arg, const GUTF8String &value, const GP<DjVuImage> &image)
{
  if (!arg || !image || value != "empty")
    G_THROW("Unexpected initial OCR request");
  CallbackState &state=*static_cast<CallbackState *>(arg);
  ++state.first_calls;
  // A reentrant lock would allow a same-thread update even if the parser
  // accidentally held its registry lock while calling us.
  std::thread replace(lt_XMLParser::setOCRcallback,&state.next_calls,recognize);
  replace.join();
  return 0;
}

static void
check_callback_updates(GURL &discard, CallbackState &state)
{
  // Both old and new sessions should observe the current callback and context.
  GP<lt_XMLParser> before=lt_XMLParser::create();
  lt_XMLParser::setOCRcallback(&state,change_callback);
  GP<lt_XMLParser> after=lt_XMLParser::create();
  before->parse(xml(retain_text),&discard);
  after->parse(*lt_XMLTags::create(xml(replace_text)),&discard);
  if (state.first_calls != 1 || state.next_calls != 1)
    G_THROW("OCR replacement was not shared between parsers");
  lt_XMLParser::setOCRcallback(0,0);
  before->parse(xml(replace_text),&discard);
  after->parse(xml(retain_text),&discard);
  if (state.first_calls != 1 || state.next_calls != 1)
    G_THROW("OCR ran after callback removal");
  before->empty();
  after->empty();
}

int
main(int argc, char **argv)
{
  if (argc != 4)
    return 2;
  int calls=0;
  CallbackState state={0,0};
  G_TRY
    {
      GURL replace=GURL::Filename::UTF8(argv[1]);
      GURL retain=GURL::Filename::UTF8(argv[2]);
      GURL discard=GURL::Filename::UTF8(argv[3]);
      check_callback_updates(discard,state);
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

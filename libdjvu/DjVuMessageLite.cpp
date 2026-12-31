//C-  -*- C++ -*-
//C- -------------------------------------------------------------------
//C- DjVuLibre-3.5
//C- Copyright (c) 2002  Leon Bottou and Yann Le Cun.
//C- Copyright (c) 2001  AT&T
//C-
//C- This software is subject to, and may be distributed under, the
//C- GNU General Public License, either Version 2 of the license,
//C- or (at your option) any later version. The license should have
//C- accompanied the software or you may obtain a copy of the license
//C- from the Free Software Foundation at http://www.fsf.org .
//C-
//C- This program is distributed in the hope that it will be useful,
//C- but WITHOUT ANY WARRANTY; without even the implied warranty of
//C- MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//C- GNU General Public License for more details.
//C- 
//C- DjVuLibre-3.5 is derived from the DjVu(r) Reference Library from
//C- Lizardtech Software.  Lizardtech Software has authorized us to
//C- replace the original DjVu(r) Reference Library notice by the following
//C- text (see doc/lizard2002.djvu and doc/lizardtech2007.djvu):
//C-
//C-  ------------------------------------------------------------------
//C- | DjVu (r) Reference Library (v. 3.5)
//C- | Copyright (c) 1999-2001 LizardTech, Inc. All Rights Reserved.
//C- | The DjVu Reference Library is protected by U.S. Pat. No.
//C- | 6,058,214 and patents pending.
//C- |
//C- | This software is subject to, and may be distributed under, the
//C- | GNU General Public License, either Version 2 of the license,
//C- | or (at your option) any later version. The license should have
//C- | accompanied the software or you may obtain a copy of the license
//C- | from the Free Software Foundation at http://www.fsf.org .
//C- |
//C- | The computer code originally released by LizardTech under this
//C- | license and unmodified by other parties is deemed "the LIZARDTECH
//C- | ORIGINAL CODE."  Subject to any third party intellectual property
//C- | claims, LizardTech grants recipient a worldwide, royalty-free, 
//C- | non-exclusive license to make, use, sell, or otherwise dispose of 
//C- | the LIZARDTECH ORIGINAL CODE or of programs derived from the 
//C- | LIZARDTECH ORIGINAL CODE in compliance with the terms of the GNU 
//C- | General Public License.   This grant only confers the right to 
//C- | infringe patent claims underlying the LIZARDTECH ORIGINAL CODE to 
//C- | the extent such infringement is reasonably necessary to enable 
//C- | recipient to make, have made, practice, sell, or otherwise dispose 
//C- | of the LIZARDTECH ORIGINAL CODE (or portions thereof) and not to 
//C- | any greater extent that may be necessary to utilize further 
//C- | modifications or combinations.
//C- |
//C- | The LIZARDTECH ORIGINAL CODE is provided "AS IS" WITHOUT WARRANTY
//C- | OF ANY KIND, EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED
//C- | TO ANY WARRANTY OF NON-INFRINGEMENT, OR ANY IMPLIED WARRANTY OF
//C- | MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE.
//C- +------------------------------------------------------------------

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif
#if NEED_GNUG_PRAGMAS
# pragma implementation
#endif

// From: Leon Bottou, 1/31/2002
// All these I18N XML messages are Lizardtech innovations.
// For DjvuLibre, I changed the path extraction logic
// and added support for non I18N messages. 

#include "DjVuMessageLite.h"
#include "GOS.h"
#include "XMLTags.h"
#include "ByteStream.h"
#include "GURL.h"
#include "debug.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include <stdlib.h>
#ifdef _WIN32
#include <tchar.h>
#include <windows.h>
#include <winreg.h>
#endif
#ifdef UNIX
#include <unistd.h>
#include <pwd.h>
#include <sys/types.h>
#endif
#include <locale.h>


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif


const DjVuMessageLite& (*DjVuMessageLite::create)(void) = 
  DjVuMessageLite::create_lite; 

static const char *failed_to_parse_XML=
  ERR_MSG("DjVuMessage.failed_to_parse_XML");
static const char *unrecognized=
  ERR_MSG("DjVuMessage.Unrecognized");
static const char *uparameter=
  ERR_MSG("DjVuMessage.Parameter");
#ifdef LIZARDTECH_1_800_NUMBER
static const char unrecognized_default[] =
  "** Unrecognized DjVu Message: [Contact LizardTech at " 
  LIZARDTECH_1_800_NUMBER " \n"
  "\t** Message name:  %1!s!";
#else
static const char unrecognized_default[] =
  "** Unrecognized DjVu Message:\n"
  "\t** Message name:  %1!s!";
#endif
static const char uparameter_default[] = 
  "\t   Parameter: %1!s!";
static const char failed_to_parse_XML_default[]=
  "Failed to parse XML message file:&#10;&#09;&apos;%1!s!&apos;.";

static const char namestring[]="name";
static const char valuestring[]="value";
static const char numberstring[]="number";
static const char bodystring[]="BODY";
static const char messagestring[]="MESSAGE";

namespace {
// The protected accessor and the deferred loader share one FIFO.
// An explicit argument enqueues a stream, even if its GP is empty.
GPList<ByteStream> &pending_catalogues(const GP<ByteStream> *addition = nullptr)
{
  static GPList<ByteStream> streams;
  if (addition)
    streams.append(*addition);
  return streams;
}

// Remove the head only after successful parsing. Fetch the next head
// afresh so that streams queued during the callback are included.
template<class Load>
void load_pending_catalogues(GPList<ByteStream> &streams, Load load)
{
  while (GPosition pos = streams.firstpos())
    {
      load(streams[pos]);
      streams.del(pos);
    }
}
}

GPList<ByteStream> &
DjVuMessageLite::getByteStream(void)
{
  return pending_catalogues();
}

GP<DjVuMessageLite> &
DjVuMessageLite::getDjVuMessageLite(void)
{
  // The message catalogue is reachable from DjVuFile decode threads, which
  // report errors through DjVuMessageLite::LookUp.  A function-local static
  // would be destroyed by exit() while such a thread is still running, and the
  // thread would then read a freed message map.  Never destroy it.
  static GP<DjVuMessageLite> &message = *(new GP<DjVuMessageLite>);
  return message;
}

void
DjVuMessageLite::AddByteStreamLater(const GP<ByteStream> &bs)
{
  pending_catalogues(&bs);
}

const DjVuMessageLite &
DjVuMessageLite::create_lite(void)
{
  GP<DjVuMessageLite> &message = getDjVuMessageLite();
  if (!message)
    message = new DjVuMessageLite;
  load_pending_catalogues(getByteStream(), [&](const GP<ByteStream> &stream) {
    message->AddByteStream(stream);
  });
  return *message;
}

// Constructor
DjVuMessageLite::DjVuMessageLite( void ) {}

// Destructor
DjVuMessageLite::~DjVuMessageLite( ) {}


void
DjVuMessageLite::perror( const GUTF8String & MessageList )
{
  DjVuPrintErrorUTF8("%s\n",(const char *)DjVuMessageLite::LookUpUTF8(MessageList));
}


//  Expands message lists by looking up the message IDs and inserting
//  arguments into the retrieved messages.
//  N.B. The resulting string may be encoded in UTF-8 format (ISO 10646-1 Annex R)
//       and SHOULD NOT BE ASSUMED TO BE ASCII.
GUTF8String
DjVuMessageLite::LookUp( const GUTF8String & MessageList ) const
{
//  DEBUG_MSG( "========== DjVuMessageLite::LookUp ==========\n" <<
//             MessageList <<
//             "\n========== DjVuMessageLite::LookUp ==========\n" );
  GUTF8String result;                       // Result string; begins empty
  if(errors.length())
  {
    const GUTF8String err1(errors);
    (const_cast<GUTF8String &>(errors)).empty();
    result=LookUp(err1)+"\n";
  }

  int start = 0;                            // Beginning of next message
  int end = MessageList.length();           // End of the message string

  //  Isolate single messages and process them
  while( start < end )
  {
    if( MessageList[start] == '\n' )
    {
      result += MessageList[start++];       // move the newline to the result
                                            // and advance to the next message
    }
    else
    {
      //  Find the end of the next message and process it
      int next_ending = MessageList.search((unsigned long)'\n', start);
      if( next_ending < 0 )
        next_ending = end;
      result += LookUpSingle( MessageList.substr(start, next_ending-start) );
      //  Advance to the next message
      start = next_ending;
    }
  }

  //  All done 
  return result;
}


// ------------------------------------------------------------------
// Field descriptions
//
// A message text contains field descriptions of the form '%N!body!'
// where N is a decimal position indicator selecting one of the
// arguments, and body is a conversion specification that is passed to
// snprintf(3) after a percent sign has been prepended.  The routines
// below check a body before it reaches snprintf.  Only the conversions
// effectively used by the message files are accepted; in particular
// '%n' can never be accepted because it would write through one of the
// arguments.  Widths and precisions are bounded so that a message file
// cannot request an arbitrarily large output.

#define MSG_MAX_FIELD 512   /* largest accepted width or precision */

// Consume all digits even after the bound is reached. The following
// character still has to be checked as part of the conversion.
static int
field_size(const GUTF8String &body, int &i)
{
  const int len = body.length();
  int value = 0;
  while (i < len && isdigit((unsigned char)body[i])) {
    if (value < MSG_MAX_FIELD)
      value = value * 10 + (body[i] - '0');
    if (value > MSG_MAX_FIELD)
      value = MSG_MAX_FIELD;
    ++i;
  }
  return value;
}

//  Checks that 'body' is a well formed conversion specification.
//  Returns the conversion character, or 0 when the body must not be
//  given to snprintf.  Argument 'format' receives the corresponding
//  snprintf format string, with bounded width and precision.
static char
check_body(const GUTF8String &body, GUTF8String &format)
{
  const int len = body.length();
  int i = 0;
  //  Flags
  while (i < len && body[i] && strchr("-+ #0", (unsigned char)body[i]))
    i += 1;
  const GUTF8String flags = body.substr(0, i);
  const int width_start = i;
  const int width = field_size(body, i);
  const bool has_width = i != width_start;
  int precision = -1;
  if (i < len && body[i] == '.') {
    ++i;
    precision = field_size(body, i);
  }
  //  Exactly one conversion character, taken from the accepted set.
  //  Anything else -- a length modifier, a second conversion
  //  character, the 'n' conversion, a stray character -- is rejected.
  if (i != len - 1)
    return 0;
  const char conv = body[i];
  if (!conv || !strchr("diuoxXfges", conv))
    return 0;
  //  Rebuild the format string from the parsed elements so that the
  //  bounds applied above cannot be bypassed.
  format = "%" + flags;
  if (has_width)
    format += GUTF8String(width);
  if (precision >= 0)
    format += "." + GUTF8String(precision);
  format += conv;
  return conv;
}

//  Reports a conversion specification that could not be validated.
static void
warn_bad_body(const GUTF8String &body)
{
  fprintf(stderr, "DjVuMessage: malformed field description '%s!'\n",
          (const char *)body);
}

//  Formats 'arg' according to a validated conversion specification.
//  Returns 0 when the argument cannot be interpreted as required by
//  the conversion character; the caller then uses the argument verbatim.
static int
render_body(const GUTF8String &format, const char conv,
            const GUTF8String &arg, GUTF8String &result)
{
  const char * const fmt = (const char *)format;
  switch (conv) {
    case 'd': case 'i':
      result.format(fmt, arg.toInt());
      return 1;
    case 'u': case 'o': case 'x': case 'X':
      result.format(fmt, (unsigned int)arg.toInt());
      return 1;
    case 'f': case 'g': case 'e': {
      int endpos = -1;
      const double value = arg.toDouble(0, endpos);
      if (endpos < 0)
        return 0;
      result.format(fmt, value);
      return 1;
    }
    default: /* 's' */
      result.format(fmt, (const char *)arg);
      return 1;
  }
}

// Parse the part after '%'. An incomplete field leaves its percent
// sign literal, so scanning can continue at the next character.
static int
field_end(const GUTF8String &text, int &i, long &index)
{
  const int len = text.length();
  const int start = i;
  index = 0;
  while (i < len && isdigit((unsigned char)text[i])) {
    if (index < 1000000)
      index = index * 10 + (text[i] - '0');
    ++i;
  }
  if (i == start || i >= len || text[i] != '!')
    return -1;
  return text.search('!', i + 1);
}

//  Scans 'text' once from left to right and copies it to 'result',
//  replacing each field description by the argument selected by its
//  position indicator.  Index 0 selects 'msg_number'; index N selects
//  args[N-1].  Substituted text is copied to the result and is never
//  scanned again, so that an argument cannot introduce a new field
//  description, whatever it contains.  A field description that
//  selects an argument which was not supplied is copied verbatim, as
//  was done previously.  Array 'used' receives one byte per argument,
//  set to one when the argument has been used.
static void
substitute_fields(const GUTF8String &text,
                  const DArray<GUTF8String> &args, const int count,
                  const GUTF8String &msg_number,
                  GUTF8String &result, DArray<char> &used)
{
  result.empty();
  used.resize(count - 1);
  for (int i = 0; i < count; i++)
    used[i] = 0;
  const int len = text.length();
  int pos = 0;
  while (pos < len) {
    const int pct = text.search('%', pos);
    if (pct < 0) {
      result += text.substr(pos, len - pos);
      break;
    }
    if (pct > pos)
      result += text.substr(pos, pct - pos);
    //  A field description is '%', decimal digits, '!', body, '!'
    int i = pct + 1;
    long index;
    const int body_end = field_end(text, i, index);
    if (body_end < 0) {
      result += '%';
      pos = pct + 1;
      continue;
    }
    //  Select the argument designated by the position indicator
    const GUTF8String *argp = 0;
    if (index == 0)
      argp = &msg_number;
    else if (index >= 1 && index <= count)
      argp = &args[(int)index - 1];
    if (! argp) {
      result += text.substr(pct, body_end + 1 - pct);
      pos = body_end + 1;
      continue;
    }
    //  Format the argument, or use it verbatim when the message file
    //  contains a conversion specification we do not accept.
    const GUTF8String body = text.substr(i + 1, body_end - i - 1);
    GUTF8String format;
    GUTF8String value;
    const char conv = check_body(body, format);
    if (! conv) {
      warn_bad_body(body);
      value = *argp;
    } else if (! render_body(format, conv, *argp, value)) {
      value = *argp;
    }
    result += value;
    if (index >= 1)
      used[(int)index - 1] = 1;
    pos = body_end + 1;
  }
}


typedef GMap<GUTF8String,GP<lt_XMLTags> > MessageCatalogue;

// The inline value takes precedence over text in the body of the tag.
static GUTF8String
message_value(const lt_XMLTags &tag)
{
  const auto &args = tag.get_args();
  GPosition value = args.contains(valuestring);
  if (value)
    return args[value];

  const GUTF8String &raw = tag.get_raw();
  const int newline = raw.search((unsigned long)'\n', 0);
  const int first = raw.nextNonSpace(0);
  const int end = raw.firstEndSpace(0);
  if (newline < 0 || first < 0 || first < newline)
    return raw.substr(0, end).fromEscaped();
  return raw.substr(newline+1, end-newline-1).fromEscaped();
}

static void
lookup_entry(const MessageCatalogue &catalogue, GUTF8String msgID,
             GUTF8String &text, GUTF8String &number)
{
  if (catalogue.isempty())
    return;
#if HAS_CTRL_C_IN_ERR_MSG
    int start = 0;
    while (msgID[start] == '\003')
      start ++;
    if (start > 0)
      msgID = msgID.substr(start, msgID.length() - start);
#endif
  GPosition pos = catalogue.contains(msgID);
  if (!pos)
    return;
  const GP<lt_XMLTags> tag = catalogue[pos];
  text = message_value(*tag);
  const auto &args = tag->get_args();
  GPosition index = args.contains(numberstring);
  if (index)
    number = args[index];
}

static GUTF8String
format_message(const MessageCatalogue &catalogue, const GUTF8String &Single_Message,
               int ending_posn, const GUTF8String &msg_text, const GUTF8String &msg_number)
{
  //  Split the parameters.  A tab introduces a plain argument, which
  //  extends to the next tab or to the end of the string.
  const unsigned int total = Single_Message.length();
  DArray<GUTF8String> args;
  int count = 0;
  while( (unsigned int)ending_posn < total )
  {
    const int start_posn = ending_posn+1;
    ending_posn = Single_Message.search('\t',start_posn);
    if( ending_posn < 0 )
      ending_posn = total;
    args.touch(count);
    args[count] = Single_Message.substr(start_posn, ending_posn-start_posn);
    count += 1;
  }

  //  Substitute the arguments and the message number in a single pass.
  GUTF8String result;
  DArray<char> used;
  substitute_fields(msg_text, args, count, msg_number, result, used);

  //  Report the arguments that the message did not mention, so that
  //  information will not be lost.  The argument is substituted into
  //  the parameter line and is never parsed, so that an argument
  //  cannot select another message name.
  for (int i = 1; i < count; i++)
  {
    if (used[i])
      continue;
    GUTF8String ptext;
    GUTF8String pnumber;
    lookup_entry(catalogue, uparameter, ptext, pnumber);
    if (! ptext.length())
      ptext = uparameter_default;
    DArray<GUTF8String> one;
    one.touch(0);
    one[0] = args[i];
    GUTF8String line;
    DArray<char> dummy;
    substitute_fields(ptext, one, 1, pnumber, line, dummy);
    result += "\n" + line;
  }

  return result;
}


// Expands a single message and inserts the arguments. Single_Message
// contains no separators (newlines), but includes all the parameters
// separated by tabs.
GUTF8String
DjVuMessageLite::LookUpSingle( const GUTF8String &Single_Message ) const
{
#if HAS_CTRL_C_IN_ERR_MSG
  if (Single_Message[0] != '\003')
    return Single_Message;
#endif
  //  Isolate the message ID and get the corresponding message text
  int ending_posn = Single_Message.search('\t');
  if( ending_posn < 0 )
    ending_posn = Single_Message.length();
  GUTF8String msg_text;
  GUTF8String msg_number;
  const GUTF8String message=Single_Message.substr(0,ending_posn);
  LookUpID( message, msg_text, msg_number );

  //  Check whether we found anything
  if( !msg_text.length())
  {
    if(message == unrecognized)
    {
      msg_text = unrecognized_default;
    }else if(message == uparameter)
    {
      msg_text = uparameter_default;
    }else if(message == failed_to_parse_XML)
    {
      msg_text = failed_to_parse_XML_default;
    }else
    {
      return LookUpSingle(unrecognized + ("\t" + Single_Message));
    }
  }

  return format_message(Map, Single_Message, ending_posn, msg_text, msg_number);
}

void
DjVuMessageLite::LookUpID(const GUTF8String &id, GUTF8String &text,
                          GUTF8String &number) const
{
  lookup_entry(Map, id, text, number);
}


//  A C function to perform a message lookup. Arguments are a buffer to received the
//  translated message, a buffer size (bytes), and a message_list. The translated
//  result is returned in msg_buffer encoded in UTF-8. In case of error, msg_buffer is
//  empty (i.e., msg_buffer[0] == '\0').
void 
DjVuMessageLite_LookUp( char *msg_buffer, const unsigned int buffer_size, const char *message )
{
  GUTF8String converted = DjVuMessageLite::LookUpUTF8( message );
  if( converted.length() >= buffer_size )
    msg_buffer[0] = '\0';
  else
    strcpy( msg_buffer, converted );
}

static void
load_catalogue(const GP<ByteStream> &bs, MessageCatalogue &catalogue)
{
  const GP<lt_XMLTags> root = lt_XMLTags::create(bs);
  const GPList<lt_XMLTags> bodies = root->get_Tags(bodystring);
  if (!bodies.isempty())
    lt_XMLTags::get_Maps(messagestring, namestring, bodies, catalogue);
}

void
DjVuMessageLite::AddByteStream(const GP<ByteStream> &bs)
{
  load_catalogue(bs, Map);
}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

void
DjVuWriteError( const char *message )
{
  G_TRY {
    GP<ByteStream> errout = ByteStream::get_stderr();
    if (errout)
      {
        const GUTF8String external = DjVuMessageLite::LookUpUTF8( message );
        errout->writestring(external+"\n");
      }
    // Need to catch all exceptions because these might be 
    // called from an outer exception handler (with prejudice)
  } G_CATCH_ALL { } G_ENDCATCH;
}

void
DjVuWriteMessage( const char *message )
{
  G_TRY {
    GP<ByteStream> strout = ByteStream::get_stdout();
    if (strout)
      {
        const GUTF8String external = DjVuMessageLite::LookUpUTF8( message );
        strout->writestring(external+"\n");
      }
    // Need to catch all exceptions because these might be 
    // called from an outer exception handler (with prejudice)
  } G_CATCH_ALL { } G_ENDCATCH;
}

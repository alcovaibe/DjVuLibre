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

#include "UnicodeByteStream.h"
#include "ByteStream.h"
#include "TextCodec.h"
#include "XMLTags.h"


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif

UnicodeByteStream::UnicodeByteStream(const UnicodeByteStream &uni)
: bs(uni.bs), buffer(uni.buffer), bufferpos(uni.bufferpos), linesread(0)
{
  startpos=bs->tell();
}

UnicodeByteStream::UnicodeByteStream(
  GP<ByteStream> ibs,const GStringRep::EncodeType et)
: bs(ibs), bufferpos(0), linesread(0)
{
  buffer=GUTF8String::create(0,0,et);
  startpos=bs->tell();
}

UnicodeByteStream::~UnicodeByteStream()
{}

static int
CountLines(const GUTF8String &str)
{
  int retval=0;
  static const unsigned long lf='\n';
  for(int pos=0;(pos=str.search(lf,pos)+1)>0;++retval)
    EMPTY_LOOP;
  return retval;
}

void
UnicodeByteStream::set_encodetype(const GStringRep::EncodeType et)
{
  bs->seek(startpos,SEEK_SET);
  linesread=0;
  bufferpos=0;
  buffer=GUTF8String::create(0,0,et);
}

void
UnicodeByteStream::set_encoding(const GUTF8String &xencoding)
{
  bs->seek(startpos,SEEK_SET);
  linesread=0;
  bufferpos=0;
  buffer=GUTF8String::create(0,0,xencoding);
}

size_t
UnicodeByteStream::read(void *buf, size_t size)
{
  if (!size) return 0;
  bufferpos=0;
  const size_t retval=bs->read(buf,size > INT_MAX ? INT_MAX : size);
  if(retval)
  {
    buffer=GUTF8String::create(
      (unsigned char const *)buf,retval,buffer.get_remainder());
  }else
  {
    buffer=GUTF8String::create(0,0,buffer.get_remainder());
  }
  return retval;
}

size_t
UnicodeByteStream::write(const void *buf, size_t size)
{
  buffer=GUTF8String::create(0,0,buffer.get_remainder());
  bufferpos=buffer.length();
  return bs->write(buf,size);
}

long 
UnicodeByteStream::tell(void) const
{
  return bs->tell();
}

UnicodeByteStream & 
UnicodeByteStream::operator=(UnicodeByteStream &uni)
{
  bs=uni.bs;
  bufferpos=uni.bufferpos;
  buffer=uni.buffer;
  return *this;
}

int 
UnicodeByteStream::seek
(long offset, int whence, bool nothrow)
{
  int retval=bs->seek(offset,whence,nothrow);
  buffer=GUTF8String::create(0,0,buffer.get_remainder());
  bufferpos=buffer.length();
  return retval;
}

void 
UnicodeByteStream::flush(void)
{
  bs->flush();
  buffer=GUTF8String::create(0,0,buffer.get_remainder());
  bufferpos=buffer.length();
}



namespace {
// Limit byte counts without returning half of a scalar. When the very
// first character exceeds the limit, return it whole to make progress.
int line_end(const GUTF8String &s, int start, int end, size_t room, bool first)
{
  if (size_t(end-start) <= room) return end;
  int i = start + int(room);
  const char *data = s;
  while (i > start && (data[i] & 0xc0) == 0x80) --i;
  if (i == start && first)
    do { ++i; } while (i < end && (data[i] & 0xc0) == 0x80);
  return i;
}

int separator(unsigned long stopat, unsigned char *bytes)
{
  if (!stopat || stopat > 0x10ffff || !TextCodec::scalar(stopat)) return 0;
  unsigned char *end = GStringRep::UCS4toUTF8(stopat, bytes);
  *end = 0;
  return end-bytes;
}
}

GUTF8String
UnicodeByteStream::gets(size_t limit, unsigned long stopat, bool inclusive)
{
  GUTF8String answer;
  unsigned char delim[5];
  const int width = separator(stopat, delim);
  const size_t block = 32768;
  if (!limit) limit = INT_MAX;
  char *data;
  GPBuffer<char> storage(data);
  for (;;)
    {
      if (bufferpos >= (int)buffer.length())
        {
          if (!data) storage.resize(block);
          const size_t count = read(data, block);
          if (!count && !buffer.length()) break;
          if (!buffer.length()) continue;
        }
      const int stop = width ? buffer.search((const char *)delim, bufferpos) : -1;
      const int end = stop < 0 ? (int)buffer.length() : stop+(inclusive ? width : 0);
      const int cut = line_end(buffer, bufferpos, end, limit-answer.length(),
                               !answer.length());
      if (cut > bufferpos)
        answer += buffer.substr(bufferpos, cut-bufferpos);
      bufferpos = cut;
      if (stop >= 0 || cut < end || answer.length() >= limit) break;
    }
  linesread += CountLines(answer);
  return answer;
}

XMLByteStream::XMLByteStream(UnicodeByteStream &uni)
: UnicodeByteStream(uni) {}

XMLByteStream::XMLByteStream(GP<ByteStream> &ibs) 
: UnicodeByteStream(ibs,GStringRep::XOTHER)
{}

GP<XMLByteStream>
XMLByteStream::create(GP<ByteStream> ibs) 
{
  XMLByteStream *xml=new XMLByteStream(ibs);
  GP<XMLByteStream> retval=xml;
  xml->init();
  return retval;
}

// XML signatures are useful even when there is no byte order mark. The
// four-byte forms must be checked before either of the UTF-16 forms.
static GStringRep::EncodeType
xml_order(const unsigned char *p, unsigned int n)
{
  if (n == 4)
    {
      if (!memcmp(p, "\0\0\0<", 4)) return GStringRep::XUCS4BE;
      if (!memcmp(p, "<\0\0\0", 4)) return GStringRep::XUCS4LE;
      if (!memcmp(p, "\0\0<\0", 4)) return GStringRep::XUCS4_2143;
      if (!memcmp(p, "\0<\0\0", 4)) return GStringRep::XUCS4_3412;
      if (!memcmp(p, "\x4c\x6f\xa7\x94", 4)) return GStringRep::XEBCDIC;
    }
  if (n >= 2 && !p[0] && p[1] == '<') return GStringRep::XUTF16BE;
  if (n >= 2 && p[0] == '<' && !p[1]) return GStringRep::XUTF16LE;
  return GStringRep::XUTF8;
}

// Read only the declaration before selecting an ASCII-compatible legacy
// encoding. This also works for a stream which cannot rewind.
static GUTF8String
xml_declaration(ByteStream &bs, const unsigned char *prefix)
{
  GP<ByteStream> header = ByteStream::create();
  header->writall(prefix, 4);
  unsigned char c;
  while (bs.read(&c, 1))
    {
      header->write8(c);
      if (c == '>') break;
    }
  header->seek(0);
  const GUTF8String text = header->getAsUTF8();
  GUTF8String label;
  if (text.length() > 5 && text[4] == 'l' && strchr(" \t\r\n", text[5]))
    {
      GMap<GUTF8String,GUTF8String> attributes;
      lt_XMLTags::ParseValues((const char *)text+5, attributes);
      const GPosition position = attributes.contains("encoding");
      if (position) label = attributes[position];
    }
  return GUTF8String::create((const char *)text, text.length(), GStringRep::XUTF8, label);
}

void
XMLByteStream::init(void)
{
  unsigned char buf[4] = {};
  const unsigned int size = bs->readall(buf, sizeof(buf));
  GStringRep::EncodeType type = xml_order(buf, size);
  const int skip = TextCodec::mark(buf, size, type, true);
  startpos += skip;
  bufferpos = 0;
  if (size == 4 && !memcmp(buf, "<?xm", 4))
    buffer = xml_declaration(*bs, buf);
  else
    buffer = GUTF8String::create(buf, size, type);
}

XMLByteStream::~XMLByteStream()
{}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

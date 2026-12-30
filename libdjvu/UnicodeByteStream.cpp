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
#include "GException.h"


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif

// XML documents are required to be UTF-8 encoded.  A leading UTF-8
// byte order mark (EF BB BF) is silently discarded.  Any other
// encoding -- UTF-16, UCS-4, EBCDIC, or a legacy code page declared
// in the XML prolog -- is rejected with an exception.  This is the
// single place where the encoding of an XML document is decided; the
// rest of the library only ever sees UTF-8.

UnicodeByteStream::UnicodeByteStream(const UnicodeByteStream &uni)
: bs(uni.bs), buffer(uni.buffer), bufferpos(uni.bufferpos), linesread(0)
{
  startpos=bs->tell();
}

UnicodeByteStream::UnicodeByteStream(GP<ByteStream> ibs)
: bs(ibs), bufferpos(0), linesread(0)
{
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
UnicodeByteStream::set_encoding(const GUTF8String &xencoding)
{
  // The document declares an encoding in its prolog.  Only UTF-8
  // (and the ASCII subset) is accepted.  Anything else is rejected
  // rather than transcoded.
  const GUTF8String e=xencoding.upcase();
  if(e != "UTF-8" && e != "UTF8" && e != "US-ASCII" && e != "ASCII")
  {
    GUTF8String mesg;
    mesg.format("XML document is not UTF-8 encoded (declared encoding '%s').",
                (const char *)xencoding);
    G_THROW(mesg);
  }
  seek(startpos,SEEK_SET);
  bufferpos=0;
  buffer=GUTF8String();
}

size_t
UnicodeByteStream::read(void *buf, size_t size)
{
  bufferpos=0;
  const int retval=bs->read(buf,size);
  if(retval)
  {
    buffer=GUTF8String((const char*)buf,(unsigned int)retval);
  }else
  {
    buffer=GUTF8String();
  }
  return retval;
}

size_t
UnicodeByteStream::write(const void *buf, size_t size)
{
  bufferpos=0;
  buffer=GUTF8String();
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
  bufferpos=0;
  buffer=GUTF8String();
  return retval;
}

void 
UnicodeByteStream::flush(void)
{
  bs->flush();
  bufferpos=0;
  buffer=GUTF8String();
}



GUTF8String
UnicodeByteStream::gets(
  size_t const t,unsigned long const stopat,bool const inclusive)
{
  GUTF8String retval;
  unsigned int len=buffer.length()-bufferpos;
  if(!len)
  {
    int i;
    char *buf;
  	static const size_t bufsize=327680;
    GPBuffer<char> gbuf(buf,bufsize);
    while((i=read(buf,bufsize)>0))
    {
      if((len=buffer.length()-bufferpos))
        break;
    }
  }
  if(len)
  {
    int i=buffer.search((char)stopat,bufferpos);
    if(i>=0)
    {
      if(inclusive)
      {
        ++i;
      }
      if(t&&(i>(int)t+bufferpos))
      {
        i=t+bufferpos;
      }
      if(i>bufferpos)
      {
        retval=buffer.substr(bufferpos,i-bufferpos);
      }
      bufferpos=i;
      linesread+=CountLines(retval);
    }else
    {
      retval=buffer.substr(bufferpos,len);
      bufferpos=buffer.length();
      linesread+=CountLines(retval);
      retval+=gets(t?(t-(i-bufferpos)):0,stopat,inclusive);
    }
  }
  return retval;
}

XMLByteStream::XMLByteStream(UnicodeByteStream &uni)
: UnicodeByteStream(uni) {}

XMLByteStream::XMLByteStream(GP<ByteStream> &ibs) 
: UnicodeByteStream(ibs)
{}

GP<XMLByteStream>
XMLByteStream::create(GP<ByteStream> ibs) 
{
  XMLByteStream *xml=new XMLByteStream(ibs);
  GP<XMLByteStream> retval=xml;
  xml->init();
  return retval;
}

void
XMLByteStream::init(void)
{
  // Inspect the first four bytes to detect the document encoding.
  // A UTF-8 document (with or without a UTF-8 BOM) is accepted; the
  // BOM is discarded.  Every other encoding is rejected.  The
  // detection mirrors the byte patterns used by the XML specification
  // to identify UTF-16 and UCS-4 documents that lack a BOM.
  unsigned char buf[4] = {0,0,0,0};
  GP<ByteStream> ibs=bs;
  bufferpos=0;
  const size_t n=bs->readall(buf,sizeof(buf));
  const unsigned int i=(n>=2)?((buf[0]<<8)+buf[1]):0;
  switch(i)
  {
    case 0x0000:
    {
      // 00 00 xx xx : UCS-4 big-endian family, or a UCS-4 BOM.
      G_THROW("XML document is not UTF-8 encoded (UCS-4 detected).");
      break;
    }
    case 0x003C:
    {
      // 00 3C xx xx : UCS-4 (3412) or UTF-16 big-endian '<'.
      G_THROW("XML document is not UTF-8 encoded (UTF-16/UCS-4 detected).");
      break;
    }
    case 0x3C00:
    {
      // 3C 00 xx xx : UCS-4 little-endian or UTF-16 little-endian '<'.
      G_THROW("XML document is not UTF-8 encoded (UTF-16/UCS-4 detected).");
      break;
    }
    case 0x4C6F:
    {
      // 4C 6F : 'L' 'o' in EBCDIC, the start of an EBCDIC prolog.
      const unsigned int j=(n>=4)?((buf[2]<<8)+buf[3]):0;
      if(j == 0xA794)
        G_THROW("XML document is not UTF-8 encoded (EBCDIC detected).");
      buffer=GUTF8String((const char*)buf,(unsigned int)n);
      break;
    }
    case 0xFFFE:
    {
      // FF FE : UTF-16 little-endian (or UCS-4 LE) BOM.
      G_THROW("XML document is not UTF-8 encoded (UTF-16/UCS-4 BOM).");
      break;
    }
    case 0xFEFF:
    {
      // FE FF : UTF-16 big-endian BOM.
      G_THROW("XML document is not UTF-8 encoded (UTF-16 BOM).");
      break;
    }
    case 0xEFBB:
    {
      // EF BB BF : UTF-8 BOM.  Discard it and keep the rest.
      if(n>=3 && buf[2] == 0xBF)
      {
        buffer=GUTF8String((const char*)buf+3,(unsigned int)(n-3));
        startpos+=3;
      }else
      {
        buffer=GUTF8String((const char*)buf,(unsigned int)n);
      }
      break;
    }
    case 0x3C3F: // "<?" : a normal UTF-8 prolog
    default:
    {
      buffer=GUTF8String((const char*)buf,(unsigned int)n);
      break;
    }
  }
  bs=ibs;
}

XMLByteStream::~XMLByteStream()
{}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

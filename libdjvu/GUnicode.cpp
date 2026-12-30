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

#include "GString.h"

#include <stddef.h>

#if HAS_ICONV
#include <iconv.h>
#endif

#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif

// A zero size with a known encoding is also used to probe a mark.
static unsigned int
leading_zero_mark(const unsigned char *buf, unsigned int size, GStringRep::EncodeType &type)
{
  if (size < 4 && (size || (type != GStringRep::XUCS4BE && type != GStringRep::XUCS4_2143)))
    return 0;
  if (buf[2] == 0xfe && buf[3] == 0xff)
    type = GStringRep::XUCS4BE;
  else if (buf[2] == 0xff && buf[3] == 0xfe)
    type = GStringRep::XUCS4_2143;
  else
    return 0;
  return 4;
}

static unsigned int
mark_length(const unsigned char *buf, unsigned int size, GStringRep::EncodeType &type)
{
  const unsigned int prefix = (buf[0] << 8) | buf[1];
  switch (prefix)
    {
    case 0:
      return leading_zero_mark(buf, size, type);
    case 0xfffe:
    case 0xfeff:
      {
        const GStringRep::EncodeType wide =
          prefix == 0xfffe ? GStringRep::XUCS4LE : GStringRep::XUCS4_3412;
        if ((size >= 4 || (!size && type == wide)) && !buf[2] && !buf[3])
          {
            type = wide;
            return 4;
          }
        // Both short marks historically select LE in this interface.
        type = GStringRep::XUTF16LE;
        return 2;
      }
    case 0xefbb:
      if ((size >= 3 || (!size && type == GStringRep::XUTF8)) && buf[2] == 0xbf)
        {
          type = GStringRep::XUTF8;
          return 3;
        }
      break;
    }
  return 0;
}

static const void *
checkmarks(const void *input, unsigned int &size, GStringRep::EncodeType &type)
{
  const unsigned char *buf = static_cast<const unsigned char *>(input);
  if (!buf || (size < 2 && (size || type == GStringRep::XOTHER)))
    return input;
  const unsigned int length = mark_length(buf, size, type);
  if (!length)
    return input;
  if (!size)
    return buf + length;
  // Preserve the bounded API's mark handling. A marked buffer sets the
  // encoding for the next call through get_remainder().
  static const unsigned char empty = 0;
  size = 0;
  return &empty;
}

class GStringRep::Unicode : public GStringRep::UTF8
{
public:
  GP<GStringRep> encoding;
  EncodeType encodetype;
  void *remainder;
  GPBufferBase gremainder;
public:
  Unicode(void);
  /// virtual destructor.
  ~Unicode() override;

  static GP<GStringRep> create(const unsigned int sz);
  static GP<GStringRep> create(void const * const buf, unsigned int bufsize,
                               const EncodeType, const GP<GStringRep> &encoding);
  static GP<GStringRep> create( void const * const buf,
    unsigned int size, const EncodeType encodetype );
  static GP<GStringRep> create( void const * const buf,
    const unsigned int size, GP<GStringRep> encoding );
  static GP<GStringRep> create( void const * const buf,
    const unsigned int size, const GP<Unicode> &remainder );

protected:
  void set_remainder( void const * const buf, const unsigned int size,
    const EncodeType encodetype ) override;
  void set_remainder( void const * const buf, const unsigned int size,
    const GP<GStringRep> &encoding ) override;
  void set_remainder( const GP<Unicode> &remainder ) override;
  GP<Unicode> get_remainder(void) const override;
};
// static uint32_t UTF8toUCS4(unsigned char const *&,void const * const);
static uint32_t xUTF16toUCS4(uint16_t const *&s,void const * const);
static uint32_t UTF16BEtoUCS4(unsigned char const *&s,void const * const);
static uint32_t UTF16LEtoUCS4(unsigned char const *&s,void const * const);
static uint32_t UCS4BEtoUCS4(unsigned char const *&s,void const * const);
static uint32_t UCS4LEtoUCS4(unsigned char const *&s,void const * const);
static uint32_t UCS4_3412toUCS4(unsigned char const *&s,void const * const);
static uint32_t UCS4_2143toUCS4(unsigned char const *&s,void const * const);

GP<GStringRep>
GStringRep::Unicode::create(const unsigned int sz)
{
  GP<GStringRep> gaddr;
  if (sz > 0)
  {
    GStringRep *addr;
    gaddr=(addr=new GStringRep::Unicode);
    addr->data=(char *)(::operator new(sz+1));
    addr->size = sz;
    addr->data[sz] = 0;
  }
  return gaddr;
}

GStringRep::Unicode::Unicode(void)
: encodetype(XUTF8), gremainder(remainder,0,1) {}

GStringRep::Unicode::~Unicode() {}

GP<GStringRep>
GStringRep::Unicode::create(
  void const * const xbuf,
  unsigned int bufsize,
  const EncodeType t,
  const GP<GStringRep> &encoding)
{
  return (encoding->size)
    ?create(xbuf,bufsize,encoding)
    :create(xbuf,bufsize,t);
}

GP<GStringRep>
GStringRep::Unicode::create(
  void const * const xbuf,
  const unsigned int bufsize,
  const GP<Unicode> &xremainder )
{
  Unicode *r=xremainder;
  GP<GStringRep> retval;
  if(r)
  {
    const int s=r->gremainder;
    if(xbuf && bufsize)
    {
      if(s)
      {
        void *buf;
        GPBufferBase gbuf(buf,s+bufsize,1);
        memcpy(buf,r->remainder,s);
        memcpy((void *)((size_t)buf+s),xbuf,bufsize);
        retval=((r->encoding)
          ?create(buf,s+bufsize,r->encoding)
          :create(buf,s+bufsize,r->encodetype));
      }else
      {
        retval=((r->encoding)
          ?create(xbuf,bufsize,r->encoding)
          :create(xbuf,bufsize,r->encodetype));
      }
    }else if(s)
	{
      void *buf;
      GPBufferBase gbuf(buf,s,1);
      memcpy(buf,r->remainder,s);
      retval=((r->encoding)
        ?create(buf,s,r->encoding)
        :create(buf,s,r->encodetype));
	}else
    {
      retval=((r->encoding)
        ?create(0,0,r->encoding)
        :create(0,0,r->encodetype));
    }
  }else
  {
    retval=create(xbuf,bufsize,XUTF8);
  }
  return retval;
}

#if HAS_ICONV
/* This template works around incompatible iconv protoypes */
template<typename _T> inline size_t 
iconv_adaptor(size_t(*iconv_func)(iconv_t, _T, size_t *, char**, size_t*),
              iconv_t cd, char **inbuf, size_t *inbytesleft,
              char **outbuf, size_t *outbytesleft)
{
  return iconv_func (cd, (_T)inbuf, inbytesleft, outbuf, outbytesleft);
}

static const unsigned char *
encoded_end(const unsigned char *data, unsigned int size)
{
  const unsigned char *end = data + size;
  while (data < end && *data)
    ++data;
  return data;
}
#endif

// Keep built-in aliases independent of the host iconv implementation.
static GStringRep::EncodeType
named_encoding(const GStringRep &name)
{
  if (!name.cmp("UTF8") || !name.cmp("UTF-8"))
    return GStringRep::XUTF8;
  if (!name.cmp("UTF16") || !name.cmp("UTF-16") ||
      !name.cmp("UCS2") || !name.cmp("UCS-2"))
    return GStringRep::XUTF16;
  if (!name.cmp("UCS4") || !name.cmp("UCS-4"))
    return GStringRep::XUCS4;
  return GStringRep::XOTHER;
}

GP<GStringRep>
GStringRep::Unicode::create(
  void const * const xbuf,
  unsigned int bufsize,
  GP<GStringRep> encoding)
{
  GP<GStringRep> retval;
  GStringRep *e=encoding;
  if(e)
  {
    e=(encoding=e->upcase());
  }
  if (!e || !e->size)
    return create(xbuf, bufsize, XOTHER);
  const EncodeType type = named_encoding(*e);
  if (type != XOTHER)
    return create(xbuf, bufsize, type);
#if HAS_ICONV
  EncodeType t=XOTHER;
  void const * const buf=checkmarks(xbuf,bufsize,t);
  if(t != XOTHER)
  {
    retval=create(xbuf,bufsize,t);
  }else if(buf && bufsize)
  {
    const unsigned char *ptr = static_cast<const unsigned char *>(buf);
    const unsigned char *eptr = encoded_end(ptr, bufsize);
    if (ptr != eptr)
    {
      iconv_t cv=iconv_open("UTF-8",(const char *)e);
      if(cv == (iconv_t)(-1))
      {
        const int i=e->search('-');
        if(i>=0)
        {
          cv=iconv_open("UTF-8",e->data+i+1);
        }
      }
      if(cv == (iconv_t)(-1))
      {
        retval=create(0,0,XOTHER);
      }else
      {
        size_t ptrleft=(eptr-ptr);
        char *utf8buf;
        size_t pleft=6*ptrleft+1;
        GPBuffer<char> gutf8buf(utf8buf,pleft);
        char *p=utf8buf;
        char *nptr = (char*)ptr;
        while(iconv_adaptor(iconv, cv, &nptr, &ptrleft, &p, &pleft))
          ptr = (unsigned char*)nptr;
        iconv_close(cv);
        retval=create(utf8buf,(size_t)ptr-(size_t)buf,t);
        retval->set_remainder(ptr,(size_t)eptr-(size_t)ptr,e);
      }
    }else
    {
      retval=create(0,0,XOTHER);
      retval->set_remainder(0,0,e);
    }
  }
#else
  retval=create(xbuf,bufsize,XOTHER);
#endif
  return retval;
}

// Estimate the output space and stop at the first zero input unit.
// Read whole units with memcpy because a byte buffer need not be aligned.
template<class Unit>
static unsigned int
measure_units(const unsigned char *&end, const unsigned char *limit,
              unsigned int low, unsigned int high)
{
  unsigned int capacity = 0;
  while (size_t(limit - end) >= sizeof(Unit))
    {
      Unit unit;
      memcpy(&unit, end, sizeof(unit));
      if (!unit)
        return capacity;
      capacity += unit > 0x7f ? high : low;
      end += sizeof(unit);
    }
  // An incomplete unit belongs to the continuation buffer.
  end = limit;
  return capacity;
}

static unsigned int
measure_input(const unsigned char *&end, unsigned int size, GStringRep::EncodeType type)
{
  const unsigned char *limit = end + size;
  switch (type)
    {
    case GStringRep::XUCS4:
    case GStringRep::XUCS4BE:
    case GStringRep::XUCS4LE:
    case GStringRep::XUCS4_2143:
    case GStringRep::XUCS4_3412:
      return measure_units<uint32_t>(end, limit, 1, 6);
    case GStringRep::XUTF16:
    case GStringRep::XUTF16BE:
    case GStringRep::XUTF16LE:
      return measure_units<uint16_t>(end, limit, 3, 3);
    case GStringRep::XUTF8:
      return measure_units<unsigned char>(end, limit, 1, 1);
    case GStringRep::XEBCDIC:
      return measure_units<unsigned char>(end, limit, 1, 2);
    default:
      return 0;
    }
}

typedef uint32_t (*UnicodeReader)(const unsigned char *&, const void *);

static UnicodeReader
byte_reader(GStringRep::EncodeType type)
{
  switch (type)
    {
    case GStringRep::XUCS4BE:    return UCS4BEtoUCS4;
    case GStringRep::XUCS4LE:    return UCS4LEtoUCS4;
    case GStringRep::XUCS4_2143: return UCS4_2143toUCS4;
    case GStringRep::XUCS4_3412: return UCS4_3412toUCS4;
    case GStringRep::XUTF16BE:   return UTF16BEtoUCS4;
    case GStringRep::XUTF16LE:   return UTF16LEtoUCS4;
    case GStringRep::XUTF8:      return GStringRep::UTF8toUCS4;
    default:                     return 0;
    }
}

static unsigned char *
convert_input(const unsigned char *&input, const unsigned char *end,
              GStringRep::EncodeType type, unsigned char *output)
{
  if (type == GStringRep::XUCS4)
    {
      while (size_t(end - input) >= sizeof(uint32_t))
        {
          uint32_t word;
          memcpy(&word, input, sizeof(word));
          output = GStringRep::UCS4toUTF8(word, output);
          input += sizeof(word);
        }
    }
  else if (type == GStringRep::XUTF16)
    {
      // The native UTF-16 reader has its own cursor. Preserve the byte
      // cursor used by the legacy continuation API.
      const uint16_t *words = reinterpret_cast<const uint16_t *>(input);
      while (uint32_t word = xUTF16toUCS4(words, end))
        output = GStringRep::UCS4toUTF8(word, output);
    }
  else if (type == GStringRep::XEBCDIC)
    {
      while (input < end)
        output = GStringRep::UCS4toUTF8(*input++, output);
    }
  else if (UnicodeReader read = byte_reader(type))
    {
      while (uint32_t word = read(input, end))
        output = GStringRep::UCS4toUTF8(word, output);
    }
  return output;
}

GP<GStringRep>
GStringRep::Unicode::create(const void *xbuf, unsigned int bufsize, EncodeType type)
{
  const unsigned char *input = static_cast<const unsigned char *>(checkmarks(xbuf, bufsize, type));
  const unsigned char *end = input;
  const unsigned int capacity = input && bufsize ? measure_input(end, bufsize, type) : 0;
  unsigned char *bytes;
  GPBuffer<unsigned char> storage(bytes, capacity + 1);
  const unsigned int length = capacity ? convert_input(input, end, type, bytes) - bytes : 0;
  GP<GStringRep> result = create(length ? length : 1);
  if (length)
    memcpy(result->data, bytes, length);
  result->size = length;
  result->data[length] = 0;
  result->set_remainder(input, input ? end - input : 0, type);
  return result;
}

static uint32_t
xUTF16toUCS4(uint16_t const *&s,void const * const eptr)
{
  uint32_t U=0;
  uint16_t const * const r=s+1;
  if(r <= eptr)
  {
    uint32_t const W1=s[0];
    if((W1<0xD800)||(W1>0xDFFF))
    {
      if((U=W1))
        {
          s=r;
        }
    }
    else if(W1<=0xDBFF)
      {
        uint16_t const * const rr=r+1;
        if(rr <= eptr)
          {
            uint32_t const W2=s[1];
            if(((W2>=0xDC00)&&(W2<=0xDFFF)) &&
               ((U=(0x1000+((W1&0x3ff)<<10))|(W2&0x3ff))) )
              {
                s=rr;
              }
            else
              {
                U=(unsigned int)(-1)-W1;
                s=r;
              }
          }
      }
  }
  return U;
}

static uint32_t
UTF16BEtoUCS4(unsigned char const *&s,void const * const eptr)
{
  uint32_t U=0;
  unsigned char const * const r=s+2;
  if(r <= eptr)
    {
      uint32_t const C1MSB=s[0];
      if((C1MSB<0xD8)||(C1MSB>0xDF))
        {
          if((U=((C1MSB<<8)|((uint32_t)s[1]))))
            {
              s=r;
            }
        }
      else if(C1MSB<=0xDB)
        {
          unsigned char const * const rr=r+2;
          if(rr <= eptr)
            {
              uint32_t const C2MSB=s[2];
              if((C2MSB>=0xDC) && (C2MSB<=0xDF))
                {
                  U=0x10000+((uint32_t)s[1]<<10)+(uint32_t)s[3]
                    +(((C1MSB<<18)|(C2MSB<<8))&0xc0300);
                  s=rr;
                }
              else
                {
                  U=(unsigned int)(-1)-((C1MSB<<8)|((uint32_t)s[1]));
                  s=r;
                }
            }
        }
    }
  return U;
}

static uint32_t
UTF16LEtoUCS4(unsigned char const *&s,void const * const eptr)
{
  uint32_t U=0;
  unsigned char const * const r=s+2;
  if(r <= eptr)
    {
      uint32_t const C1MSB=s[1];
      if((C1MSB<0xD8)||(C1MSB>0xDF))
        {
          if((U=((C1MSB<<8)|((uint32_t)s[0]))))
            {
              s=r;
            }
        }
      else if(C1MSB<=0xDB)
        {
          unsigned char const * const rr=r+2;
          if(rr <= eptr)
            {
              uint32_t const C2MSB=s[3];
              if((C2MSB>=0xDC)&&(C2MSB<=0xDF))
                {
                  U=0x10000+((uint32_t)s[0]<<10)+(uint32_t)s[2]
                    +(((C1MSB<<18)|(C2MSB<<8))&0xc0300);
                  s=rr;
                }
              else
                {
                  U=(unsigned int)(-1)-((C1MSB<<8)|((uint32_t)s[1]));
                  s=r;
                }
            }
        }
    }
  return U;
}

static uint32_t
UCS4BEtoUCS4(unsigned char const *&s,void const * const eptr)
{
  uint32_t U=0;
  unsigned char const * const r=s+4;
  if(r<=eptr)
    {
      U=(((((((uint32_t)s[0]<<8)|(uint32_t)s[1])<<8)
           |(uint32_t)s[2])<<8)|(uint32_t)s[3]);
      if(U)
        {
          s=r;
        } 
    }
  return U;
}

static uint32_t
UCS4LEtoUCS4(unsigned char const *&s,void const * const eptr)
{
  uint32_t U=0;
  unsigned char const * const r=s+4;
  if(r<=eptr)
    {
      U=(((((((uint32_t)s[3]<<8)|(uint32_t)s[2])<<8)|
           (uint32_t)s[1])<<8)|(uint32_t)s[0]);
      if(U)
        {
          s=r;
        }
    }
  return U;
}

static uint32_t
UCS4_2143toUCS4(unsigned char const *&s,void const * const eptr)
{
  uint32_t U=0;
  unsigned char const * const r=s+4;
  if(r<=eptr)
    {
      U=(((((((uint32_t)s[1]<<8)|(uint32_t)s[0])<<8)
           |(uint32_t)s[3])<<8)|(uint32_t)s[2]);
      if(U)
        {
          s=r;
        }
    }
  return U;
}

static uint32_t
UCS4_3412toUCS4(unsigned char const *&s,void const * const eptr)
{
  uint32_t U=0;
  unsigned char const * const r=s+4;
  if(r<=eptr)
    {
      U=(((((((uint32_t)s[2]<<8)|(uint32_t)s[3])<<8)
           |(uint32_t)s[0])<<8)|(uint32_t)s[1]);
      if(U)
        {
          s=r;
        }
    }
  return U;
}

void
GStringRep::Unicode::set_remainder( void const * const buf,
   const unsigned int size, const EncodeType xencodetype )
{
  gremainder.resize(size,1);
  if(size)
    memcpy(remainder,buf,size);
  encodetype=xencodetype;
  encoding=0;
}

void
GStringRep::Unicode::set_remainder( void const * const buf,
   const unsigned int size, const GP<GStringRep> &xencoding )
{
  gremainder.resize(size,1);
  if(size)
    memcpy(remainder,buf,size);
  encoding=xencoding;
  encodetype=XOTHER;
}

void
GStringRep::Unicode::set_remainder( const GP<GStringRep::Unicode> &xremainder )
{
  if(xremainder)
  {
    const int size=xremainder->gremainder;
    gremainder.resize(size,1);
    if(size)
      memcpy(remainder,xremainder->remainder,size);
    encodetype=xremainder->encodetype;
  }
  else
  {
    gremainder.resize(0,1);
    encodetype=XUTF8;
  }
}

GP<GStringRep::Unicode>
GStringRep::Unicode::get_remainder( void ) const
{
  return const_cast<GStringRep::Unicode *>(this);
}

GUTF8String 
GUTF8String::create(void const * const buf,const unsigned int size,
    const EncodeType encodetype, const GUTF8String &encoding)
{
  return encoding.length()
    ?create(buf,size,encodetype)
    :create(buf,size,encoding);
}

GUTF8String 
GUTF8String::create( void const * const buf,
  unsigned int size, const EncodeType encodetype )
{
  GUTF8String retval;
  retval.init(GStringRep::Unicode::create(buf,size,encodetype));
  return retval;
}

GUTF8String 
GUTF8String::create( void const * const buf,
  const unsigned int size, const GP<GStringRep::Unicode> &remainder)
{
  GUTF8String retval;
  retval.init(GStringRep::Unicode::create(buf,size,remainder));
  return retval;
}

GUTF8String 
GUTF8String::create( void const * const buf,
  const unsigned int size, const GUTF8String &encoding )
{
  GUTF8String retval;
  retval.init(GStringRep::Unicode::create(buf,size,encoding ));
  return retval;
}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

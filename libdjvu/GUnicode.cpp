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
#include "TextCodec.h"
#include <errno.h>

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

class GStringRep::Unicode : public GStringRep::UTF8
{
public:
  GP<GStringRep> encoding;
  EncodeType encodetype;
  bool at_start;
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
: encodetype(XUTF8), at_start(true), gremainder(remainder,0,1) {}

GStringRep::Unicode::~Unicode() {}

#if HAS_ICONV
/* This template works around incompatible iconv protoypes */
template<typename _T> inline size_t 
iconv_adaptor(size_t(*iconv_func)(iconv_t, _T, size_t *, char**, size_t*),
              iconv_t cd, char **inbuf, size_t *inbytesleft,
              char **outbuf, size_t *outbytesleft)
{
  return iconv_func (cd, (_T)inbuf, inbytesleft, outbuf, outbytesleft);
}

#endif
namespace {
using TextCodec::Byte;
using TextCodec::Encoding;

// Built-in aliases have identical semantics with and without iconv.
Encoding named_encoding(const char *name)
{
  static const struct { const char *name; Encoding type; } names[] = {
    {"UTF-8", GStringRep::XUTF8}, {"UTF8", GStringRep::XUTF8},
    {"UTF-16", GStringRep::XUTF16}, {"UTF16", GStringRep::XUTF16},
    {"UCS-2", GStringRep::XUTF16}, {"UCS2", GStringRep::XUTF16},
    {"UTF-16BE", GStringRep::XUTF16BE}, {"UTF16BE", GStringRep::XUTF16BE},
    {"UTF-16LE", GStringRep::XUTF16LE}, {"UTF16LE", GStringRep::XUTF16LE},
    {"UCS-2BE", GStringRep::XUTF16BE}, {"UCS-2LE", GStringRep::XUTF16LE},
    {"UTF-32", GStringRep::XUCS4}, {"UTF32", GStringRep::XUCS4},
    {"UCS-4", GStringRep::XUCS4}, {"UCS4", GStringRep::XUCS4},
    {"UTF-32BE", GStringRep::XUCS4BE}, {"UTF32BE", GStringRep::XUCS4BE},
    {"UTF-32LE", GStringRep::XUCS4LE}, {"UTF32LE", GStringRep::XUCS4LE},
    {"UCS-4BE", GStringRep::XUCS4BE}, {"UCS-4LE", GStringRep::XUCS4LE},
    {"EBCDIC", GStringRep::XEBCDIC}, {"IBM037", GStringRep::XEBCDIC},
    {"CP037", GStringRep::XEBCDIC}, {"EBCDIC-CP-US", GStringRep::XEBCDIC}
  };
  for (const auto &alias : names)
    if (!strcmp(name, alias.name)) return alias.type;
  return GStringRep::XOTHER;
}

// Byte mappings for the portable readers, indexed by source byte.
// Generated from the Python standard codecs cp037, cp1251 and cp1252.
const uint16_t cp037[] = {
  0x0000, 0x0001, 0x0002, 0x0003, 0x009c, 0x0009, 0x0086, 0x007f,
  0x0097, 0x008d, 0x008e, 0x000b, 0x000c, 0x000d, 0x000e, 0x000f,
  0x0010, 0x0011, 0x0012, 0x0013, 0x009d, 0x0085, 0x0008, 0x0087,
  0x0018, 0x0019, 0x0092, 0x008f, 0x001c, 0x001d, 0x001e, 0x001f,
  0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x000a, 0x0017, 0x001b,
  0x0088, 0x0089, 0x008a, 0x008b, 0x008c, 0x0005, 0x0006, 0x0007,
  0x0090, 0x0091, 0x0016, 0x0093, 0x0094, 0x0095, 0x0096, 0x0004,
  0x0098, 0x0099, 0x009a, 0x009b, 0x0014, 0x0015, 0x009e, 0x001a,
  0x0020, 0x00a0, 0x00e2, 0x00e4, 0x00e0, 0x00e1, 0x00e3, 0x00e5,
  0x00e7, 0x00f1, 0x00a2, 0x002e, 0x003c, 0x0028, 0x002b, 0x007c,
  0x0026, 0x00e9, 0x00ea, 0x00eb, 0x00e8, 0x00ed, 0x00ee, 0x00ef,
  0x00ec, 0x00df, 0x0021, 0x0024, 0x002a, 0x0029, 0x003b, 0x00ac,
  0x002d, 0x002f, 0x00c2, 0x00c4, 0x00c0, 0x00c1, 0x00c3, 0x00c5,
  0x00c7, 0x00d1, 0x00a6, 0x002c, 0x0025, 0x005f, 0x003e, 0x003f,
  0x00f8, 0x00c9, 0x00ca, 0x00cb, 0x00c8, 0x00cd, 0x00ce, 0x00cf,
  0x00cc, 0x0060, 0x003a, 0x0023, 0x0040, 0x0027, 0x003d, 0x0022,
  0x00d8, 0x0061, 0x0062, 0x0063, 0x0064, 0x0065, 0x0066, 0x0067,
  0x0068, 0x0069, 0x00ab, 0x00bb, 0x00f0, 0x00fd, 0x00fe, 0x00b1,
  0x00b0, 0x006a, 0x006b, 0x006c, 0x006d, 0x006e, 0x006f, 0x0070,
  0x0071, 0x0072, 0x00aa, 0x00ba, 0x00e6, 0x00b8, 0x00c6, 0x00a4,
  0x00b5, 0x007e, 0x0073, 0x0074, 0x0075, 0x0076, 0x0077, 0x0078,
  0x0079, 0x007a, 0x00a1, 0x00bf, 0x00d0, 0x00dd, 0x00de, 0x00ae,
  0x005e, 0x00a3, 0x00a5, 0x00b7, 0x00a9, 0x00a7, 0x00b6, 0x00bc,
  0x00bd, 0x00be, 0x005b, 0x005d, 0x00af, 0x00a8, 0x00b4, 0x00d7,
  0x007b, 0x0041, 0x0042, 0x0043, 0x0044, 0x0045, 0x0046, 0x0047,
  0x0048, 0x0049, 0x00ad, 0x00f4, 0x00f6, 0x00f2, 0x00f3, 0x00f5,
  0x007d, 0x004a, 0x004b, 0x004c, 0x004d, 0x004e, 0x004f, 0x0050,
  0x0051, 0x0052, 0x00b9, 0x00fb, 0x00fc, 0x00f9, 0x00fa, 0x00ff,
  0x005c, 0x00f7, 0x0053, 0x0054, 0x0055, 0x0056, 0x0057, 0x0058,
  0x0059, 0x005a, 0x00b2, 0x00d4, 0x00d6, 0x00d2, 0x00d3, 0x00d5,
  0x0030, 0x0031, 0x0032, 0x0033, 0x0034, 0x0035, 0x0036, 0x0037,
  0x0038, 0x0039, 0x00b3, 0x00db, 0x00dc, 0x00d9, 0x00da, 0x009f,
};
const uint16_t cp1251[] = {
  0x0402, 0x0403, 0x201a, 0x0453, 0x201e, 0x2026, 0x2020, 0x2021,
  0x20ac, 0x2030, 0x0409, 0x2039, 0x040a, 0x040c, 0x040b, 0x040f,
  0x0452, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
  0xfffd, 0x2122, 0x0459, 0x203a, 0x045a, 0x045c, 0x045b, 0x045f,
  0x00a0, 0x040e, 0x045e, 0x0408, 0x00a4, 0x0490, 0x00a6, 0x00a7,
  0x0401, 0x00a9, 0x0404, 0x00ab, 0x00ac, 0x00ad, 0x00ae, 0x0407,
  0x00b0, 0x00b1, 0x0406, 0x0456, 0x0491, 0x00b5, 0x00b6, 0x00b7,
  0x0451, 0x2116, 0x0454, 0x00bb, 0x0458, 0x0405, 0x0455, 0x0457,
  0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417,
  0x0418, 0x0419, 0x041a, 0x041b, 0x041c, 0x041d, 0x041e, 0x041f,
  0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427,
  0x0428, 0x0429, 0x042a, 0x042b, 0x042c, 0x042d, 0x042e, 0x042f,
  0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437,
  0x0438, 0x0439, 0x043a, 0x043b, 0x043c, 0x043d, 0x043e, 0x043f,
  0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447,
  0x0448, 0x0449, 0x044a, 0x044b, 0x044c, 0x044d, 0x044e, 0x044f,
};
const uint16_t cp1252[] = {
  0x20ac, 0xfffd, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
  0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0xfffd, 0x017d, 0xfffd,
  0xfffd, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
  0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0xfffd, 0x017e, 0x0178,
  0x00a0, 0x00a1, 0x00a2, 0x00a3, 0x00a4, 0x00a5, 0x00a6, 0x00a7,
  0x00a8, 0x00a9, 0x00aa, 0x00ab, 0x00ac, 0x00ad, 0x00ae, 0x00af,
  0x00b0, 0x00b1, 0x00b2, 0x00b3, 0x00b4, 0x00b5, 0x00b6, 0x00b7,
  0x00b8, 0x00b9, 0x00ba, 0x00bb, 0x00bc, 0x00bd, 0x00be, 0x00bf,
  0x00c0, 0x00c1, 0x00c2, 0x00c3, 0x00c4, 0x00c5, 0x00c6, 0x00c7,
  0x00c8, 0x00c9, 0x00ca, 0x00cb, 0x00cc, 0x00cd, 0x00ce, 0x00cf,
  0x00d0, 0x00d1, 0x00d2, 0x00d3, 0x00d4, 0x00d5, 0x00d6, 0x00d7,
  0x00d8, 0x00d9, 0x00da, 0x00db, 0x00dc, 0x00dd, 0x00de, 0x00df,
  0x00e0, 0x00e1, 0x00e2, 0x00e3, 0x00e4, 0x00e5, 0x00e6, 0x00e7,
  0x00e8, 0x00e9, 0x00ea, 0x00eb, 0x00ec, 0x00ed, 0x00ee, 0x00ef,
  0x00f0, 0x00f1, 0x00f2, 0x00f3, 0x00f4, 0x00f5, 0x00f6, 0x00f7,
  0x00f8, 0x00f9, 0x00fa, 0x00fb, 0x00fc, 0x00fd, 0x00fe, 0x00ff,
};

const uint16_t *single_byte_table(const char *name)
{
  if (!strcmp(name, "CP1251") || !strcmp(name, "WINDOWS-1251")) return cp1251;
  if (!strcmp(name, "CP1252") || !strcmp(name, "WINDOWS-1252")) return cp1252;
  return 0;
}

unsigned int single_byte(const Byte *&p, const Byte *end, Byte *out,
                         const uint16_t *table)
{
  Byte *dst = out;
  while (p < end)
    {
      uint32_t c = *p++;
      if (table == cp037) c = table[c];
      else if (table && c >= 128) c = table[c-128];
      dst = GStringRep::UCS4toUTF8(c ? c : 0xfffd, dst);
    }
  return dst-out;
}

#if HAS_ICONV
// A continuation owns its converter, including shift state between reads.
// The private Unicode representation already holds an encoding reference.
class LegacyInput : public GStringRep::UTF8
{
public:
  iconv_t handle;
  GP<GStringRep> original;
  LegacyInput(const char *name, const GP<GStringRep> &label)
    : handle(iconv_open("UTF-8", name)), original(label)
  {
    if (handle == (iconv_t)-1) G_THROW("Unsupported text encoding");
  }
  ~LegacyInput() override { iconv_close(handle); }
};

unsigned int external_input(const Byte *&p, const Byte *end, Byte *out,
                            unsigned int capacity, bool final, iconv_t handle)
{
  char *in = reinterpret_cast<char *>(const_cast<Byte *>(p));
  char *dst = reinterpret_cast<char *>(out);
  size_t left = end-p, space = capacity;
  while (left)
    {
      const size_t before = left;
      const size_t result = iconv_adaptor(iconv, handle, &in, &left, &dst, &space);
      if (result != size_t(-1))
        {
          if (left == before) G_THROW("Text conversion made no progress");
          continue;
        }
      const int error = errno;
      if (error == EINVAL && !final) break;
      if ((error != EILSEQ && error != EINVAL) || space < 3)
        G_THROW("Text conversion failed");
      memcpy(dst, "\xef\xbf\xbd", 3);
      dst += 3;
      space -= 3;
      const size_t skip = error == EINVAL ? left : 1;
      in += skip;
      left -= skip;
    }
  p = end-left;
  return capacity-space;
}
#endif

// Conversion is bounded by the supplied size. Never scan until a zero byte
// in the input, since zero bytes are common in wide encodings.
unsigned int convert_named(const Byte *&p, const Byte *end, Byte *out,
                           unsigned int capacity, bool final, const char *label,
                           GP<GStringRep> &name)
{
  if (label)
    {
      const uint16_t *table = single_byte_table(label);
      if (table || !strcmp(label, "ISO-8859-1") || !strcmp(label, "LATIN1"))
        return single_byte(p, end, out, table);
#if HAS_ICONV
      name = new LegacyInput(label, name);
#endif
    }
#if HAS_ICONV
  LegacyInput *input = static_cast<LegacyInput *>(static_cast<GStringRep *>(name));
  const unsigned int size = external_input(p, end, out, capacity, final, input->handle);
  if (!TextCodec::valid(out, size))
    {
      const GUTF8String clean = TextCodec::decode(out, size, TextCodec::IgnoreOffsets(), false);
      if (unsigned(clean.length()) > capacity) G_THROW("Converted text too large");
      memcpy(out, (const char *)clean, clean.length());
      return clean.length();
    }
  return size;
#else
  G_THROW("Unsupported text encoding");
#endif
}

struct InputBlock
{
  const Byte *p;
  const Byte *end;
  Encoding type;
  GP<GStringRep> name;
  bool start;
  bool final;
  const char *label;

  void finish()
  {
#if HAS_ICONV
    // A seek or a new stream must start with an unshifted converter.
    if (final && name && !label)
      {
        const LegacyInput *input = static_cast<LegacyInput *>((GStringRep *)name);
        const GP<GStringRep> original = input->original;
        name = original;
      }
#endif
  }

  unsigned int read(Byte *out, unsigned int capacity)
  {
    if (p == end) return 0;
    if (start)
      {
        const int skip = TextCodec::mark(p, end-p, type, final);
        if (skip < 0) return 0;
        start = false;
        p += skip;
        if (skip) name = 0;
      }
    if (type == GStringRep::XEBCDIC) return single_byte(p, end, out, cp037);
    if (name) return convert_named(p, end, out, capacity, final, label, name);
    return TextCodec::convert(p, p, end, type, out, final, TextCodec::IgnoreOffsets());
  }
};
} // namespace

GP<GStringRep>
GStringRep::Unicode::create(const void *buf, unsigned int size, EncodeType type,
                            const GP<GStringRep> &name)
{
  GP<Unicode> state = new Unicode;
  state->encodetype = type;
  if (name && name->size)
    {
      GP<GStringRep> label = name->upcase();
      state->encodetype = named_encoding(label->data);
      if (state->encodetype == XOTHER) state->encoding = label;
    }
  return create(buf, size, state);
}

GP<GStringRep>
GStringRep::Unicode::create(const void *buf, unsigned int size, GP<GStringRep> name)
{
  return create(buf, size, XUTF8, name);
}

GP<GStringRep>
GStringRep::Unicode::create(const void *buf, unsigned int size, EncodeType type)
{
  return create(buf, size, type, GP<GStringRep>());
}

GP<GStringRep>
GStringRep::Unicode::create(const void *buf, unsigned int size, const GP<Unicode> &previous)
{
  if (!previous) return create(buf, size, XUTF8);
  if (size && !buf) G_THROW("Missing text bytes");
  const unsigned int saved = int(previous->gremainder);
  if (size > INT_MAX-saved) G_THROW("Text input too large");
  const unsigned int total = saved+size;
  // A stateful charset can complete a four-byte scalar with one input byte.
  const unsigned int capacity = TextCodec::capacity(total < 4 ? 4 : total);
  Byte *joined;
  GPBuffer<Byte> storage(joined, saved ? total : 0);
  const Byte *bytes = static_cast<const Byte *>(buf);
  if (saved)
    {
      memcpy(joined, previous->remainder, saved);
      if (size) memcpy(joined+saved, buf, size);
      bytes = joined;
    }
  InputBlock block = {bytes, total ? bytes+total : bytes, previous->encodetype,
                      previous->encoding, previous->at_start, size == 0,
                      previous->encoding ? previous->encoding->data : 0};
  Byte *out;
  GPBuffer<Byte> converted(out, capacity);
  const unsigned int used = block.read(out, capacity-1);
  block.finish();
  GP<GStringRep> result = create(used+1);
  if (used) memcpy(result->data, out, used);
  result->data[used] = 0;
  result->size = used;
  const unsigned int left = total ? block.end-block.p : 0;
  if (block.name) result->set_remainder(block.p, left, block.name);
  else result->set_remainder(block.p, left, block.type);
  static_cast<Unicode *>((GStringRep *)result)->at_start = block.start || block.final;
  return result;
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
    encoding=xremainder->encoding;
    at_start=xremainder->at_start;
  }
  else
  {
    gremainder.resize(0,1);
    encodetype=XUTF8;
    encoding=0;
    at_start=true;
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
    ?create(buf,size,encoding)
    :create(buf,size,encodetype);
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

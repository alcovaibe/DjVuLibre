// SPDX-License-Identifier: GPL-2.0-or-later
// Private text boundaries. Never pass binary chunks or file names here.
#ifndef DJVU_TEXT_CODEC_H
#define DJVU_TEXT_CODEC_H
#include "GString.h"
#include <limits.h>
#include <string.h>

#ifdef HAVE_NAMESPACES
namespace DJVU {
#endif
namespace TextCodec {
namespace {
typedef GStringRep::EncodeType Encoding;
typedef unsigned char Byte;
const uint32_t invalid = 0xffffffffu;

// A prefix can be a complete UTF-16 mark and half of a UCS-4 mark.
// Return -1 if a later byte can still change the decision.
inline int mark(const Byte *p, unsigned int n, Encoding &encoding, bool final)
{
  static const struct { Byte bytes[4]; unsigned int size; Encoding type; } marks[] = {
    {{0, 0, 0xfe, 0xff}, 4, GStringRep::XUCS4BE},
    {{0xff, 0xfe, 0, 0}, 4, GStringRep::XUCS4LE},
    {{0, 0, 0xff, 0xfe}, 4, GStringRep::XUCS4_2143},
    {{0xfe, 0xff, 0, 0}, 4, GStringRep::XUCS4_3412},
    {{0xef, 0xbb, 0xbf}, 3, GStringRep::XUTF8},
    {{0xfe, 0xff}, 2, GStringRep::XUTF16BE},
    {{0xff, 0xfe}, 2, GStringRep::XUTF16LE}
  };
  if (!n) return 0;
  for (const auto &m : marks)
    if (!memcmp(p, m.bytes, n < m.size ? n : m.size))
      {
        if (n >= m.size)
          {
            encoding = m.type;
            return m.size;
          }
        if (!final) return -1;
      }
  return 0;
}

inline bool scalar(uint32_t c)
{
  return c <= 0x10ffff && !(c >= 0xd800 && c <= 0xdfff);
}

// On a partial unit leave the cursor in place. On malformed input consume
// the maximal valid prefix, leaving the following character for the caller.
inline uint32_t utf8(const Byte *&p, const Byte *end)
{
  const Byte lead = *p;
  if (lead < 0x80) return *p++;
  if (lead < 0xc2 || lead > 0xf4)
    {
      ++p;
      return invalid;
    }
  const int width = lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
  uint32_t value = lead & (0x7f >> width);
  Byte low = lead == 0xe0 ? 0xa0 : lead == 0xf0 ? 0x90 : 0x80;
  Byte high = lead == 0xed ? 0x9f : lead == 0xf4 ? 0x8f : 0xbf;
  for (int i = 1; i < width; ++i)
    {
      if (p+i == end) return invalid;
      if (p[i] < low || p[i] > high)
        {
          p += i;
          return invalid;
        }
      value = (value << 6) | (p[i] & 63);
      low = 0x80;
      high = 0xbf;
    }
  p += width;
  return value;
}

inline bool valid(const void *data, unsigned int size)
{
  if (!size) return true;
  const Byte *p = static_cast<const Byte *>(data);
  const Byte *end = p + size;
  while (p < end)
    {
      const uint32_t c = utf8(p, end);
      if (!c || c == invalid) return false;
    }
  return true;
}

inline bool is_plain_utf8(const void *data, unsigned int size)
{
  return !(size >= 3 && !memcmp(data, "\xef\xbb\xbf", 3)) && valid(data, size);
}

inline uint16_t unit(const Byte *p, Encoding type)
{
  if (type == GStringRep::XUTF16BE) return (p[0] << 8) | p[1];
  if (type == GStringRep::XUTF16LE) return (p[1] << 8) | p[0];
  uint16_t w;
  memcpy(&w, p, sizeof(w));
  return w;
}

inline uint32_t utf16(const Byte *&p, const Byte *end, Encoding type)
{
  if (end-p < 2) return invalid;
  const uint16_t high = unit(p, type);
  if (high < 0xd800 || high >= 0xdc00)
    {
      p += 2;
      return high;
    }
  if (end-p < 4) return invalid;
  p += 2;
  const uint16_t low = unit(p, type);
  if (low < 0xdc00 || low > 0xdfff) return invalid;
  p += 2;
  return 0x10000u + ((high - 0xd800u) << 10) + (low - 0xdc00u);
}

inline uint32_t ucs4(const Byte *&p, const Byte *end, Encoding type)
{
  if (end-p < 4) return invalid;
  const Byte *s = p;
  p += 4;
  if (type == GStringRep::XUCS4)
    {
      uint32_t w;
      memcpy(&w, s, sizeof(w));
      return w;
    }
  // The swapped orders exchange adjacent bytes or 16-bit halves.
  const unsigned int mask = type == GStringRep::XUCS4BE ? 0 :
    type == GStringRep::XUCS4LE ? 3 : type == GStringRep::XUCS4_2143 ? 1 : 2;
  uint32_t w = 0;
  for (unsigned int i = 0; i < 4; ++i)
    w = (w << 8) | s[i ^ mask];
  return w;
}

inline uint32_t next(const Byte *&p, const Byte *end, Encoding type)
{
  switch (type)
    {
    case GStringRep::XUTF16:
    case GStringRep::XUTF16LE:
    case GStringRep::XUTF16BE: return utf16(p, end, type);
    case GStringRep::XUCS4:
    case GStringRep::XUCS4BE:
    case GStringRep::XUCS4LE:
    case GStringRep::XUCS4_2143:
    case GStringRep::XUCS4_3412: return ucs4(p, end, type);
    default: return utf8(p, end);
    }
}

inline unsigned int capacity(unsigned int size)
{
  if (size > (INT_MAX-1)/3) G_THROW("Text input too large");
  return size*3 + 1;
}

// A document string cannot hold U+0000. Replace it, malformed scalars and
// unfinished final characters without losing any following text.
template<class Emit>
inline unsigned int convert(const Byte *base, const Byte *&p, const Byte *end,
                            Encoding type, Byte *out, bool final, Emit emit)
{
  Byte *dst = out;
  while (p < end)
    {
      const Byte *start = p;
      uint32_t c = next(p, end, type);
      if (p == start)
        {
          if (!final) break;
          p = end;
        }
      if (!c || !scalar(c)) c = 0xfffd;
      const unsigned int pos = dst - out;
      dst = GStringRep::UCS4toUTF8(c, dst);
      emit(start - base, p - base, pos, dst - out);
    }
  return dst - out;
}

struct IgnoreOffsets
{
  void operator()(unsigned int, unsigned int, unsigned int, unsigned int) const {}
};

template<class Emit>
inline GUTF8String decode(const void *data, unsigned int size, Emit emit, bool probe = true)
{
  if (!size) return GUTF8String();
  const Byte *base = static_cast<const Byte *>(data);
  Encoding type = GStringRep::XUTF8;
  const Byte *p = base + (probe ? mark(base, size, type, true) : 0);
  Byte *out;
  GPBuffer<Byte> storage(out, capacity(size));
  const unsigned int used = convert(base, p, base+size, type, out, true, emit);
  out[used] = 0;
  return GUTF8String(reinterpret_cast<const char *>(out), used);
}

inline GUTF8String decode(const void *data, unsigned int size)
{
  if (is_plain_utf8(data, size))
    return size ? GUTF8String(static_cast<const char *>(data), size) : GUTF8String();
  return decode(data, size, IgnoreOffsets());
}
inline void append_byte(GUTF8String &s, char c)
{
  if (c) s += c;
  else s += "\xef\xbf\xbd";
}

// Escape sequences reconstruct bytes after the outer stream has been
// decoded. A leading U+FEFF in a quoted value is part of that value.
inline GUTF8String unescaped(const GUTF8String &s)
{
  if (s.is_valid()) return s;
  return decode((const char *)s, s.length(), IgnoreOffsets(), false);
}
} // anonymous namespace
} // namespace TextCodec
#ifdef HAVE_NAMESPACES
}
#endif
#endif

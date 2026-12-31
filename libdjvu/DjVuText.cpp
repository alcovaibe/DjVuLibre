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

#include "DjVuText.h"
#include "DecodeLimits.h"
#include "DjVuPageChunks.h"
#include "TextCodec.h"
#include "debug.h"
#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstring>
#include <ctype.h>
#include <memory>



#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif



#ifdef min
#undef min
#endif
template<class TYPE>
static inline TYPE min(TYPE a,TYPE b) { return (a<b)?a:b; }

//***************************************************************************
//******************************** DjVuTXT **********************************
//***************************************************************************

const char DjVuTXT::end_of_column    = 013;      // VT: Vertical Tab
const char DjVuTXT::end_of_region    = 035;      // GS: Group Separator
const char DjVuTXT::end_of_paragraph = 037;      // US: Unit Separator
const char DjVuTXT::end_of_line      = 012;      // LF: Line Feed

const int DjVuTXT::Zone::version  = 1;

namespace {

// Keep iteration over the linked child list in one place. Traversal order
// matters for text normalization and for the relative offsets on disk.
template<class Parent, class Visit>
void visit_children(Parent &parent, Visit visit)
{
  for (GPosition pos=parent.children; pos; ++pos)
    visit(parent.children[pos]);
}

DjVuTXT::Zone *append_zone(DjVuTXT::Zone &parent, const DjVuTXT::Zone &child)
{
  parent.children.append(child);
  return &parent.children[parent.children.lastpos()];
}

void reset_zone(DjVuTXT::Zone &zone)
{
  zone.children.empty();
  zone.rect = GRect();
  zone.ztype = DjVuTXT::PAGE;
  zone.text_start = zone.text_length = 0;
}

bool is_leaf(const DjVuTXT::Zone &zone)
{
  return zone.children.isempty();
}

char zone_separator(DjVuTXT::ZoneType type)
{
  switch (type)
    {
    case DjVuTXT::COLUMN: return DjVuTXT::end_of_column;
    case DjVuTXT::REGION: return DjVuTXT::end_of_region;
    case DjVuTXT::PARAGRAPH: return DjVuTXT::end_of_paragraph;
    case DjVuTXT::LINE: return DjVuTXT::end_of_line;
    case DjVuTXT::WORD: return ' ';
    default: return 0;
    }
}

// Measure and emit with the same traversal. Only the second pass changes
// offsets. A separator depends on the last byte actually contributed by
// this subtree, including any separator added by the final child.
struct NormalText
{
  char *data;
  int used;
  char last;

  void append(const char *text, int count)
  {
    if (!count)
      return;
    if (count > INT_MAX - used)
      G_THROW( ERR_MSG("DjVuText.corrupt_text") );
    if (data)
      std::memcpy(data + used, text, count);
    used += count;
    last = text[count-1];
  }
};

template<class Clear>
void normalize_zone(DjVuTXT::Zone &zone, const char *input, NormalText &out, Clear clear)
{
  const int start = out.used;
  if (!zone.text_length)
    visit_children(zone, [&](DjVuTXT::Zone &child) { normalize_zone(child, input, out, clear); });
  else
    {
      const char *text = input + zone.text_start;
      // Match the legacy substring constructor for a negative length.
      const int limit = zone.text_length < 0 ? INT_MAX : zone.text_length;
      int count = 0;
      while (count < limit && text[count])
        ++count;
      out.append(text, count);
      if (out.data)
        visit_children(zone, clear);
    }
  const char separator = zone_separator(zone.ztype);
  if (out.used != start && separator && out.last != separator)
    out.append(&separator, 1);
  if (out.data)
    {
      zone.text_start = start;
      zone.text_length = out.used - start;
    }
}

template<class Clear>
void normalize_zones(DjVuTXT::Zone &root, const char *input, GUTF8String &output, Clear clear)
{
  const int prefix = output.length();
  NormalText size = {0, prefix, 0};
  normalize_zone(root, input, size, clear);
  // An empty tree still needs its offsets updated.
  char empty;
  GUTF8String result = output;
  NormalText text = {size.used ? result.getbuf(size.used) : &empty, prefix, 0};
  normalize_zone(root, input, text, clear);
  output = result;
}

} // namespace

DjVuTXT::Zone::Zone()
  : ztype(DjVuTXT::PAGE), text_start(0), text_length(0), zone_parent(0)
{
}

DjVuTXT::Zone *
DjVuTXT::Zone::append_child()
{
  Zone empty;
  empty.ztype = ztype;
  empty.text_start = 0;
  empty.text_length = 0;
  empty.zone_parent=this;
  return append_zone(*this, empty);
}

void
DjVuTXT::Zone::cleartext()
{
  text_start = 0;
  text_length = 0;
  visit_children(*this, [](Zone &child) { child.cleartext(); });
}

void
DjVuTXT::Zone::normtext(const char *instr, GUTF8String &outstr)
{
  normalize_zones(*this, instr, outstr, [](Zone &child) { child.cleartext(); });
}

unsigned int 
DjVuTXT::Zone::memuse() const
{
  int memuse = sizeof(*this);
  visit_children(*this, [&](const Zone &child) { memuse += child.memuse(); });
  return memuse;
}


namespace {

// The wire format uses a different origin for the first child, a new
// line and the next word. Share the choice of origin in both directions.
using Zone = DjVuTXT::Zone;
struct ZoneOrigin
{
  int x, y, start;
  bool downward;
};

ZoneOrigin zone_origin(DjVuTXT::ZoneType type, const Zone *parent, const Zone *prev)
{
  if (prev)
    {
      const int start = prev->text_start + prev->text_length;
      if (type == DjVuTXT::PAGE || type == DjVuTXT::PARAGRAPH || type == DjVuTXT::LINE)
        return {prev->rect.xmin, prev->rect.ymin, start, true};
      return {prev->rect.xmax, prev->rect.ymin, start, false};
    }
  if (parent)
    return {parent->rect.xmin, parent->rect.ymax, parent->text_start, true};
  return {0, 0, 0, false};
}

#ifndef NEED_DECODER_ONLY
// Conversion can increase a gap between adjacent words. Never truncate the
// signed relative offset or the byte count when explicitly re-encoding.
static void
write_zone_range(ByteStream &bs, const DjVuTXT::Zone &zone, int start)
{
  if (start < -0x8000 || start > 0x7fff ||
      zone.text_length < 0 || zone.text_length > 0xffffff)
    G_THROW( ERR_MSG("DjVuText.corrupt_text") );
  bs.write16(0x8000+start);
  bs.write24(zone.text_length);
  bs.write24(zone.children.size());
}

void write_text_zone(ByteStream &bs, const Zone &zone, const Zone *parent, const Zone *prev)
{
  bs.write8(zone.ztype);
  const ZoneOrigin origin = zone_origin(zone.ztype, parent, prev);
  const int start = zone.text_start - origin.start;
  const int x = zone.rect.xmin - origin.x;
  const int y = origin.downward ? origin.y - zone.rect.ymax : zone.rect.ymin - origin.y;
  const int width = zone.rect.width(), height = zone.rect.height();
  // Encode rectangle
  bs.write16(0x8000+x);
  bs.write16(0x8000+y);
  bs.write16(0x8000+width);
  bs.write16(0x8000+height);
  write_zone_range(bs, zone, start);
  const Zone *prev_child = 0;
  visit_children(zone, [&](const Zone &child) {
    write_text_zone(bs, child, &zone, prev_child);
    prev_child = &child;
  });
}
#endif

// Each caller reserves all its direct children before descending. Pass the
// same balance through sibling subtrees without changing the Zone ABI.
static void
decode_text_zone(Zone &zone, ByteStream &bs, int maxtext,
                 const DjVuTXT::Zone *parent, const DjVuTXT::Zone *prev,
                 unsigned int &remaining)
{
  zone.ztype = (DjVuTXT::ZoneType)bs.read8();
  if (zone.ztype < DjVuTXT::PAGE || zone.ztype > DjVuTXT::CHARACTER ||
      (parent && zone.ztype <= parent->ztype))
    G_THROW( ERR_MSG("DjVuText.corrupt_text") );

  int x=(int)bs.read16()-0x8000;
  int y=(int)bs.read16()-0x8000;
  int width=(int)bs.read16()-0x8000;
  int height=(int)bs.read16()-0x8000;
  zone.text_start = (int)bs.read16()-0x8000;
  zone.text_length = bs.read24();
  const ZoneOrigin origin = zone_origin(zone.ztype, parent, prev);
  x += origin.x;
  y = origin.downward ? origin.y - (y + height) : y + origin.y;
  zone.text_start += origin.start;
  zone.rect=GRect(x, y, width, height);
  unsigned int count = bs.read24();
  if (zone.rect.isempty() || zone.text_start<0 ||
      zone.text_start+zone.text_length>maxtext)
    G_THROW( ERR_MSG("DjVuText.corrupt_text") );
  if (count > remaining)
    G_THROW("DjVuText: text zone limit exceeded");
  remaining -= count;

  const DjVuTXT::Zone *prev_child=0;
  while (count > 0)
  {
    DjVuTXT::Zone *child = zone.append_child();
    decode_text_zone(*child, bs, maxtext, &zone, prev_child, remaining);
    prev_child = child;
    --count;
  }
}

void read_zone_tree(Zone &root, ByteStream &bs, int maxtext, const Zone *parent, const Zone *prev)
{
  unsigned int remaining = DJVU_MAX_TEXT_ZONES - 1;
  reset_zone(root);
  G_TRY
    {
      decode_text_zone(root, bs, maxtext, parent, prev, remaining);
    }
  G_CATCH_ALL
    reset_zone(root);
    G_RETHROW;
  G_ENDCATCH
}

} // namespace

// These private, non-virtual methods were exported by older libraries.
// Keep their exact ABI for linked binaries. The stream codec itself only
// borrows a ByteStream and never retains or reacquires its smart pointer.
#if DJVU_LEGACY_ITANIUM_X64
#ifndef NEED_DECODER_ONLY
void legacy_zone_encode(const Zone *, const GP<ByteStream> &, const Zone *, const Zone *)
  __asm__("_ZNK4DJVU7DjVuTXT4Zone6encodeERKNS_2GPINS_10ByteStreamEEEPKS1_S8_");
void legacy_zone_encode(const Zone *zone, const GP<ByteStream> &stream,
                        const Zone *parent, const Zone *prev)
{
  write_text_zone(*stream, *zone, parent, prev);
}
#endif
void legacy_zone_decode(Zone *, const GP<ByteStream> &, int, const Zone *, const Zone *)
  __asm__("_ZN4DJVU7DjVuTXT4Zone6decodeERKNS_2GPINS_10ByteStreamEEEiPKS1_S8_");
void legacy_zone_decode(Zone *zone, const GP<ByteStream> &stream, int size,
                        const Zone *parent, const Zone *prev)
{
  read_zone_tree(*zone, *stream, size, parent, prev);
}
#else
#ifndef NEED_DECODER_ONLY
void DjVuTXT::Zone::encode(const GP<ByteStream> &stream,
                           const Zone *parent, const Zone *prev) const
{
  write_text_zone(*stream, *this, parent, prev);
}
#endif
void DjVuTXT::Zone::decode(const GP<ByteStream> &stream, int size,
                           const Zone *parent, const Zone *prev)
{
  read_zone_tree(*this, *stream, size, parent, prev);
}
#endif

void 
DjVuTXT::normalize_text()
{
  GUTF8String newtextUTF8;
  page_zone.normtext( (const char*)textUTF8, newtextUTF8 );
  textUTF8 = newtextUTF8;
}

int 
DjVuTXT::has_valid_zones() const
{
  if (!textUTF8)
    return false;
  if (page_zone.rect.isempty()) 
    return false;
  return true;
}

namespace {

// TXTa and TXTz store a byte count and zone offsets in the original
// encoding. All relative offsets must be resolved before they are moved.
struct Boundary
{
  DjVuTXT::Zone *zone;
  unsigned int offset;
  bool end;
};

unsigned int zone_count(DjVuTXT::Zone &zone)
{
  unsigned int count = 1;
  visit_children(zone, [&](DjVuTXT::Zone &child) { count += zone_count(child); });
  return count;
}

void collect_boundaries(DjVuTXT::Zone &zone, Boundary *&bounds)
{
  const unsigned int start = zone.text_start;
  *bounds++ = {&zone, start, false};
  *bounds++ = {&zone, start + zone.text_length, true};
  visit_children(zone, [&](DjVuTXT::Zone &child) { collect_boundaries(child, bounds); });
}

void move_boundary(const Boundary &bound, unsigned int start, unsigned int end)
{
  if (!bound.end)
    bound.zone->text_start = start;
  else if (bound.zone->text_length)
    bound.zone->text_length = end - bound.zone->text_start;
}

// The XML importer and older writers count a trailing C terminator in
// the payload and the page zone. Drop exactly that byte in byte strings.
// A final zero byte may be significant in a wide character.
unsigned int ocr_size(const char *data, unsigned int size)
{
  if (!size || data[size-1]) return size;
  TextCodec::Encoding type = GStringRep::XUTF8;
  TextCodec::mark(reinterpret_cast<const unsigned char *>(data), size, type, true);
  return type == GStringRep::XUTF8 ? size-1 : size;
}

// Keep two entries per zone only when conversion is needed. A zone may
// overlap another or precede a sibling in the byte stream. A boundary
// inside a character expands outwards, preserving empty zones as empty.
GUTF8String convert_ocr(const char *data, unsigned int size, DjVuTXT::Zone &root)
{
  if (TextCodec::is_plain_utf8(data, size))
    return GUTF8String(data, size);
  size = ocr_size(data, size);
  std::unique_ptr<Boundary[]> bounds(new Boundary[2 * zone_count(root)]);
  Boundary *next = bounds.get();
  Boundary *limit = next;
  collect_boundaries(root, limit);
  std::sort(next, limit, [](const Boundary &a, const Boundary &b) {
    return a.offset < b.offset;
  });
  GUTF8String text = TextCodec::decode(data, size,
    [&](unsigned int from, unsigned int to, unsigned int start, unsigned int end) {
      while (next != limit && next->offset < to)
        {
          // All positions in the discarded BOM map to the first byte.
          move_boundary(*next, start, next->offset <= from ? start : end);
          ++next;
        }
    });
  // End of input, including a chunk that was only a signature.
  const unsigned int length = text.length();
  for (; next != limit; ++next)
    move_boundary(*next, length, length);
  return text;
}

// The version byte and the zone tree are binary, regardless of the text
// encoding. Keep the payload outside a GUTF8String until it is validated.
GUTF8String read_ocr(ByteStream &bs, Zone &root, int version)
{
  const unsigned int size = bs.read24();
  std::unique_ptr<char[]> bytes(new char[size]);
  if (!size || bs.readall(bytes.get(), size) != size)
    G_THROW( ERR_MSG("DjVuText.corrupt_chunk") );
  unsigned char v;
  if (!bs.read(&v, 1))
    {
      reset_zone(root);
      return TextCodec::decode(bytes.get(), ocr_size(bytes.get(), size));
    }
  if (v != version)
    G_THROW( ERR_MSG("DjVuText.bad_version") "\t" + GUTF8String(v) );
  read_zone_tree(root, bs, size, nullptr, nullptr);
  return convert_ocr(bytes.get(), size, root);
}

#ifndef NEED_DECODER_ONLY
void write_ocr(ByteStream &bs, const GUTF8String &text)
{
  if (!text)
    G_THROW( ERR_MSG("DjVuText.no_text") );
  const unsigned int size = text.length();
  if (size > 0xffffffu)
    G_THROW( ERR_MSG("DjVuText.corrupt_chunk") );
  bs.write24(size);
  bs.writall((const char *)text, size);
}
#endif

} // namespace

#ifndef NEED_DECODER_ONLY
void 
DjVuTXT::encode(const GP<ByteStream> &gbs) const
{
  ByteStream &bs=*gbs;
  write_ocr(bs, textUTF8);
  // Encode zones
  if (has_valid_zones())
  {
    bs.write8(Zone::version);
    write_text_zone(bs, page_zone, nullptr, nullptr);
  }
}
#endif

void 
DjVuTXT::decode(const GP<ByteStream> &gbs)
{
  textUTF8 = read_ocr(*gbs, page_zone, Zone::version);
}

// Keep the original value copy (including its DLL constructor). The
// non-owning links in the copied list still point into the source tree.
template<class SetParent>
static void
relink_children(DjVuTXT::Zone &parent, SetParent set_parent)
{
  visit_children(parent, [&](DjVuTXT::Zone &child) {
    set_parent(child, &parent);
    relink_children(child, set_parent);
  });
}

GP<DjVuTXT>
DjVuTXT::copy(void) const
{
  GP<DjVuTXT> result = new DjVuTXT(*this);
  result->page_zone.zone_parent = nullptr;
  relink_children(result->page_zone, [](Zone &child, const Zone *parent) {
    child.zone_parent = parent;
  });
  return result;
}


static inline bool
intersects_zone(GRect box, const GRect &zone)
{
  return
    ((box.xmin < zone.xmin)
      ?(box.xmax >= zone.xmin)
      :(box.xmin <= zone.xmax))
    &&((box.ymin < zone.ymin)
      ?(box.ymax >= zone.ymin)
      :(box.ymin <= zone.ymax));
}

void
DjVuTXT::Zone::get_text_with_rect(const GRect &box, 
                                  int &string_start, int &string_end) const
{
  const bool leaf = is_leaf(*this);
  if(leaf?intersects_zone(box,rect):box.contains(rect))
  {
    const int text_end=text_start+text_length;
    if(string_start == string_end)
    {
      string_start=text_start;
      string_end=text_end;
    }else
    {
      if (string_end < text_end)
        string_end=text_end;
      if(text_start < string_start)
        string_start=text_start;
    }
  }else if(!leaf&&intersects_zone(box,rect))
  {
    visit_children(*this, [&](const Zone &child) {
      child.get_text_with_rect(box,string_start,string_end);
    });
  }
}

// A fully covered zone represents its entire subtree. For a partial
// overlap descend to the first level whose text cannot be divided further.
template<class Visit>
static void
visit_range(const DjVuTXT::Zone &zone, int start, int end, const Visit &visit)
{
  const int limit = zone.text_start + zone.text_length;
  const bool covered = zone.text_start >= start && limit <= end;
  if (!covered)
    {
      const bool overlap = zone.text_start >= start ? zone.text_start < end : limit > start;
      if (!overlap)
        return;
      if (!is_leaf(zone))
        {
          for (GPosition pos=zone.children; pos; ++pos)
            visit_range(zone.children[pos], start, end, visit);
          return;
        }
    }
  visit(zone);
}

void
DjVuTXT::Zone::find_zones(GList<Zone *> &list, int start, int end) const
{
  visit_range(*this, start, end, [&](const Zone &zone) {
    list.append(const_cast<Zone *>(&zone));
  });
}

// Passing zero padding still expands a word to the height or width of
// the enclosing line. The overload without padding uses exact bounds.
static GRect
line_box(const DjVuTXT::Zone &zone, int padding)
{
  GRect box = zone.rect;
  const DjVuTXT::Zone *parent = zone.get_parent();
  if (parent && parent->ztype >= DjVuTXT::PARAGRAPH)
    {
      const GRect &line = parent->rect;
      if (line.height() < line.width())
        {
          box.ymin = line.ymin;
          box.ymax = line.ymax;
        }
      else
        {
          box.xmin = line.xmin;
          box.xmax = line.xmax;
        }
    }
  return GRect(box.xmin-padding, box.ymin-padding,
               box.width()+2*padding, box.height()+2*padding);
}

static void
collect_boxes(const DjVuTXT::Zone &zone, GList<GRect> &boxes, const int *padding)
{
  if (is_leaf(zone))
    boxes.append(padding ? line_box(zone, *padding) : zone.rect);
  else
    for (GPosition pos=zone.children; pos; ++pos)
      collect_boxes(zone.children[pos], boxes, padding);
}

void
DjVuTXT::Zone::get_smallest(GList<GRect> &list) const
{
  collect_boxes(*this, list, 0);
}

void
DjVuTXT::Zone::get_smallest(GList<GRect> &list, int padding) const
{
  collect_boxes(*this, list, &padding);
}

// Levels may be absent. Visit each matching descendant once, including
// in reverse order when selecting the prefix of the last line.
template<class Visit>
static void
visit_level(const DjVuTXT::Zone &parent, int type, const Visit &visit, bool reverse = false)
{
  if (parent.ztype >= type)
    return;
  const auto &children = parent.children;
  GPosition pos = reverse ? children.lastpos() : children.firstpos();
  while (pos)
    {
      const auto &child = children[pos];
      if (child.ztype == type)
        visit(child);
      else if (child.ztype < type)
        visit_level(child, type, visit, reverse);
      if (reverse)
        --pos;
      else
        ++pos;
    }
}

// Child lists own their elements by value. Only the original entries
// supplied by the caller can duplicate a zone reached during this walk.
static void
collect_level(const DjVuTXT::Zone &parent, int type, GList<DjVuTXT::Zone *> &zones)
{
  const int original = zones.size();
  visit_level(parent, type, [&](const DjVuTXT::Zone &zone) {
    int remaining = original;
    for (GPosition pos = zones; remaining; ++pos, --remaining)
      if (zones[pos] == &zone)
        return;
    zones.append(const_cast<DjVuTXT::Zone *>(&zone));
  });
}

void
DjVuTXT::get_zones(int type, const Zone *parent, GList<Zone *> &zones) const
{
  collect_level(*parent, type, zones);
}

static GList<GRect>
range_boxes(const DjVuTXT::Zone &root, int start, int end, int padding)
{
  GList<GRect> boxes;
  if (start != end)
    visit_range(root, start, end, [&](const DjVuTXT::Zone &zone) {
      collect_boxes(zone, boxes, padding >= 0 ? &padding : 0);
    });
  return boxes;
}

GList<GRect>
DjVuTXT::find_text_with_rect(const GRect &box, GUTF8String &text, int padding) const
{
  int start = 0, end = 0;
  page_zone.get_text_with_rect(box, start, end);
  GList<GRect> result = range_boxes(page_zone, start, end, padding);
  text = textUTF8.substr(start, end-start);
  return result;
}


// A tie keeps the first paragraph in document order. Only pages with
// no paragraph structure at all fall back to searching the whole page.
static const DjVuTXT::Zone *
selected_paragraph(const DjVuTXT::Zone &page, const GRect &box)
{
  const DjVuTXT::Zone *selected = 0;
  bool has_paragraph = false;
  float best = 0;
  visit_level(page, DjVuTXT::PARAGRAPH, [&](const DjVuTXT::Zone &paragraph) {
    has_paragraph = true;
    GRect rect = paragraph.rect;
    const int area = rect.area();
    if (rect.intersect(rect, box))
      {
        const float fraction = rect.area() / (float)area;
        if (fraction > best)
          {
            best = fraction;
            selected = &paragraph;
          }
      }
  });
  return has_paragraph ? selected : &page;
}

enum class LinePart { single, first, middle, last };

// A single line contributes only intersecting words. For multiple lines,
// keep the first suffix, all interior words and the last prefix in reverse.
static void
append_line_words(const DjVuTXT::Zone &line, const GRect &box, LinePart part,
                  GList<DjVuTXT::Zone *> &result)
{
  bool include = part == LinePart::middle;
  visit_level(line, DjVuTXT::WORD, [&](const DjVuTXT::Zone &word) {
    GRect rect = word.rect;
    if (include || rect.intersect(rect, box))
      {
        result.append(const_cast<DjVuTXT::Zone *>(&word));
        include = part != LinePart::single;
      }
  }, part == LinePart::last);
}

static void
selected_words(const DjVuTXT::Zone &page, const GRect &box,
               GList<DjVuTXT::Zone *> &result)
{
  const auto parent = selected_paragraph(page, box);
  if (!parent)
    return;
  // Delay one line until the next match tells us it is not the last.
  const DjVuTXT::Zone *pending = 0;
  bool first = true;
  visit_level(*parent, DjVuTXT::LINE, [&](const DjVuTXT::Zone &line) {
    GRect rect = line.rect;
    const int half = rect.height() / 2;
    if (!rect.intersect(rect, box) || rect.height() <= half)
      return;
    if (pending)
      {
        append_line_words(*pending, box, first ? LinePart::first : LinePart::middle, result);
        first = false;
      }
    pending = &line;
  });
  if (pending)
    append_line_words(*pending, box, first ? LinePart::single : LinePart::last, result);
}

GList<DjVuTXT::Zone *>
DjVuTXT::find_text_in_rect(GRect target_rect, GUTF8String &text) const
{
  GList<Zone *> result;
  selected_words(page_zone, target_rect, result);
  return result;
}

unsigned int 
DjVuTXT::get_memory_usage() const
{
  return sizeof(*this) + textUTF8.length() + page_zone.memuse() - sizeof(page_zone);
}



//***************************************************************************
//******************************** DjVuText *********************************
//***************************************************************************

static void
read_hidden_text(GP<DjVuTXT> &txt, const PagePayload &payload)
{
  if (txt)
    G_THROW( ERR_MSG("DjVuText.dupl_text") );
  txt = DjVuTXT::create();
  txt->decode(payload.open());
}

void
DjVuText::decode(const GP<ByteStream> &gbs)
{
  read_page_chunks(gbs, "TXTa", "TXTz", txt, read_hidden_text);
}

void
DjVuText::encode(const GP<ByteStream> &gbs)
{
  if (txt)
    write_page_chunk(gbs, "TXTz", txt, [](DjVuTXT &value, const GP<ByteStream> &output) {
      value.encode(output);
    });
}

GP<DjVuText>
DjVuText::copy(void) const
{
   GP<DjVuText> text= new DjVuText;
      // Copy any primitives (if any)
   *text=*this;
      // Copy each substructure
   if (txt)
     text->txt = txt->copy();
   return text;
}

static const char *const tags[] =
{ 0,
  "HIDDENTEXT",
  "PAGECOLUMN",
  "REGION",
  "PARAGRAPH",
  "LINE",
  "WORD",
  "CHARACTER" };

// Keep characters inline and indent only the opening tag of a word.
// At most 14 spaces, a ten-byte tag name and four signed coordinates
// fit here without allocating intermediate strings or a format buffer.
static GUTF8String
start_tag(int layer, const GRect *bounds = 0, int height = 0)
{
  if (layer < DjVuTXT::PAGE || layer > DjVuTXT::CHARACTER)
    return GUTF8String();
  const int spaces = layer == DjVuTXT::CHARACTER ? 0 : 2*layer + 2;
  const char *newline = layer < DjVuTXT::WORD ? "\n" : "";
  char tag[128];
  if (bounds)
    std::snprintf(tag, sizeof(tag), "%*s<%s coords=\"%d,%lld,%d,%lld\">%s",
                  spaces, "", tags[layer], bounds->xmin, height-1LL-bounds->ymin,
                  bounds->xmax, height-1LL-bounds->ymax, newline);
  else
    std::snprintf(tag, sizeof(tag), "%*s<%s>%s", spaces, "", tags[layer], newline);
  return GUTF8String(tag);
}

static GUTF8String
end_tag(int layer)
{
  if (layer < DjVuTXT::PAGE || layer > DjVuTXT::CHARACTER)
    return GUTF8String();
  const int spaces = layer < DjVuTXT::WORD ? 2*layer + 2 : 0;
  const char *newline = layer == DjVuTXT::CHARACTER ? "" : "\n";
  char tag[64];
  std::snprintf(tag, sizeof(tag), "%*s</%s>%s", spaces, "", tags[layer], newline);
  return GUTF8String(tag);
}

static GUTF8String
tolayer(int &layer, const DjVuTXT::ZoneType next_layer)
{
  GUTF8String retval;
  for( ;layer < (int)next_layer;layer++ )
  {
    retval+=start_tag(layer);
  }
  while (layer > (int)next_layer )
  {
    retval+=end_tag(--layer);
  }
  return retval;
}

static void
writeText( ByteStream & str_out,
            const GUTF8String &textUTF8,
            const DjVuTXT::Zone &zone,
            const int WindowHeight );

static void
writeText( ByteStream & str_out,
           const GUTF8String &textUTF8,
           const DjVuTXT::ZoneType zlayer,
           const GList<DjVuTXT::Zone> &children,
           const int WindowHeight )
{
//  assert( txt->has_valid_zones() );
//  DEBUG_MSG( "--zonetype=" << txt->page_zone.ztype << "\n" );

  //  Beginning tags for missing layers
  int layer=(int)zlayer;
  //  Output the next layer
  for(GPosition pos=children ; pos ; ++pos )
  {
    str_out.writestring(tolayer(layer,children[pos].ztype));
    writeText( str_out,
                textUTF8,
                children[pos],
                WindowHeight );
  }
  str_out.writestring(tolayer(layer,zlayer));
}

// XML 1.0 forbids most C0 controls even as numeric references. Keep
// adjacent words separate without changing the source text or zone offsets.
static GUTF8String
escapeXMLText(GUTF8String text)
{
  char *normalized = 0;
  const char *bytes = text;
  for (int i=0; bytes[i]; ++i)
    {
      const unsigned char c = bytes[i];
      if (c < 0x20 && c != '\t' && c != '\n' && c != '\r')
        {
          if (!normalized)
            bytes = normalized = text.getbuf();
          normalized[i] = ' ';
        }
    }
  return text.toEscaped();
}

static void
writeText( ByteStream & str_out,
            const GUTF8String &textUTF8,
            const DjVuTXT::Zone &zone,
            const int WindowHeight )
{
  if (is_leaf(zone))
  {
    const int start=zone.text_start;
    const int end=textUTF8.firstEndSpace(start,zone.text_length);
    str_out.writestring(start_tag(zone.ztype, &zone.rect, WindowHeight));
    str_out.writestring(escapeXMLText(textUTF8.substr(start,end-start)));
    str_out.writestring(end_tag(zone.ztype));
  } else
  {
    writeText(str_out,textUTF8,zone.ztype,zone.children,WindowHeight);
  }
}

void
DjVuTXT::writeText(ByteStream &str_out,const int height) const
{
  if(has_valid_zones())
  {
    ::writeText(str_out,textUTF8,DjVuTXT::PAGE,page_zone.children,height);
  }else
  {
    str_out.writestring(start_tag(DjVuTXT::PAGE));
    str_out.writestring(end_tag(DjVuTXT::PAGE));
  }
}

void
DjVuText::writeText(ByteStream &str_out,const int height) const
{
  if(txt)
  {
    txt->writeText(str_out,height);
  }else
  {
    str_out.writestring("<"+GUTF8String(tags[DjVuTXT::PAGE])+"/>\n");
  }
   
}
GUTF8String
DjVuTXT::get_xmlText(const int height) const
{
  GP<ByteStream> gbs(ByteStream::create());
  ByteStream &bs=*gbs;
  writeText(bs,height);
  bs.seek(0L);
  return bs.getAsUTF8();
}

GUTF8String
DjVuText::get_xmlText(const int height) const
{
  GUTF8String retval;
  if(txt)
  {
    retval=txt->get_xmlText(height);
  }else
  {
    retval="<"+GUTF8String(tags[DjVuTXT::PAGE])+"/>\n";
  }
  return retval;
}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif


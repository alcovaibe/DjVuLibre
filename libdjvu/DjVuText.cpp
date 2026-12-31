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

// Each visit contributes either the text at this level or its descendants.
// In both cases the output range starts at the old end of the string.
template<class Collect>
void append_text(DjVuTXT::Zone &zone, GUTF8String &out, Collect collect)
{
  const int start = out.length();
  collect();
  zone.text_start = start;
  zone.text_length = out.length() - start;
}

void add_separator(DjVuTXT::Zone &zone, GUTF8String &text, char separator)
{
  if (text[zone.text_start+zone.text_length-1] != separator)
    {
      text += separator;
      ++zone.text_length;
    }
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
  append_text(*this, outstr, [&] {
    if (text_length == 0)
      visit_children(*this, [&](Zone &child) { child.normtext(instr, outstr); });
    else
      {
        outstr = outstr + GUTF8String(instr+text_start, text_length);
        visit_children(*this, [](Zone &child) { child.cleartext(); });
      }
  });
  if (!text_length)
    return;
  // Determine standard separator
  char sep;
  switch (ztype)
    {
    case COLUMN:
      sep = end_of_column; break;
    case REGION:
      sep = end_of_region; break;
    case PARAGRAPH: 
      sep = end_of_paragraph; break;
    case LINE:
      sep = end_of_line; break;
    case WORD:
      sep = ' '; break;
    default:
      return;
    }
  add_separator(*this, outstr, sep);
}

unsigned int 
DjVuTXT::Zone::memuse() const
{
  int memuse = sizeof(*this);
  visit_children(*this, [&](const Zone &child) { memuse += child.memuse(); });
  return memuse;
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

void 
DjVuTXT::Zone::encode(
  const GP<ByteStream> &gbs, const Zone * parent, const Zone * prev) const
{
  ByteStream &bs=*gbs;
  // Encode type
  bs.write8(ztype);
  
  // Modify text_start and bounding rectangle based on the context
  // (whether there is a previous non-zero same-level-child or parent)
  int start=text_start;
  int x=rect.xmin, y=rect.ymin;
  int width=rect.width(), height=rect.height();
  if (prev)
  {
    if (ztype==PAGE || ztype==PARAGRAPH || ztype==LINE)
    {
      // Encode offset from the lower left corner of the previous
      // child in the coord system in that corner with x to the
      // right and y down
      x=x-prev->rect.xmin;
      y=prev->rect.ymin-(y+height);
    } else // Either COLUMN or WORD or CHARACTER
    {
      // Encode offset from the lower right corner of the previous
      // child in the coord system in that corner with x to the
      // right and y up
      x=x-prev->rect.xmax;
      y=y-prev->rect.ymin;
    }
    start-=prev->text_start+prev->text_length;
  }
  else if (parent)
  {
    // Encode offset from the upper left corner of the parent
    // in the coord system in that corner with x to the right and y down
    x=x-parent->rect.xmin;
    y=parent->rect.ymax-(y+height);
    start-=parent->text_start;
  }
  // Encode rectangle
  bs.write16(0x8000+x);
  bs.write16(0x8000+y);
  bs.write16(0x8000+width);
  bs.write16(0x8000+height);
  write_zone_range(bs, *this, start);
  const Zone *prev_child = 0;
  visit_children(*this, [&](const Zone &child) {
    child.encode(gbs, this, prev_child);
    prev_child = &child;
  });
}
#endif

// Each caller reserves all its direct children before descending. Pass the
// same balance through sibling subtrees without changing the Zone ABI.
static void
decode_text_zone(DjVuTXT::Zone &zone, const GP<ByteStream> &gbs, int maxtext,
                 const DjVuTXT::Zone *parent, const DjVuTXT::Zone *prev,
                 unsigned int &remaining)
{
  ByteStream &bs=*gbs;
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
  if (prev)
  {
    if (zone.ztype==DjVuTXT::PAGE || zone.ztype==DjVuTXT::PARAGRAPH ||
        zone.ztype==DjVuTXT::LINE)
    {
      x=x+prev->rect.xmin;
      y=prev->rect.ymin-(y+height);
    } else
    {
      x=x+prev->rect.xmax;
      y=y+prev->rect.ymin;
    }
    zone.text_start+=prev->text_start+prev->text_length;
  }
  else if (parent)
  {
    x=x+parent->rect.xmin;
    y=parent->rect.ymax-(y+height);
    zone.text_start+=parent->text_start;
  }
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
    decode_text_zone(*child, gbs, maxtext, &zone, prev_child, remaining);
    prev_child = child;
    --count;
  }
}

void
DjVuTXT::Zone::decode(const GP<ByteStream> &gbs, int maxtext,
                      const Zone *parent, const Zone *prev)
{
  unsigned int remaining = DJVU_MAX_TEXT_ZONES - 1;
  reset_zone(*this);
  G_TRY
    {
      decode_text_zone(*this, gbs, maxtext, parent, prev, remaining);
    }
  G_CATCH_ALL
    reset_zone(*this);
    G_RETHROW;
  G_ENDCATCH
}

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
template<class ReadZones>
GUTF8String read_ocr(ByteStream &bs, DjVuTXT::Zone &root, int version, ReadZones read_zones)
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
  read_zones(size);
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
    page_zone.encode(gbs);
  }
}
#endif

void 
DjVuTXT::decode(const GP<ByteStream> &gbs)
{
  textUTF8 = read_ocr(*gbs, page_zone, Zone::version,
                     [&](int size) { page_zone.decode(gbs, size); });
}

GP<DjVuTXT> 
DjVuTXT::copy(void) const
{
  return new DjVuTXT(*this);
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
static void
collect_range(const DjVuTXT::Zone &zone, int start, int end,
              GList<DjVuTXT::Zone *> &result)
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
            collect_range(zone.children[pos], start, end, result);
          return;
        }
    }
  result.append(const_cast<DjVuTXT::Zone *>(&zone));
}

void
DjVuTXT::Zone::find_zones(GList<Zone *> &list, int start, int end) const
{
  collect_range(*this, start, end, list);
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

// Some files omit intermediate levels. Visit each child in document
// order and retain entries the caller has already added to the list.
static void
collect_level(const DjVuTXT::Zone &parent, int type, GList<DjVuTXT::Zone *> &zones)
{
  if (parent.ztype >= type)
    return;
  for (GPosition pos=parent.children; pos; ++pos)
    {
      const DjVuTXT::Zone &child = parent.children[pos];
      if (child.ztype == type)
        {
          DjVuTXT::Zone *match = const_cast<DjVuTXT::Zone *>(&child);
          GPosition found = zones;
          if (!zones.search(match, found))
            zones.append(match);
        }
      else if (child.ztype < type)
        collect_level(child, type, zones);
    }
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
    {
      GList<DjVuTXT::Zone *> zones;
      collect_range(root, start, end, zones);
      for (GPosition pos=zones; pos; ++pos)
        collect_boxes(*zones[pos], boxes, padding >= 0 ? &padding : 0);
    }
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


// Prefer the paragraph with the greatest fraction of its area covered.
// A tie keeps the first paragraph in document order.
static const DjVuTXT::Zone *
selected_paragraph(const GList<DjVuTXT::Zone *> &paragraphs, const GRect &box)
{
  const DjVuTXT::Zone *selected = 0;
  float best = 0;
  for (GPosition pos = paragraphs; pos; ++pos)
    {
      GRect rect = paragraphs[pos]->rect;
      const int area = rect.area();
      if (rect.intersect(rect, box))
        {
          const float fraction = rect.area() / (float)area;
          if (fraction > best)
            {
              best = fraction;
              selected = paragraphs[pos];
            }
        }
    }
  return selected;
}

static void
selected_lines(const DjVuTXT &page, const GRect &box, GList<DjVuTXT::Zone *> &lines)
{
  GList<DjVuTXT::Zone *> zones;
  page.get_zones(DjVuTXT::PARAGRAPH, &page.page_zone, zones);
  // OCR without paragraph structure falls back to all lines on the page.
  const DjVuTXT::Zone *parent = zones.isempty() ? &page.page_zone : selected_paragraph(zones, box);
  if (!parent)
    return;
  zones.empty();
  page.get_zones(DjVuTXT::LINE, parent, zones);
  for (GPosition pos = zones; pos; ++pos)
    {
      GRect rect = zones[pos]->rect;
      const int half = rect.height() / 2;
      if (rect.intersect(rect, box) && rect.height() > half)
        lines.append(zones[pos]);
    }
}

// On a multi-line selection, take the suffix of the first line and the
// prefix of the last. The API returns that last prefix in reverse order.
static void
append_line_edge(const GList<DjVuTXT::Zone *> &words, const GRect &box,
                 bool reverse, GList<DjVuTXT::Zone *> &result)
{
  bool started = false;
  GPosition pos = words;
  if (reverse)
    pos = words.lastpos();
  while (pos)
    {
      GRect rect = words[pos]->rect;
      if (started || rect.intersect(rect, box))
        {
          result.append(words[pos]);
          started = true;
        }
      if (reverse)
        --pos;
      else
        ++pos;
    }
}

static void
selected_words(const GList<DjVuTXT::Zone *> &lines, const GRect &box,
               GList<DjVuTXT::Zone *> &result)
{
  const int count = lines.size();
  int index = 0;
  for (GPosition line = lines; line; ++line, ++index)
    {
      GList<DjVuTXT::Zone *> words;
      collect_level(*lines[line], DjVuTXT::WORD, words);
      if (count > 1 && (index == 0 || index == count - 1))
        append_line_edge(words, box, index == count - 1, result);
      else
        for (GPosition word = words; word; ++word)
          {
            GRect rect = words[word]->rect;
            if (count > 1 || rect.intersect(rect, box))
              result.append(words[word]);
          }
    }
}

GList<DjVuTXT::Zone *>
DjVuTXT::find_text_in_rect(GRect target_rect, GUTF8String &text) const
{
  GList<Zone *> result, lines;
  selected_lines(*this, target_rect, lines);
  selected_words(lines, target_rect, result);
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

static GUTF8String
indent ( int spaces)
{
  GUTF8String ret;
  for( int i = 0 ; i < spaces ; i++ )
    ret += ' ';
  return ret;
}

static const char *tags[8]=
{ 0,
  "HIDDENTEXT",
  "PAGECOLUMN",
  "REGION",
  "PARAGRAPH",
  "LINE",
  "WORD",
  "CHARACTER" };
static const int tags_size=sizeof(tags)/sizeof(const char *);

static GUTF8String
start_tag(const DjVuTXT::ZoneType zone)
{
  GUTF8String retval;
  if((tags_size > (int)zone)&&((int)zone > 0))
  {
    switch (zone)
    {
      case DjVuTXT::CHARACTER:
        retval="<"+GUTF8String(tags[zone])+">";
        break;
      case DjVuTXT::WORD:
        retval=indent(2*(int)zone+2)+"<"+tags[zone]+">";
        break;
      default:
        retval=indent(2*(int)zone+2)+"<"+tags[zone]+">\n";
        break;
    }
  }
  return retval;
}

static GUTF8String
start_tag(const DjVuTXT::ZoneType zone, const GUTF8String &attributes)
{
  GUTF8String retval;
  if((tags_size > (int)zone)&&((int)zone > 0))
  {
    switch (zone)
    {
      case DjVuTXT::CHARACTER:
        retval="<"+GUTF8String(tags[zone])+" "+attributes+">";
        break;
      case DjVuTXT::WORD:
        retval=indent(2*(int)zone+2)+"<"+tags[zone]+" "+attributes+">";
        break;
      default:
        retval=indent(2*(int)zone+2)+"<"+tags[zone]+" "+attributes+">\n";
        break;
    }
  }
  return retval;
}

static inline GUTF8String
start_tag(const int layer)
{
  return start_tag((const DjVuTXT::ZoneType)layer);
}


static GUTF8String
end_tag(const DjVuTXT::ZoneType zone)
{
  GUTF8String retval;
  if((tags_size > (int)zone)&&((int)zone >= 0))
  {
    switch (zone)
    {
      case DjVuTXT::CHARACTER:
        retval="</"+GUTF8String(tags[zone])+">";
        break;
      case DjVuTXT::WORD:
        retval="</"+GUTF8String(tags[zone])+">\n";
        break;
      default:
        retval=indent(2*(int)zone+2)+"</"+tags[zone]+">\n";
        break;
    }
  }
  return retval;
}

static inline GUTF8String
end_tag(const int layer)
{
  return end_tag((const DjVuTXT::ZoneType)layer);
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
//  DEBUG_MSG( "--zonetype=" << zone.ztype << "\n" );

  const GUTF8String xindent(indent( 2 * zone.ztype + 2 ));
  GPosition pos=zone.children;
  // Build attribute string
  if( ! pos )
  {
    GUTF8String coords;
    coords.format("coords=\"%d,%d,%d,%d\"",
      zone.rect.xmin, WindowHeight - 1 - zone.rect.ymin,
      zone.rect.xmax, WindowHeight - 1 - zone.rect.ymax);
    const int start=zone.text_start;
    const int end=textUTF8.firstEndSpace(start,zone.text_length);
    str_out.writestring(start_tag(zone.ztype,coords));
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


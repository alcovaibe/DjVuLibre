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

#include "GException.h"
#include "ByteStream.h"
#include "BSByteStream.h"
#include "DjVuPalette.h"
#include <utility>

#include <stddef.h>
#include <stdlib.h>
#include <math.h>


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif


#define CUBEBITS  4
#define CUBESIDE  (1<<CUBEBITS)
#define CUBESIZE  (CUBESIDE*CUBESIDE*CUBESIDE)

#define RMUL 5
#define GMUL 9
#define BMUL 2
#define SMUL (RMUL+GMUL+BMUL)

#define MAXPALETTESIZE 65535 // Limit for a 16 bit unsigned read.

#define fmin fltmin // clash with existing fmin

inline unsigned char 
umax(unsigned char a, unsigned char b) 
{ return (a>b) ? a : b; }

inline unsigned char 
umin(unsigned char a, unsigned char b) 
{ return (a>b) ? b : a; }

inline float 
fmin(float a, float b)
{ return (a>b) ? b : a; }



// ------- DJVUPALETTE


DjVuPalette::DjVuPalette()
  : mask(0)
{
}

DjVuPalette::~DjVuPalette() = default;

DjVuPalette& 
DjVuPalette::operator=(const DjVuPalette &ref)
{
  if (this != &ref)
    {
      histogram_clear();
      pmap.clear();
      palette = ref.palette;
      colordata = ref.colordata;
    }
  return *this;
}

DjVuPalette::DjVuPalette(const DjVuPalette &ref)
  : mask(0)
{
  this->operator=(ref);
}



// -------- HISTOGRAM ALLOCATION

// Merge adjacent color bins without invalidating the old histogram if
// allocating a bucket fails. The mask and entries must change together.
static void
merge_bins(const GMap<int,int> &source, GMap<int,int> &dest, int mask)
{
  for (GPosition p = source; p; ++p)
    dest[source.key(p) | mask] += source[p];
}

void
DjVuPalette::allocate_hist()
{
  if (!hist.entries)
    {
      hist.initialize();
      mask = 0;
      return;
    }
  const int next_mask = (mask << 1) | 0x010101;
  ColorMap reduced;
  reduced.initialize();
  merge_bins(*hist.entries, *reduced.entries, next_mask);
  std::swap(hist.entries, reduced.entries);
  mask = next_mask;
}


// -------- PALETTE COMPUTATION


#ifndef NEED_DECODER_ONLY

struct PData
{
  unsigned char p[3];
  int w;
};

struct PBox 
{
  PData *data;
  int colors;
  int boxsize;
  int sum;
};

// Keep the qsort adapters independent of the histogram sample layout.
static int
compare_sample(const void *a, const void *b, int channel)
{
  return static_cast<const PData *>(a)->p[channel]
       - static_cast<const PData *>(b)->p[channel];
}

int
DjVuPalette::bcomp (const void *a, const void *b)
{
  return compare_sample(a, b, 0);
}

int
DjVuPalette::gcomp (const void *a, const void *b)
{
  return compare_sample(a, b, 1);
}

int
DjVuPalette::rcomp (const void *a, const void *b)
{
  return compare_sample(a, b, 2);
}

int
DjVuPalette::lcomp (const void *a, const void *b)
{
  unsigned char *aa = ((PColor*)a)->p;
  unsigned char *bb = ((PColor*)b)->p;
  if (aa[3] != bb[3])
    return aa[3]-bb[3];
  else if (aa[2] != bb[2])
    return aa[2]-bb[2];
  else if (aa[1] != bb[1])
    return aa[1]=bb[1];
  else
    return aa[0]-bb[0];
}

// Return the widest BGR channel. Ties prefer green, then red, then blue.
static int
split_channel(PBox &box)
{
  unsigned char low[3], high[3];
  for (int c = 0; c < 3; ++c)
    low[c] = high[c] = box.data[0].p[c];
  for (int j = 1; j < box.colors; ++j)
    for (int c = 0; c < 3; ++c)
      {
        low[c] = umin(low[c], box.data[j].p[c]);
        high[c] = umax(high[c], box.data[j].p[c]);
      }
  int widest = 1;
  if (high[2]-low[2] > high[widest]-low[widest])
    widest = 2;
  if (high[0]-low[0] > high[widest]-low[widest])
    widest = 0;
  box.boxsize = high[widest]-low[widest];
  return widest;
}

// The input is sorted along the widest channel. Split at the weighted
// median and reinsert both halves in descending population order.
static void
split_palette_box(GList<PBox> &boxes, GPosition p)
{
  PBox &lower = boxes[p];
  int count = 0;
  int sum = 0;
  while (count < lower.colors-1 && sum+sum < lower.sum)
    sum += lower.data[count++].w;
  const PBox upper = { lower.data+count, lower.colors-count, 256, lower.sum-sum };
  lower.colors = count;
  lower.sum = sum;
  GPosition q;
  for (q = p; q; ++q)
    if (boxes[q].sum < upper.sum)
      break;
  boxes.insert_before(q, upper);
  for (q = p; q; ++q)
    if (boxes[q].sum < lower.sum)
      break;
  boxes.insert_before(q, boxes, p);
}

using CompareChannel = int (CALLINGCONVENTION *)(const void *, const void *);

// Paul Heckbert, "Color Image Quantization for Frame Buffer Display",
// SIGGRAPH '82, p. 297. Boxes borrow consecutive ranges of the histogram
// samples. Finish collecting all samples before creating those ranges.
static void
collect_samples(const GMap<int,int> &hist, PData *samples, GList<PBox> &boxes)
{
  int sum = 0, count = 0;
  for (GPosition p = hist; p; ++p)
    {
      PData &data = samples[count++];
      const int key = hist.key(p);
      data.p[0] = (key>>16) & 0xff;
      data.p[1] = (key>>8) & 0xff;
      data.p[2] = key & 0xff;
      data.w = hist[p];
      sum += data.w;
    }
  const PBox initial = { samples, count, 256, sum };
  boxes.append(initial);
}

static void
partition_samples(GList<PBox> &boxes, int maxcolors, int minboxsize,
                  const CompareChannel *compare)
{
  while (boxes.size() < maxcolors)
    {
      GPosition p;
      for (p = boxes; p; ++p)
        if (boxes[p].colors >= 2 && boxes[p].boxsize > minboxsize)
          break;
      if (!p)
        break;
      PBox &box = boxes[p];
      const int channel = split_channel(box);
      if (box.boxsize <= minboxsize)
        continue;
      qsort(box.data, box.colors, sizeof(PData), compare[channel]);
      split_palette_box(boxes, p);
    }
}

static void
representative_color(const PBox &box, unsigned char *color)
{
  float bsum = 0, gsum = 0, rsum = 0;
  for (int j = 0; j < box.colors; ++j)
    {
      const float weight = (float)box.data[j].w;
      bsum += box.data[j].p[0] * weight;
      gsum += box.data[j].p[1] * weight;
      rsum += box.data[j].p[2] * weight;
    }
  color[0] = (unsigned char) fmin(255, bsum / box.sum);
  color[1] = (unsigned char) fmin(255, gsum / box.sum);
  color[2] = (unsigned char) fmin(255, rsum / box.sum);
  color[3] = (color[0]*BMUL + color[1]*GMUL + color[2]*RMUL) / SMUL;
}

template<class Palette>
static void
median_cut(const GMap<int,int> *hist, int maxcolors, int minboxsize,
           const CompareChannel *compare, Palette &palette)
{
  if (!hist)
    G_THROW( ERR_MSG("DjVuPalette.no_color") );
  if (maxcolors < 1 || maxcolors > MAXPALETTESIZE)
    G_THROW( ERR_MSG("DjVuPalette.many_colors") );
  // One sample per distinct bin. Allocate once before taking any pointers.
  GTArray<PData> samples(0, hist->size()-1);
  GList<PBox> boxes;
  collect_samples(*hist, samples, boxes);
  partition_samples(boxes, maxcolors, minboxsize, compare);
  palette.empty();
  palette.resize(0, boxes.size()-1);
  int index = 0;
  for (GPosition p = boxes; p; ++p)
    representative_color(boxes[p], palette[index++].p);
}

int
DjVuPalette::compute_palette(int maxcolors, int minboxsize)
{
  const CompareChannel compare[] = {bcomp, gcomp, rcomp};
  median_cut(hist.entries, maxcolors, minboxsize, compare, palette);
  // Save dominant color
  PColor dcolor = palette[0];
  // Sort palette colors in luminance order
  qsort((PColor*)palette, palette.size(), sizeof(PColor), lcomp);
  // Clear invalid data
  colordata.empty();
  pmap.clear();
  // Return dominant color
  return color_to_index_slow(dcolor.p);
}



int 
DjVuPalette::compute_pixmap_palette(const GPixmap &pm, int ncolors, int minboxsize)
{
  // Prepare histogram
  histogram_clear();
  { // extra nesting for windows
    for (int j=0; j<(int)pm.rows(); j++)
    {
      const GPixel *p = pm[j];
      for (int i=0; i<(int)pm.columns(); i++)
        histogram_add(p[i], 1);
    }
  }
  // Compute palette
  return compute_palette(ncolors, minboxsize);
}


#endif




// -------- QUANTIZATION


void
DjVuPalette::allocate_pmap()
{
  pmap.initialize();
}

// Equal distances keep the first entry. An exact match cannot be improved.
template<class Colors>
static int
nearest_color(const Colors &colors, const unsigned char *bgr)
{
  const int ncolors = colors.size();
  if (!ncolors)
    G_THROW( ERR_MSG("DjVuPalette.not_init") );
  const auto *pal = &colors[0];
  int found = 0;
  int founddist = 3*256*256;
  for (int i = 0; i < ncolors; ++i)
    {
      const int bd = bgr[0] - pal[i].p[0];
      const int gd = bgr[1] - pal[i].p[1];
      const int rd = bgr[2] - pal[i].p[2];
      const int dist = bd*bd + gd*gd + rd*rd;
      if (dist < founddist)
        {
          if (!dist)
            return i;
          found = i;
          founddist = dist;
        }
    }
  return found;
}

int
DjVuPalette::color_to_index_slow(const unsigned char *bgr)
{
  const int found = nearest_color(palette, bgr);
  pmap.cache((bgr[0]<<16)|(bgr[1]<<8)|bgr[2], found);
  return found;
}


#ifndef NEED_DECODER_ONLY

void 
DjVuPalette::quantize(GPixmap &pm)
{
  { // extra nesting for windows
    for (int j=0; j<(int)pm.rows(); j++)
    {
      GPixel *p = pm[j];
      for (int i=0; i<(int)pm.columns(); i++)
        index_to_color(color_to_index(p[i]), p[i]);
    }
  }
}

int 
DjVuPalette::compute_palette_and_quantize(GPixmap &pm, int maxcolors, int minboxsize)
{
  int result = compute_pixmap_palette(pm, maxcolors, minboxsize);
  quantize(pm);
  return result;
}

// The fourth byte belongs to palette ordering. Correct only the BGR samples.
template<class Color>
static void
correct_colors(Color *entries, int count, double corr)
{
  GTArray<GPixel> pixels(0, count-1);
  for (int i = 0; i < count; ++i)
    {
      pixels[i].b = entries[i].p[0];
      pixels[i].g = entries[i].p[1];
      pixels[i].r = entries[i].p[2];
    }
  GPixmap::color_correct(corr, pixels, count);
  for (int i = 0; i < count; ++i)
    {
      entries[i].p[0] = pixels[i].b;
      entries[i].p[1] = pixels[i].g;
      entries[i].p[2] = pixels[i].r;
    }
}

void
DjVuPalette::color_correct(double corr)
{
  if (palette.size() > 0)
    {
      correct_colors(&palette[0], palette.size(), corr);
      pmap.clear();
    }
}

#endif


// -------- ENCODE AND DECODE

#define DJVUPALETTEVERSION 0

// Standalone RGB triples and the BGR triples in a palette chunk share
// the same in-memory layout. The fourth byte is never serialized.
enum class ChannelOrder { RGB, BGR };

template<class Colors>
static void
write_entries(ByteStream &bs, const Colors &colors, ChannelOrder order)
{
  const int first = order == ChannelOrder::RGB ? 2 : 0;
  for (int c = 0; c < colors.size(); ++c)
    {
      const unsigned char *p = colors[c].p;
      const unsigned char triple[] = {p[first], p[1], p[2-first]};
      bs.writall(triple, sizeof(triple));
    }
}

template<class Colors>
static void
read_entries(ByteStream &bs, Colors &colors, int count, ChannelOrder order)
{
  if (count < 0)
    G_THROW(ERR_MSG("DjVuPalette.bad_palette"));
  colors.resize(0, count-1);
  const int first = order == ChannelOrder::RGB ? 2 : 0;
  for (int c = 0; c < count; ++c)
    {
      unsigned char p[3];
      if (bs.readall(p, sizeof(p)) != sizeof(p))
        G_THROW(ERR_MSG("DjVuPalette.bad_palette"));
      unsigned char *entry = colors[c].p;
      entry[0] = p[first];
      entry[1] = p[1];
      entry[2] = p[2-first];
      // Preserve the legacy ordering byte, computed in stream order.
      entry[3] = (p[0]*BMUL+p[1]*GMUL+p[2]*RMUL)/SMUL;
    }
}

void
DjVuPalette::encode_rgb_entries(ByteStream &bs) const
{
  write_entries(bs, palette, ChannelOrder::RGB);
}

// The index count is uncompressed. The following indices form a single
// BZZ stream, flushed before returning to the enclosing chunk writer.
static void
write_indices(const GP<ByteStream> &output, const GTArray<short> &indices)
{
  output->write24(indices.size());
  GP<ByteStream> compressed = BSByteStream::create(output, 50);
  for (int i = 0; i < indices.size(); ++i)
    compressed->write16(indices[i]);
}

static void
read_indices(const GP<ByteStream> &input, int palettesize, GTArray<short> &indices)
{
  const int count = input->read24();
  if (count < 0)
    G_THROW(ERR_MSG("DjVuPalette.bad_palette"));
  indices.resize(0, count-1);
  GP<ByteStream> compressed = BSByteStream::create(input);
  for (int i = 0; i < count; ++i)
    {
      const short index = compressed->read16();
      if (index < 0 || index >= palettesize)
        G_THROW(ERR_MSG("DjVuPalette.bad_palette"));
      indices[i] = index;
    }
}

void 
DjVuPalette::encode(GP<ByteStream> gbs) const
{
  ByteStream &bs=*gbs;
  const int palettesize = palette.size();
  const int datasize = colordata.size();
  // Code version number
  int version = DJVUPALETTEVERSION;
  if (datasize>0) version |= 0x80;
  bs.write8(version);
  // Code palette
  bs.write16(palettesize);
  write_entries(bs, palette, ChannelOrder::BGR);
  if (datasize > 0)
    write_indices(gbs, colordata);
}

void 
DjVuPalette::decode_rgb_entries(ByteStream &bs, const int palettesize)
{
  GTArray<PColor> replacement;
  read_entries(bs, replacement, palettesize, ChannelOrder::RGB);
  pmap.clear();
  palette.steal(replacement);
}

// Validate the complete chunk before replacing either array or clearing
// the lookup cache. A malformed index can follow otherwise valid colors.
template<class Colors>
static void
read_palette(const GP<ByteStream> &gbs, Colors &colors, GTArray<short> &indices)
{
  ByteStream &bs = *gbs;
  const int version = bs.read8();
  if ((version & 0x7f) != DJVUPALETTEVERSION)
    G_THROW(ERR_MSG("DjVuPalette.bad_version"));
  const int count = bs.read16();
  if (count > MAXPALETTESIZE)
    G_THROW(ERR_MSG("DjVuPalette.bad_palette"));
  read_entries(bs, colors, count, ChannelOrder::BGR);
  if (version & 0x80)
    read_indices(gbs, count, indices);
}

void
DjVuPalette::decode(GP<ByteStream> gbs)
{
  GTArray<PColor> colors;
  GTArray<short> indices;
  read_palette(gbs, colors, indices);
  histogram_clear();
  pmap.clear();
  palette.steal(colors);
  colordata.steal(indices);
}

#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif


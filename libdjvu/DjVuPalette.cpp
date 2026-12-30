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
  : mask(0), hist(0), pmap(0)
{
}

DjVuPalette::~DjVuPalette()
{
  delete hist;
  delete pmap;
}

DjVuPalette& 
DjVuPalette::operator=(const DjVuPalette &ref)
{
  if (this != &ref)
    {
      delete hist;
      delete pmap;
      mask = 0;
      palette = ref.palette;
      colordata = ref.colordata;
    }
  return *this;
}

DjVuPalette::DjVuPalette(const DjVuPalette &ref)
  : mask(0), hist(0), pmap(0)
{
  this->operator=(ref);
}



// -------- HISTOGRAM ALLOCATION

void
DjVuPalette::allocate_hist()
{
  if (! hist)
    {
      hist = new GMap<int,int>;
      mask = 0;
    }
  else
    {
      GMap<int,int> *old = hist;
      hist = new GMap<int,int>;
      mask = (mask<<1)|(0x010101);
      for (GPosition p = *old; p; ++p)
        {
          int k = old->key(p);
          int w = (*old)[p];
          (*hist)[k | mask] += w;
        }
      delete old;
    }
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
int
DjVuPalette::bcomp (const void *a, const void *b)
{
  return ((PData*)a)->p[0] - ((PData*)b)->p[0];
}

int

DjVuPalette::gcomp (const void *a, const void *b)
{
  return ((PData*)a)->p[1] - ((PData*)b)->p[1];
}

int
DjVuPalette::rcomp (const void *a, const void *b)
{
  return ((PData*)a)->p[2] - ((PData*)b)->p[2];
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
collect_samples(GMap<int,int> &hist, GTArray<PData> &samples, GList<PBox> &boxes)
{
  int sum = 0, count = 0;
  for (GPosition p = hist; p; ++p)
    {
      samples.touch(count);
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
median_cut(GMap<int,int> &hist, int maxcolors, int minboxsize,
           const CompareChannel *compare, Palette &palette)
{
  GTArray<PData> samples;
  GList<PBox> boxes;
  collect_samples(hist, samples, boxes);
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
  if (!hist)
    G_THROW( ERR_MSG("DjVuPalette.no_color") );
  if (maxcolors<1 || maxcolors>MAXPALETTESIZE)
    G_THROW( ERR_MSG("DjVuPalette.many_colors") );
  const CompareChannel compare[] = {bcomp, gcomp, rcomp};
  median_cut(*hist, maxcolors, minboxsize, compare, palette);
  // Save dominant color
  PColor dcolor = palette[0];
  // Sort palette colors in luminance order
  qsort((PColor*)palette, palette.size(), sizeof(PColor), lcomp);
  // Clear invalid data
  colordata.empty();
  delete pmap;
  pmap = 0;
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
  if (! pmap)
    pmap = new GMap<int,int>;
}

int 
DjVuPalette::color_to_index_slow(const unsigned char *bgr)
{
  PColor *pal = palette;
  const int ncolors = palette.size();
  if (! ncolors)
    G_THROW( ERR_MSG("DjVuPalette.not_init") );
  // Should be able to do better
  int found = 0;
  int founddist = 3*256*256;
  { // extra nesting for windows
    for (int i=0; i<ncolors; i++)
    {
      int bd = bgr[0] - pal[i].p[0];
      int gd = bgr[1] - pal[i].p[1];
      int rd = bgr[2] - pal[i].p[2];
      int dist = (bd*bd)+(gd*gd)+(rd*rd);
      if (dist < founddist)
        {
          found = i;
          founddist = dist;
        }
    }
  }
  // Store in pmap
  if (pmap && pmap->size()<0x8000)
    {
      int key = (bgr[0]<<16)|(bgr[1]<<8)|(bgr[2]);
      (*pmap)[key] = found;
    }
  // Return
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
    correct_colors(&palette[0], palette.size(), corr);
}

#endif


// -------- ENCODE AND DECODE

#define DJVUPALETTEVERSION 0

void
DjVuPalette::encode_rgb_entries(ByteStream &bs) const
{
  const int palettesize = palette.size();
  { // extra nesting for windows
    for (int c=0; c<palettesize; c++)
    {
      unsigned char p[3];
      p[2] = palette[c].p[0];
      p[1] = palette[c].p[1];
      p[0] = palette[c].p[2];
      bs.writall((const void*)p, 3);
    }
  }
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
  { // extra nesting for windows
    for (int c=0; c<palettesize; c++)
    {
      unsigned char p[3];
      p[0] = palette[c].p[0];
      p[1] = palette[c].p[1];
      p[2] = palette[c].p[2];
      bs.writall((const void*)p, 3);
    }
  }
  if (datasize > 0)
    write_indices(gbs, colordata);
}

void 
DjVuPalette::decode_rgb_entries(ByteStream &bs, const int palettesize)
{
  palette.resize(0,palettesize-1);
  { // extra nesting for windows
    for (int c=0; c<palettesize; c++)
    {
      unsigned char p[3];
      bs.readall((void*)p, 3);
      palette[c].p[0] = p[2];
      palette[c].p[1] = p[1];
      palette[c].p[2] = p[0];
      palette[c].p[3] = (p[0]*BMUL+p[1]*GMUL+p[2]*RMUL)/SMUL;
    }
  }
}

void 
DjVuPalette::decode(GP<ByteStream> gbs)
{
  ByteStream &bs=*gbs;
  // Make sure that everything is clear
  delete hist;
  delete pmap;
  hist = 0;
  pmap = 0;
  mask = 0;
  // Code version
  int version = bs.read8();
  if ( (version & 0x7f) != DJVUPALETTEVERSION)
    G_THROW( ERR_MSG("DjVuPalette.bad_version") );
  // Code palette
  const int palettesize = bs.read16();
  if (palettesize<0 || palettesize>MAXPALETTESIZE)
    G_THROW( ERR_MSG("DjVuPalette.bad_palette") );
  palette.resize(0,palettesize-1);
  { // extra nesting for windows
    for (int c=0; c<palettesize; c++)
    {
      unsigned char p[3];
      bs.readall((void*)p, 3);
      palette[c].p[0] = p[0];
      palette[c].p[1] = p[1];
      palette[c].p[2] = p[2];
      palette[c].p[3] = (p[0]*BMUL+p[1]*GMUL+p[2]*RMUL)/SMUL;
    }
  }
  if (version & 0x80)
    read_indices(gbs, palettesize, colordata);
}

#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif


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
// Lizardtech has split the corresponding cpp file into a decoder and an encoder.
// Only superficial changes.  The meat is mine.

#include "JB2Image.h"
#include "GThreads.h"
#include "GRect.h"
#include "GBitmap.h"
#include <string.h>


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif

////////////////////////////////////////
//// CLASS JB2DICT: IMPLEMENTATION
////////////////////////////////////////


JB2Dict::JB2Dict()
  : inherited_shapes(0)
{
}

void
JB2Dict::init()
{
  inherited_shapes = 0;
  inherited_dict = 0;
  shapes.empty();
}

JB2Shape &
JB2Dict::get_shape(const int shapeno)
{
  JB2Shape *retval;
  if(shapeno >= inherited_shapes)
  {
    retval=&shapes[shapeno - inherited_shapes];
  }else if(inherited_dict)
  {
    retval=&(inherited_dict->get_shape(shapeno));
  }else
  {
    G_THROW( ERR_MSG("JB2Image.bad_number") );
  }
  return *retval;
}

const JB2Shape &
JB2Dict::get_shape(const int shapeno) const
{
  const JB2Shape *retval;
  if(shapeno >= inherited_shapes)
  {
    retval=&shapes[shapeno - inherited_shapes];
  }else if(inherited_dict)
  {
    retval=&(inherited_dict->get_shape(shapeno));
  }else
  {
    G_THROW( ERR_MSG("JB2Image.bad_number") );
  }
  return *retval;
}

void 
JB2Dict::set_inherited_dict(const GP<JB2Dict> &dict)
{
  if (shapes.size() > 0)
    G_THROW( ERR_MSG("JB2Image.cant_set") );
  if (inherited_dict)
    G_THROW( ERR_MSG("JB2Image.cant_change") );
  inherited_dict = dict; 
  inherited_shapes = dict->get_shape_count();
  // Make sure that inherited bitmaps are marked as shared
  for (int i=0; i<inherited_shapes; i++)
    {
      JB2Shape &jshp = dict->get_shape(i);
      if (jshp.bits) jshp.bits->share();
    }
}

void
JB2Dict::compress()
{
  for (int i=shapes.lbound(); i<=shapes.hbound(); i++)
    shapes[i].bits->compress();
}

unsigned int
JB2Dict::get_memory_usage() const
{
  unsigned int usage = sizeof(JB2Dict);
  usage += sizeof(JB2Shape) * shapes.size();
  for (int i=shapes.lbound(); i<=shapes.hbound(); i++)
    if (shapes[i].bits)
      usage += shapes[i].bits->get_memory_usage();
  return usage;
}

int  
JB2Dict::add_shape(const JB2Shape &shape)
{
  if (shape.parent >= get_shape_count())
    G_THROW( ERR_MSG("JB2Image.bad_parent_shape") );
  int index = shapes.size();
  shapes.touch(index);
  shapes[index] = shape;
  return index + inherited_shapes;
}

void 
JB2Dict::encode(const GP<ByteStream> &gbs) const
{
  JB2Codec codec(true);
  codec.init(gbs);
  codec.code(const_cast<JB2Dict *>(this));
}

void 
JB2Dict::decode(const GP<ByteStream> &gbs, JB2DecoderCallback *cb, void *arg)
{
  init();
  JB2Codec codec(false);
  codec.init(gbs);
  codec.set_dict_callback(cb,arg);
  codec.code(this);
}



////////////////////////////////////////
//// CLASS JB2IMAGE: IMPLEMENTATION
////////////////////////////////////////


JB2Image::JB2Image(void)
  : width(0), height(0), reproduce_old_bug(false)
{
}

void
JB2Image::init(void)
{
  width = height = 0;
  blits.empty();
  JB2Dict::init();
}

unsigned int
JB2Image::get_memory_usage() const
{
  unsigned int usage = JB2Dict::get_memory_usage();
  usage += sizeof(JB2Image) - sizeof(JB2Dict);
  usage += sizeof(JB2Blit) * blits.size();
  return usage;
}

void 
JB2Image::set_dimension(int awidth, int aheight)
{
  width = awidth;
  height = aheight;
}

int  
JB2Image::add_blit(const JB2Blit &blit)
{
  if (blit.shapeno >= (unsigned int)get_shape_count())
    G_THROW( ERR_MSG("JB2Image.bad_shape") );
  int index = blits.size();
  blits.touch(index);
  blits[index] = blit;
  return index;
}

GP<GBitmap>
JB2Image::get_bitmap(int subsample, int align) const
{
  if (width==0 || height==0)
    G_THROW( ERR_MSG("JB2Image.cant_create") );
  int swidth = (width + subsample - 1) / subsample;
  int sheight = (height + subsample - 1) / subsample;
  int border = ((swidth + align - 1) & ~(align - 1)) - swidth;
  GP<GBitmap> bm = GBitmap::create(sheight, swidth, border);
  bm->set_grays(1+subsample*subsample);
  for (int blitno = 0; blitno < get_blit_count(); blitno++)
    {
      const JB2Blit *pblit = get_blit(blitno);
      const JB2Shape  &pshape = get_shape(pblit->shapeno);
      if (pshape.bits)
        bm->blit(pshape.bits, pblit->left, pblit->bottom, subsample);
    }
  return bm;
}

GP<GBitmap>
JB2Image::get_bitmap(const GRect &rect, int subsample, int align, int dispy) const
{
  if (width==0 || height==0)
    G_THROW( ERR_MSG("JB2Image.cant_create") );
  int rxmin = rect.xmin * subsample;
  int rymin = rect.ymin * subsample;
  int swidth = rect.width();
  int sheight = rect.height();
  int border = ((swidth + align - 1) & ~(align - 1)) - swidth;
  GP<GBitmap> bm = GBitmap::create(sheight, swidth, border);
  bm->set_grays(1+subsample*subsample);
  for (int blitno = 0; blitno < get_blit_count(); blitno++)
    {
      const JB2Blit *pblit = get_blit(blitno);
      const JB2Shape  &pshape = get_shape(pblit->shapeno);
      if (pshape.bits)
        bm->blit(pshape.bits, pblit->left-rxmin, pblit->bottom-rymin+dispy, subsample);
    }
  return bm;
}

void 
JB2Image::encode(const GP<ByteStream> &gbs) const
{
  JB2Codec codec(true);
  codec.init(gbs);
  codec.code(const_cast<JB2Image *>(this));
}

void 
JB2Image::decode(const GP<ByteStream> &gbs, JB2DecoderCallback *cb, void *arg)
{
  init();
  JB2Codec codec(false);
  codec.init(gbs);
  codec.set_dict_callback(cb,arg);
  codec.code(this);
}



////////////////////////////////////////
//// CLASS JB2CODEC : IMPLEMENTATION
////////////////////////////////////////



#define START_OF_DATA                   (0)
#define NEW_MARK                        (1)
#define NEW_MARK_LIBRARY_ONLY           (2)
#define NEW_MARK_IMAGE_ONLY             (3)
#define MATCHED_REFINE                  (4)
#define MATCHED_REFINE_LIBRARY_ONLY     (5)
#define MATCHED_REFINE_IMAGE_ONLY       (6)
#define MATCHED_COPY                    (7)
#define NON_MARK_DATA                   (8)
#define REQUIRED_DICT_OR_RESET          (9)
#define PRESERVED_COMMENT               (10)
#define END_OF_DATA                     (11)



// STATIC DATA MEMBERS

static const int BIGPOSITIVE = 262142;
static const int BIGNEGATIVE = -262143;
static const int CELLCHUNK = 20000;
static const int CELLEXTRA =   500;


// CONSTRUCTOR

JB2Dict::JB2Codec::JB2Codec(const bool xencoding)
  : cbfunc(0),
    cbarg(0),
    encoding(xencoding),
    cur_ncell(0),
    cells(CELLCHUNK+CELLEXTRA),
    record(),
    absolute(),
    offset_type_dist(0),
    relative(),
    placement(),
    bitmap()
{
  // Initialize numcoder
  cells.bitcells[0] = 0; // dummy cell
  cells.leftcell[0] = cells.rightcell[0] = 0;
  cur_ncell = 1;
}

JB2Dict::JB2Codec::~JB2Codec() {}

void
JB2Dict::JB2Codec::init(const GP<ByteStream> &gbs)
{
  gzp = ZPCodec::create(gbs, encoding, true);
}

void 
JB2Dict::JB2Codec::reset_numcoder()
{
  record.dist_comment_byte = 0;
  record.dist_comment_length = 0;
  record.dist_record_type = 0;
  record.dist_match_index = 0;
  absolute = AbsoluteContexts();
  relative = RelativeContexts();
  cells.clear();
  cur_ncell = 1;
}


void 
JB2Dict::JB2Codec::set_dict_callback(JB2DecoderCallback *cb, void *arg)
{
  cbfunc = cb;
  cbarg = arg;
}


// CODE NUMBERS

inline void
JB2Dict::JB2Codec::CodeBit(int &bit, BitContext &ctx)
{
  if (encoding)
    gzp->encoder(bit, ctx);
  else
    bit = gzp->decoder(ctx);
}

namespace {
// An uninitialized context can be either an external root or one of the
// two child slots of a numbered cell. Keep the parent index across resize.
template<class Cells>
static inline void
allocate_number_cell(Cells &cells, int &next, unsigned int *&slot,
                     unsigned int parent, bool right)
{
  const int capacity = cells.gbitcells;
  if (next >= capacity)
    {
      cells.resize(capacity + CELLCHUNK);
      if (parent)
        slot = (right ? cells.rightcell : cells.leftcell) + parent;
    }
  *slot = next++;
  cells.bitcells[*slot] = 0;
  cells.leftcell[*slot] = cells.rightcell[*slot] = 0;
}

// A JB2 integer starts with its sign, followed by a unary magnitude
// prefix and a binary search inside the selected range.
struct NumberSearch
{
  enum Phase { sign, prefix, suffix };
  Phase phase;
  bool negative;
  int cutoff, range;

  NumberSearch() : phase(sign), negative(false), cutoff(0), range(0) {}

  void advance(bool decision, int &value, int &low, int &high)
  {
    switch (phase)
      {
      case sign:
        negative = !decision;
        if (negative)
          {
            value = -value - 1;
            const int old_low = low;
            low = -high - 1;
            high = -old_low - 1;
          }
        phase = prefix;
        cutoff = 1;
        break;
      case prefix:
        if (decision)
          cutoff += cutoff + 1;
        else
          {
            phase = suffix;
            range = (cutoff + 1) / 2;
            cutoff = range == 1 ? 0 : cutoff - range / 2;
          }
        break;
      case suffix:
        range /= 2;
        if (range != 1)
          cutoff += decision ? range / 2 : -range / 2;
        else if (!decision)
          --cutoff;
        break;
      }
  }
};
}

void
JB2Dict::JB2Codec::CodeNum(int &num, int low, int high, NumContext &ctx)
{
  // Check
  if ((int)ctx >= cur_ncell)
    G_THROW( ERR_MSG("JB2Image.bad_numcontext") );
  if (encoding)
    if (num < low || num > high)
      G_THROW( ERR_MSG("JB2Image.bad_number") );
  int value = encoding ? num : 0;
  NumberSearch search;
  NumContext *pctx = &ctx;
  NumContext parent = 0;
  bool right = false;
  while (search.range != 1)
    {
      if (!*pctx)
        allocate_number_cell(cells, cur_ncell, pctx, parent, right);
      // A forced choice still traverses the context tree, but consumes
      // no bit from the stream.
      int decision = value >= search.cutoff;
      if (low < search.cutoff && high >= search.cutoff)
        CodeBit(decision, cells.bitcells[*pctx]);
      else if (!encoding)
        decision = low >= search.cutoff;
      parent = *pctx;
      right = decision;
      pctx = right ? &cells.rightcell[parent] : &cells.leftcell[parent];
      search.advance(decision, value, low, high);
    }
  if (!encoding)
    num = search.negative ? -search.cutoff - 1 : search.cutoff;
}



// CODE COMMENTS

void 
JB2Dict::JB2Codec::code_comment(GUTF8String &comment)
{
      int size;
      char *combuf = 0;
      if (encoding)
        {
          // Encode size
          size = comment.length();
        }
      else
        {
          comment.empty();
        }
      CodeNum(size, 0, BIGPOSITIVE, record.dist_comment_length);
      if (! encoding)
        combuf = comment.getbuf(size);
      for (int i=0; i<size; i++) 
        {
          int ch;
          if (encoding)
            ch = comment[i];
          CodeNum(ch, 0, 255, record.dist_comment_byte);
          if (! encoding)
            combuf[i] = ch;
        }
      if (! encoding)
        comment.getbuf();
}


// LIBRARY


void
JB2Dict::JB2Codec::init_library(JB2Dict &jim)
{
  int nshape = jim.get_inherited_shape_count();
  shape2lib.resize(0,nshape-1);
  lib2shape.resize(0,nshape-1);
  libinfo.resize(0,nshape-1);
  for (int i=0; i<nshape; i++)
    {
      shape2lib[i] = i;
      lib2shape[i] = i;
      jim.get_bounding_box(i, libinfo[i]);
    }
}

int 
JB2Dict::JB2Codec::add_library(const int shapeno, JB2Shape &jshp)
{
  const int libno = lib2shape.hbound() + 1;
  lib2shape.touch(libno);
  lib2shape[libno] = shapeno;
  shape2lib.touch(shapeno);
  shape2lib[shapeno] = libno;
  libinfo.touch(libno);
  libinfo[libno].compute_bounding_box(*(jshp.bits));
  return libno;
}


// CODE SIMPLE VALUES

inline void 
JB2Dict::JB2Codec::code_record_type(int &rectype)
{
  CodeNum(rectype, START_OF_DATA, END_OF_DATA, record.dist_record_type);
}

int 
JB2Dict::JB2Codec::code_match_index(int &index, JB2Dict &)
{
    int match;
    if (encoding)
      match = shape2lib[index];
    CodeNum(match, 0, lib2shape.hbound(), record.dist_match_index);
    if (! encoding)
      index = lib2shape[match];
    return match;
}


// HANDLE SHORT LIST

int 
JB2Dict::JB2Codec::update_short_list(const int v)
{
  if (++ placement.short_list_pos == 3)
    placement.short_list_pos = 0;
  int * const s = placement.short_list;
  s[placement.short_list_pos] = v;

  return (s[0] >= s[1])
    ?((s[0] > s[2])?((s[1] >= s[2])?s[1]:s[2]):s[0])
    :((s[0] < s[2])?((s[1] >= s[2])?s[2]:s[1]):s[0]);
}



// CODE PAIRS


void
JB2Dict::JB2Codec::code_inherited_shape_count(JB2Dict &jim)
{
  int size;
  if (encoding)
    size = jim.get_inherited_shape_count();
  CodeNum(size, 0, BIGPOSITIVE, absolute.inherited_shape_count_dist);
  if (! encoding)
    {
      GP<JB2Dict> dict = jim.get_inherited_dict();
      if (!dict && size>0)
        {
          // Call callback function to obtain dictionary
          if (cbfunc)
            dict = (*cbfunc)(cbarg);
          if (dict)
            jim.set_inherited_dict(dict);
        }
      if (!dict && size>0)
        G_THROW( ERR_MSG("JB2Image.need_dict") );
      if (dict && size!=dict->get_shape_count())
        G_THROW( ERR_MSG("JB2Image.bad_dict") );
    }
}

void 
JB2Dict::JB2Codec::code_image_size(JB2Dict &jim)
{
  int w = 0;
  int h = 0;
  CodeNum(w, 0, BIGPOSITIVE, absolute.image_size_dist);
  CodeNum(h, 0, BIGPOSITIVE, absolute.image_size_dist);
  if (! encoding)
    {
      if (w || h)
        G_THROW( ERR_MSG("JB2Image.bad_dict2") );
    }
  placement.last_left = 1;
  placement.last_row_left = 0;
  placement.last_row_bottom = 0;
  placement.last_right = 0;
  fill_short_list(placement.last_row_bottom);
  record.gotstartrecordp = 1;
}

void 
JB2Dict::JB2Codec::code_image_size(JB2Image &jim)
{
  if (encoding)
    {
      placement.image_columns = jim.get_width();
      placement.image_rows = jim.get_height();
    }
  CodeNum(placement.image_columns, 0, BIGPOSITIVE, absolute.image_size_dist);
  CodeNum(placement.image_rows, 0, BIGPOSITIVE, absolute.image_size_dist);
  if (! encoding)
    {
      if (!placement.image_columns || !placement.image_rows)
        G_THROW( ERR_MSG("JB2Image.zero_dim") );
      jim.set_dimension(placement.image_columns, placement.image_rows);
    }
  placement.last_left = 1 + placement.image_columns;
  placement.last_row_left = 0;
  placement.last_row_bottom = placement.image_rows;
  placement.last_right = 0;
  fill_short_list(placement.last_row_bottom);
  record.gotstartrecordp = 1;
}

inline int
JB2Dict::JB2Codec::get_diff(int x_diff,NumContext &rel_loc)
{
   CodeNum(x_diff, BIGNEGATIVE, BIGPOSITIVE, rel_loc);
   return x_diff;
}

void 
JB2Dict::JB2Codec::code_relative_location(JB2Blit *jblt, int rows, int columns)
{
  // Check start record
  if (!record.gotstartrecordp)
    G_THROW( ERR_MSG("JB2Image.no_start") );
  // Find location
  int bottom=0, left=0, top=0, right=0;
  int x_diff, y_diff;
  int new_row;
  if (encoding)
    {
      left = jblt->left + 1;
      bottom = jblt->bottom + 1;
      right = left + columns - 1;
      top = bottom + rows - 1;
      new_row = (left < placement.last_left);
    }
  // Code offset type
  CodeBit(new_row, offset_type_dist);
  if (new_row)
    {
      // Begin a new row
      x_diff=get_diff(left-placement.last_row_left,relative.rel_loc_x_last);
      y_diff=get_diff(top-placement.last_row_bottom,relative.rel_loc_y_last);
      if (!encoding)
        {
          left = placement.last_row_left + x_diff;
          top = placement.last_row_bottom + y_diff;
          right = left + columns - 1;
          bottom = top - rows + 1;
        }
      placement.last_left = placement.last_row_left = left;
      placement.last_right = right;
      placement.last_bottom = placement.last_row_bottom = bottom;
      fill_short_list(bottom);
    }
  else
    {
      // Same row
      x_diff=get_diff(left-placement.last_right,relative.rel_loc_x_current);
      y_diff=get_diff(bottom-placement.last_bottom,relative.rel_loc_y_current);
      if (!encoding)
        {
          left = placement.last_right + x_diff;
          bottom = placement.last_bottom + y_diff;
          right = left + columns - 1;
          top = bottom + rows - 1;
        }
      placement.last_left = left;
      placement.last_right = right;
      placement.last_bottom = update_short_list(bottom);
    }
  // Store in blit record
  if (!encoding)
    {
      jblt->bottom = bottom - 1;
      jblt->left = left - 1;
    }
}

void 
JB2Dict::JB2Codec::code_absolute_location(JB2Blit *jblt, int rows, int columns)
{
  // Check start record
  if (!record.gotstartrecordp)
    G_THROW( ERR_MSG("JB2Image.no_start") );
  int left, top;
  if (encoding)
    {
      // Code TOP and LEFT
      left = jblt->left + 1;
      top = jblt->bottom + rows - 1 + 1;
    }
  CodeNum(left, 1, placement.image_columns, absolute.abs_loc_x);
  CodeNum(top, 1, placement.image_rows, absolute.abs_loc_y);
  if (! encoding)
    {
      jblt->bottom = top - rows + 1 - 1;
      jblt->left = left - 1;
    }
}

void 
JB2Dict::JB2Codec::code_absolute_mark_size(GBitmap &bm, int border)
{
  int xsize = 0;
  int ysize = 0;
  if (encoding)
    {
      xsize = bm.columns();
      ysize = bm.rows();
    }
  CodeNum(xsize, 0, BIGPOSITIVE, absolute.abs_size_x);
  CodeNum(ysize, 0, BIGPOSITIVE, absolute.abs_size_y);
  if (! encoding)
    {
      if ((xsize!=(unsigned short)xsize) || (ysize!=(unsigned short)ysize))
        G_THROW( ERR_MSG("JB2Image.bad_number") );
      bm.init(ysize, xsize, border);
    }
}

void 
JB2Dict::JB2Codec::code_relative_mark_size(GBitmap &bm, int cw, int ch, int border)
{
  int xdiff, ydiff;
  if (encoding)
    {
      xdiff = bm.columns()-cw;
      ydiff = bm.rows()-ch;
    }
  CodeNum(xdiff, BIGNEGATIVE, BIGPOSITIVE, relative.rel_size_x);
  CodeNum(ydiff, BIGNEGATIVE, BIGPOSITIVE, relative.rel_size_y);
  if (! encoding)
    {
      int xsize = cw + xdiff;
      int ysize = ch + ydiff;
      if ((xsize!=(unsigned short)xsize) || (ysize!=(unsigned short)ysize))
        G_THROW( ERR_MSG("JB2Image.bad_number") );
      bm.init(ysize, xsize, border);
    }
}




// CODE BITMAP DIRECTLY

void 
JB2Dict::JB2Codec::code_bitmap_directly (GBitmap &bm)
{
  // Make sure bitmap will not be disturbed
  GMonitorLock lock(bm.monitor());
  // ensure borders are adequate
  bm.minborder(3);
  // initialize row pointers
  int dy = bm.rows() - 1;
  code_bitmap_directly(bm,bm.columns(),dy,bm[dy+2],bm[dy+1],bm[dy]);
}

void 
JB2Dict::JB2Codec::code_bitmap_directly(
  GBitmap &bm,const int dw, int dy,
  unsigned char *up2, unsigned char *up1, unsigned char *up0 )
{
      ZPCodec &zp=*gzp;
      // iterate on rows
      while (dy >= 0)
        {
          int context=get_direct_context(up2, up1, up0, 0);
          for(int dx=0;dx < dw;)
            {
              int n;
              if (encoding)
                {
                  n = up0[dx++];
                  zp.encoder(n, bitmap.bitdist[context]);
                }
              else
                {
                  n = zp.decoder(bitmap.bitdist[context]);
                  up0[dx++] = n;
                }
              context=shift_direct_context(context, n, up2, up1, up0, dx);
            }
          // next row
          dy -= 1;
          up2 = up1;
          up1 = up0;
          up0 = bm[dy];
        }
#ifndef NDEBUG
      bm.check_border();
#endif
}





// CODE BITMAP BY CROSS CODING

void 
JB2Dict::JB2Codec::code_bitmap_by_cross_coding (GBitmap &bm, GP<GBitmap> &cbm, const int libno)
{
  // Make sure bitmaps will not be disturbed
  GP<GBitmap> copycbm=GBitmap::create();
  if (cbm->monitor())
    {
      // Perform a copy when the bitmap is explicitely shared
      GMonitorLock lock2(cbm->monitor());
      copycbm->init(*cbm);
      cbm = copycbm;
    }
  GMonitorLock lock1(bm.monitor());
  // Center bitmaps
  const int cw = cbm->columns();
  const int dw = bm.columns();
  const int dh = bm.rows();
  const LibRect &l = libinfo[libno];
  const int xd2c = (dw/2 - dw + 1) - ((l.right - l.left + 1)/2 - l.right);
  const int yd2c = (dh/2 - dh + 1) - ((l.top - l.bottom + 1)/2 - l.top);
  // Corrupted files might lead to 
  if (xd2c < -15 || xd2c > 15 || yd2c < -15 || yd2c > 15)
    G_THROW( ERR_MSG("JB2Image.bad_number") );
  // Ensure borders are adequate
  bm.minborder(2);
  cbm->minborder(2-xd2c);
  cbm->minborder(2+dw+xd2c-cw);
  // Initialize row pointers
  const int dy = dh - 1;
  const int cy = dy + yd2c;
#ifndef NDEBUG
  bm.check_border();
  cbm->check_border();
#endif
  code_bitmap_by_cross_coding (bm,*cbm, xd2c, dw, dy, cy, bm[dy+1], bm[dy],
    (*cbm)[cy+1] + xd2c, (*cbm)[cy  ] + xd2c, (*cbm)[cy-1] + xd2c);
}

void 
JB2Dict::JB2Codec::code_bitmap_by_cross_coding (GBitmap &bm, GBitmap &cbm,
  const int xd2c, const int dw, int dy, int cy,
  unsigned char *up1, unsigned char *up0, unsigned char *xup1, 
  unsigned char *xup0, unsigned char *xdn1 )
{
      ZPCodec &zp=*gzp;
      // iterate on rows
      while (dy >= 0)
        {
          int context=get_cross_context(
                            up1, up0, xup1, xup0, xdn1, 0);
          for(int dx=0;dx < dw;)
            {
              int n;
              if (encoding)
                {
                  n = up0[dx++];
                  zp.encoder(n, bitmap.cbitdist[context]);
                }
              else
                {
                  n = zp.decoder(bitmap.cbitdist[context]);
                  up0[dx++] = n;
                }
              context=shift_cross_context(context, n,  
                                  up1, up0, xup1, xup0, xdn1, dx);
            }
          // next row
          up1 = up0;
          up0 = bm[--dy];
          xup1 = xup0;
          xup0 = xdn1;
          xdn1 = cbm[(--cy)-1] + xd2c;
#ifndef NDEBUG
          bm.check_border();
#endif
        }
}




// CODE JB2DICT RECORD

void
JB2Dict::JB2Codec::code_record(
  int &rectype, const GP<JB2Dict> &gjim, JB2Shape *xjshp)
{
  GP<GBitmap> cbm;
  GP<GBitmap> bm;
  int shapeno = -1;

  // Code record type
  code_record_type(rectype);
  
  // Pre-coding actions
  switch(rectype)
    {
    case NEW_MARK_LIBRARY_ONLY:
    case MATCHED_REFINE_LIBRARY_ONLY:
      {
        if(!xjshp)
        {
          G_THROW( ERR_MSG("JB2Image.bad_number") );
        }
        JB2Shape &jshp=*xjshp;
        if (!encoding) 
        {
          jshp.bits = GBitmap::create();
          jshp.parent = -1;
        }
        bm = jshp.bits;
        break;
      }
    }
  // Coding actions
  switch (rectype)
    {
    case START_OF_DATA:
      {
        if(!gjim)
        {
           G_THROW( ERR_MSG("JB2Image.bad_number") );
        }
        JB2Dict &jim=*gjim;
        code_image_size (jim);
        code_eventual_lossless_refinement ();
        if (! encoding)
          init_library(jim);
        break;
      }
    case NEW_MARK_LIBRARY_ONLY:
      {
        code_absolute_mark_size (*bm, 4);
        code_bitmap_directly (*bm);
        break;
      }
    case MATCHED_REFINE_LIBRARY_ONLY:
      {
        if(!xjshp||!gjim)
        {
           G_THROW( ERR_MSG("JB2Image.bad_number") );
        }
        JB2Dict &jim=*gjim;
        JB2Shape &jshp=*xjshp;
        int match = code_match_index (jshp.parent, jim);
        cbm = jim.get_shape(jshp.parent).bits;
        LibRect &l = libinfo[match];
        code_relative_mark_size (*bm, l.right-l.left+1, l.top-l.bottom+1, 4);
        code_bitmap_by_cross_coding (*bm, cbm, jshp.parent);
        break;
      }
    case PRESERVED_COMMENT:
      {
        if(!gjim)
        {
           G_THROW( ERR_MSG("JB2Image.bad_number") );
        }
        JB2Dict &jim=*gjim;
        code_comment(jim.comment);
        break;
      }
    case REQUIRED_DICT_OR_RESET:
      {
        if (! record.gotstartrecordp)
        {
	  // Indicates need for a shape dictionary
          if(!gjim)
          {
             G_THROW( ERR_MSG("JB2Image.bad_number") );
          }
	  code_inherited_shape_count(*gjim);
        }else
	  // Reset all numerical contexts to zero
	  reset_numcoder();
        break;
      }
    case END_OF_DATA:
      {
        break;
      }
    default:
      {
        G_THROW( ERR_MSG("JB2Image.bad_type") );
      }
    }
  // Post-coding action
  if (!encoding)
    {
      // add shape to dictionary
      switch(rectype)
        {
        case NEW_MARK_LIBRARY_ONLY:
        case MATCHED_REFINE_LIBRARY_ONLY:
          {
            if(!xjshp||!gjim)
            {
               G_THROW( ERR_MSG("JB2Image.bad_number") );
            }
            JB2Shape &jshp=*xjshp;
            shapeno = gjim->add_shape(jshp);
            add_library(shapeno, jshp);
            break;
          }
        }
      // make sure everything is compacted
      // decompaction will occur automatically when needed
      if (bm)
        bm->compress();
    }
}


// CODE JB2DICT

void 
JB2Dict::JB2Codec::code(const GP<JB2Dict> &gjim)
{
  if(!gjim)
  {
    G_THROW( ERR_MSG("JB2Image.bad_number") );
  }
  JB2Dict &jim=*gjim;
  if (encoding)
    {
      // -------------------------
      // THIS IS THE ENCODING PART
      // -------------------------
      int firstshape = jim.get_inherited_shape_count();
      int nshape = jim.get_shape_count();
      init_library(jim);
      // Code headers.
      int rectype = REQUIRED_DICT_OR_RESET;
      if (jim.get_inherited_shape_count() > 0)
        code_record(rectype, gjim, 0);
      rectype = START_OF_DATA;
      code_record(rectype, gjim, 0);
      // Code Comment.
      rectype = PRESERVED_COMMENT;
      if (!! jim.comment)
        code_record(rectype, gjim, 0);
      // Encode every shape
      int shapeno;
      DJVU_PROGRESS_TASK(jb2code,"jb2 encode", nshape-firstshape);
      for (shapeno=firstshape; shapeno<nshape; shapeno++)
        {
          DJVU_PROGRESS_RUN(jb2code, (shapeno-firstshape)|0xff);
          // Code shape
          JB2Shape &jshp = jim.get_shape(shapeno);
          rectype=(jshp.parent >= 0)
            ?MATCHED_REFINE_LIBRARY_ONLY:NEW_MARK_LIBRARY_ONLY;
          code_record(rectype, gjim, &jshp);
          add_library(shapeno, jshp);
	  // Check numcoder status
	  if (cur_ncell > CELLCHUNK) 
	    {
	      rectype = REQUIRED_DICT_OR_RESET;
	      code_record(rectype, 0, 0);	      
	    }
        }
      // Code end of data record
      rectype = END_OF_DATA;
      code_record(rectype, gjim, 0); 
      gzp=0;
    }
  else
    {
      // -------------------------
      // THIS IS THE DECODING PART
      // -------------------------
      int rectype;
      JB2Shape tmpshape;
      do {
        code_record(rectype, gjim, &tmpshape);        
      } while(rectype != END_OF_DATA);
      if (!record.gotstartrecordp)
        G_THROW( ERR_MSG("JB2Image.no_start") );
      // cache bounding boxes
      int nshapes = jim.get_shape_count();
      int ishapes = jim.get_inherited_shape_count();
      jim.boxes.resize(0, nshapes-ishapes-1);
      for (int i = ishapes; i < nshapes; i++)
        jim.boxes[i-ishapes] = libinfo[i];
      // compress
      jim.compress();
    }
}



// CODE JB2IMAGE RECORD

namespace {
// JB2 records distinguish where a new shape goes (library, image or
// both) from how its bitmap is coded (directly or by refinement).
struct ImageRecord
{
  int type;
  const GP<JB2Image> &image;
  JB2Shape *shape;
  JB2Blit *blit;

  bool has_shape() const
  {
    return (type >= NEW_MARK && type <= MATCHED_REFINE_IMAGE_ONLY)
        || type == NON_MARK_DATA;
  }

  bool is_refinement() const
  {
    return type >= MATCHED_REFINE && type <= MATCHED_REFINE_IMAGE_ONLY;
  }

  bool in_library() const
  {
    return type == NEW_MARK || type == NEW_MARK_LIBRARY_ONLY
        || type == MATCHED_REFINE || type == MATCHED_REFINE_LIBRARY_ONLY;
  }

  bool has_blit() const
  {
    return type == MATCHED_COPY || (has_shape() && type != NEW_MARK_LIBRARY_ONLY
                                    && type != MATCHED_REFINE_LIBRARY_ONLY);
  }

  int border() const
  {
    return is_refinement() || in_library() ? 4 : 3;
  }

  JB2Image &checked_image() const
  {
    if (!image)
      G_THROW( ERR_MSG("JB2Image.bad_number") );
    return *image;
  }

  GP<GBitmap> prepare_shape(bool encoding) const
  {
    if (!shape)
      G_THROW( ERR_MSG("JB2Image.bad_number") );
    if (!encoding)
      {
        shape->bits = GBitmap::create();
        shape->parent = type == NON_MARK_DATA ? -2 : -1;
      }
    return shape->bits;
  }

  void finish_shape(const GP<GBitmap> &bm, int shapeno) const
  {
    if (bm)
      bm->compress();
    if (has_blit())
      {
        blit->shapeno = shapeno;
        image->add_blit(*blit);
      }
  }

  int copy_index(bool encoding) const
  {
    return encoding ? blit->shapeno : 0;
  }
};

// The inverse shape index belongs to the decoder. A new shape has no
// library entry until the record actually requests one.
int add_decoded_shape(JB2Image &image, const JB2Shape &shape, GTArray<int> &shape2lib)
{
  const int shapeno = image.add_shape(shape);
  shape2lib.touch(shapeno);
  shape2lib[shapeno] = -1;
  return shapeno;
}

// A matched copy is positioned relative to its ink bounds. The legacy
// encoder used the bitmap dimensions instead. Adjust the placement only
// for the duration of location coding.
template<class Bounds, class Place>
void place_copy(const ImageRecord &item, bool encoding, int shapeno,
                const Bounds &bounds, Place place)
{
  JB2Blit &blit = *item.blit;
  if (!encoding)
    blit.shapeno = shapeno;
  GP<GBitmap> bm = item.image->get_shape(blit.shapeno).bits;
  blit.left += bounds.left;
  blit.bottom += bounds.bottom;
  if (item.image->reproduce_old_bug)
    place(bm->rows(), bm->columns());
  else
    place(bounds.top - bounds.bottom + 1, bounds.right - bounds.left + 1);
  blit.left -= bounds.left;
  blit.bottom -= bounds.bottom;
  if (!encoding)
    {
      if (bm)
        bm->compress();
      item.image->add_blit(blit);
    }
}
}

void
JB2Dict::JB2Codec::code_record(
  int &rectype, const GP<JB2Image> &gjim, JB2Shape *xjshp, JB2Blit *jblt)
{
  code_record_type(rectype);
  const ImageRecord item = { rectype, gjim, xjshp, jblt };
  if (item.has_shape())
    {
      GP<GBitmap> bm = item.prepare_shape(encoding);
      GP<GBitmap> parent;
      if (item.is_refinement())
        {
          JB2Image &jim = item.checked_image();
          const int match = code_match_index(xjshp->parent, jim);
          parent = jim.get_shape(xjshp->parent).bits;
          const LibRect &l = libinfo[match];
          code_relative_mark_size(*bm, l.right-l.left+1, l.top-l.bottom+1, item.border());
          // The image codec omits cross-coding for library-only refinements.
          if (item.has_blit())
            code_bitmap_by_cross_coding(*bm, parent, match);
        }
      else
        {
          code_absolute_mark_size(*bm, item.border());
          code_bitmap_directly(*bm);
        }
      if (rectype == NON_MARK_DATA)
        code_absolute_location(jblt, bm->rows(), bm->columns());
      else if (item.has_blit())
        code_relative_location(jblt, bm->rows(), bm->columns());
      if (!encoding)
        {
          const int shapeno = add_decoded_shape(item.checked_image(), *xjshp, shape2lib);
          if (item.in_library())
            add_library(shapeno, *xjshp);
          item.finish_shape(bm, shapeno);
        }
      return;
    }
  switch (rectype)
    {
    case START_OF_DATA:
      {
        JB2Image &jim = item.checked_image();
        code_image_size(jim);
        code_eventual_lossless_refinement();
        if (!encoding)
          init_library(jim);
        break;
      }
    case MATCHED_COPY:
      {
        int shapeno = item.copy_index(encoding);
        const int match = code_match_index(shapeno, item.checked_image());
        place_copy(item, encoding, shapeno, libinfo[match],
                   [this,jblt](int rows, int cols) {
                     code_relative_location(jblt, rows, cols);
                   });
        break;
      }
    case PRESERVED_COMMENT:
      code_comment(item.checked_image().comment);
      break;
    case REQUIRED_DICT_OR_RESET:
      {
        JB2Image &jim = item.checked_image();
        if (!record.gotstartrecordp)
          code_inherited_shape_count(jim);
        else
          reset_numcoder();
        break;
      }
    case END_OF_DATA:
      break;
    default:
      G_THROW( ERR_MSG("JB2Image.unknown_type") );
    }
}


// CODE JB2IMAGE

void 
JB2Dict::JB2Codec::code(const GP<JB2Image> &gjim)
{
  if(!gjim)
  {
    G_THROW( ERR_MSG("JB2Image.bad_number") );
  }
  JB2Image &jim=*gjim;
  if (encoding)
    {
      // -------------------------
      // THIS IS THE ENCODING PART
      // -------------------------
      int i;
      init_library(jim);
      int firstshape = jim.get_inherited_shape_count();
      int nshape = jim.get_shape_count();
      int nblit = jim.get_blit_count();
      // Initialize shape2lib 
      shape2lib.resize(0,nshape-1);
      for (i=firstshape; i<nshape; i++)
        shape2lib[i] = -1;
      // Determine shapes that go into library (shapeno>=firstshape)
      //  shape2lib is -2 if used by one blit
      //  shape2lib is -3 if used by more than one blit
      //  shape2lib is -4 if used as a parent
      for (i=0; i<nblit; i++)
        {
          JB2Blit *jblt = jim.get_blit(i);
          int shapeno = jblt->shapeno;
          if (shapeno < firstshape)
            continue;
          if (shape2lib[shapeno] >= -2) 
            shape2lib[shapeno] -= 1;
          shapeno = jim.get_shape(shapeno).parent;
          while (shapeno>=firstshape && shape2lib[shapeno]>=-3)
            {
              shape2lib[shapeno] = -4;
              shapeno = jim.get_shape(shapeno).parent;
            }
        }
      // Code headers.
      int rectype = REQUIRED_DICT_OR_RESET;
      if (jim.get_inherited_shape_count() > 0)
        code_record(rectype, gjim, 0, 0);
      rectype = START_OF_DATA;
      code_record(rectype, gjim, 0, 0);
      // Code Comment.
      rectype = PRESERVED_COMMENT;
      if (!! jim.comment)
        code_record(rectype, gjim, 0, 0);
      // Encode every blit
      int blitno;
      DJVU_PROGRESS_TASK(jb2code,"jb2 encode", nblit);
      for (blitno=0; blitno<nblit; blitno++)
        {
          DJVU_PROGRESS_RUN(jb2code, blitno|0xff);
          JB2Blit *jblt = jim.get_blit(blitno);
          int shapeno = jblt->shapeno;
          JB2Shape &jshp = jim.get_shape(shapeno);
          // Tests if shape exists in library
          if (shape2lib[shapeno] >= 0)
            {
              int rectype = MATCHED_COPY;
              code_record(rectype, gjim, 0, jblt);
            }
          // Avoid coding null shapes/blits
          else if (jshp.bits) 
            {
              // Make sure all parents have been coded
              if (jshp.parent>=0 && shape2lib[jshp.parent]<0)
                encode_libonly_shape(gjim, jshp.parent);
              // Allocate library entry when needed
#define LIBRARY_CONTAINS_ALL
              int libraryp = 0;
#ifdef LIBRARY_CONTAINS_MARKS // baseline
              if (jshp.parent >= -1)
                libraryp = 1;
#endif
#ifdef LIBRARY_CONTAINS_SHARED // worse             
              if (shape2lib[shapeno] <= -3)
                libraryp = 1;
#endif
#ifdef LIBRARY_CONTAINS_ALL // better
              libraryp = 1;
#endif
              // Test all blit cases
              if (jshp.parent<-1 && !libraryp)
                {
                  int rectype = NON_MARK_DATA;
                  code_record(rectype, gjim, &jshp, jblt);
                }
              else if (jshp.parent < 0)
                {
                  int rectype = (libraryp ? NEW_MARK : NEW_MARK_IMAGE_ONLY);
                  code_record(rectype, gjim, &jshp, jblt);
                }
              else 
                {
                  int rectype = (libraryp ? MATCHED_REFINE : MATCHED_REFINE_IMAGE_ONLY);
                  code_record(rectype, gjim, &jshp, jblt);
                }
              // Add shape to library
              if (libraryp) 
                add_library(shapeno, jshp);
            }
	  // Check numcoder status
	  if (cur_ncell > CELLCHUNK) 
	    {
	      rectype = REQUIRED_DICT_OR_RESET;
	      code_record(rectype, 0, 0);
	    }
        }
      // Code end of data record
      rectype = END_OF_DATA;
      code_record(rectype, gjim, 0, 0); 
      gzp=0;
    }
  else
    {
      // -------------------------
      // THIS IS THE DECODING PART
      // -------------------------
      int rectype;
      JB2Blit tmpblit;
      JB2Shape tmpshape;
      do
        {
          code_record(rectype, gjim, &tmpshape, &tmpblit);        
        } 
      while(rectype!=END_OF_DATA);
      if (!record.gotstartrecordp)
        G_THROW( ERR_MSG("JB2Image.no_start") );
      jim.compress();
    }
}


////////////////////////////////////////
//// HELPERS
////////////////////////////////////////

void 
JB2Dict::JB2Codec::encode_libonly_shape(
  const GP<JB2Image> &gjim, int shapeno )
{
  if(!gjim)
  {
    G_THROW( ERR_MSG("JB2Image.bad_number") );
  }
  JB2Image &jim=*gjim;
  // Recursively encode parent shape
  JB2Shape &jshp = jim.get_shape(shapeno);
  if (jshp.parent>=0 && shape2lib[jshp.parent]<0)
    encode_libonly_shape(gjim, jshp.parent);
  // Test that library shape must be encoded
  if (shape2lib[shapeno] < 0)
    {
      // Code library entry
      int rectype=(jshp.parent >= 0)
            ?NEW_MARK_LIBRARY_ONLY:MATCHED_REFINE_LIBRARY_ONLY;
      code_record(rectype, gjim, &jshp, 0);      
      // Add shape to library
      add_library(shapeno, jshp);
      // Check numcoder status
      if (cur_ncell > CELLCHUNK) 
	{
	  rectype = REQUIRED_DICT_OR_RESET;
	  code_record(rectype, 0, 0);
	}
    }
}

void 
JB2Dict::LibRect::compute_bounding_box(const GBitmap &bm)
{
  // Avoid trouble
  GMonitorLock lock(bm.monitor());
  // Get size
  const int w = bm.columns();
  const int h = bm.rows();
  const int s = bm.rowsize();
  // Right border
  for(right=w-1;right >= 0;--right)
    {
      unsigned char const *p = bm[0] + right;
      unsigned char const * const pe = p+(s*h);
      for (;(p<pe)&&(!*p);p+=s)
      	continue;
      if (p<pe)
        break;
    }
  // Top border
  for(top=h-1;top >= 0;--top)
    {
      unsigned char const *p = bm[top];
      unsigned char const * const pe = p+w;
      for (;(p<pe)&&(!*p); ++p)
      	continue;
      if (p<pe)
        break;
    }
  // Left border
  for (left=0;left <= right;++left)
    {
      unsigned char const *p = bm[0] + left;
      unsigned char const * const pe=p+(s*h);
      for (;(p<pe)&&(!*p);p+=s)
      	continue;
      if (p<pe)
        break;
    }
  // Bottom border
  for(bottom=0;bottom <= top;++bottom)
    {
      unsigned char const *p = bm[bottom];
      unsigned char const * const pe = p+w;
      for (;(p<pe)&&(!*p); ++p)
      	continue;
      if (p<pe)
        break;
    }
  // A well formed shape is tight: its ink reaches close to each of the
  // four edges.  An empty margin larger than this indicates a strange
  // (potentially malicious) bitmap, e.g. a huge bitmap with a tiny amount
  // of ink in a corner, or no ink at all.  Such bitmaps are meaningless
  // in a dictionary and make the scanning above needlessly expensive when
  // many of them are declared.  Rejecting the first one stops the attack.
  // This mirrors the +-15 guard in code_bitmap_by_cross_coding.
  const int maxscan = 15;
  if (right < 0 || top < 0 ||
      (w-1) - right > maxscan || (h-1) - top > maxscan ||
      left > maxscan || bottom > maxscan)
    G_THROW( ERR_MSG("JB2Image.bad_number") );
}


void
JB2Dict::get_bounding_box(int shapeno, LibRect &dest)
{
  if (shapeno < inherited_shapes && inherited_dict)
    {
      inherited_dict->get_bounding_box(shapeno, dest);
    }
  else if (shapeno >= inherited_shapes &&
           shapeno < inherited_shapes + boxes.size())
    {
      dest = boxes[shapeno - inherited_shapes];
    }
  else
    {
      JB2Shape &jshp = get_shape(shapeno);
      dest.compute_bounding_box(*(jshp.bits));
    }
}


GP<JB2Dict>
JB2Dict::create(void)
{
  return new JB2Dict();
}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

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

// - Author: Leon Bottou, 08/1998
// From: Leon Bottou, 1/31/2002
// Lizardtech has split this file into a decoder and an encoder.
// Only superficial changes.  The meat is mine.

#define IW44IMAGE_IMPLIMENTATION /* */



#include "IW44Image.h"
#include "ZPCodec.h"
#include "IW44CodecHelpers.h"
#include "GBitmap.h"
#include "GPixmap.h"
#include "IFFByteStream.h"
#include "GRect.h"

#include <limits.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <type_traits>
#include <memory>
#include "MMX.h"
#undef IWTRANSFORM_TIMER
#ifdef IWTRANSFORM_TIMER
#include "GOS.h"
#endif

#include <assert.h>

#ifndef NEED_DECODER_ONLY


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif

#define IWALLOCSIZE    4080
#define IWCODEC_MAJOR     1
#define IWCODEC_MINOR     2
#define DECIBEL_PRUNE   5.0


//////////////////////////////////////////////////////
// WAVELET DECOMPOSITION CONSTANTS
//////////////////////////////////////////////////////

// Parameters for IW44 wavelet.
// - iw_norm: norm of all wavelets (for db estimation)
// - iw_shift: scale applied before decomposition


static const float iw_norm[16] = {
  2.627989e+03F,
  1.832893e+02F, 1.832959e+02F, 5.114690e+01F,
  4.583344e+01F, 4.583462e+01F, 1.279225e+01F,
  1.149671e+01F, 1.149712e+01F, 3.218888e+00F,
  2.999281e+00F, 2.999476e+00F, 8.733161e-01F,
  1.074451e+00F, 1.074511e+00F, 4.289318e-01F
};

static const int iw_shift  = 6;
// static const int iw_round  = (1<<(iw_shift-1));

static const struct { int start; int size; }  
bandbuckets[] = 
{
  // Code first bucket and number of buckets in each band
  { 0, 1 }, // -- band zero contains all lores info
  { 1, 1 }, { 2, 1 }, { 3, 1 }, 
  { 4, 4 }, { 8, 4 }, { 12,4 }, 
  { 16,16 }, { 32,16 }, { 48,16 }, 
};


/** IW44 encoded gray-level image.  This class provided functions for managing
    a gray level image represented as a collection of IW44 wavelet
    coefficients.  The coefficients are stored in a memory efficient data
    structure.  Member function \Ref{get_bitmap} renders an arbitrary segment
    of the image into a \Ref{GBitmap}.  Member functions \Ref{decode_iff} and
    \Ref{encode_iff} read and write DjVu IW44 files (see \Ref{IW44Image.h}).
    Both the copy constructor and the copy operator are declared as private
    members. It is therefore not possible to make multiple copies of instances
    of this class. */

class IWBitmap::Encode : public IWBitmap
{
public:
  /// Destructor
  ~Encode(void) override;
  /** Null constructor.  Constructs an empty IWBitmap object. This object does
      not contain anything meaningful. You must call function \Ref{init},
      \Ref{decode_iff} or \Ref{decode_chunk} to populate the wavelet
      coefficient data structure. */
  Encode(void);
  /** Initializes an IWBitmap with image #bm#.  This constructor
      performs the wavelet decomposition of image #bm# and records the
      corresponding wavelet coefficient.  Argument #mask# is an optional
      bilevel image specifying the masked pixels (see \Ref{IW44Image.h}). */
  void init(const GBitmap &bm, const GP<GBitmap> mask=0);
  struct Source
  {
    const GBitmap &pixels;
    const GP<GBitmap> &mask;
    void operator()(Encode &image) const { image.init(pixels, mask); }
  };
  // CODER
  /** Encodes one data chunk into ByteStream #bs#.  Parameter #parms# controls
      how much data is generated.  The chunk data is written to ByteStream
      #bs# with no IFF header.  Successive calls to #encode_chunk# encode
      successive chunks.  You must call #close_codec# after encoding the last
      chunk of a file. */
  int  encode_chunk(GP<ByteStream> gbs, const IWEncoderParms &parms) override;
  /** Writes a gray level image into DjVu IW44 file.  This function creates a
      composite chunk (identifier #FORM:BM44#) composed of #nchunks# chunks
      (identifier #BM44#).  Data for each chunk is generated with
      #encode_chunk# using the corresponding parameters in array #parms#. */
  void encode_iff(IFFByteStream &iff, int nchunks, const IWEncoderParms *parms) override;
  /** Resets the encoder/decoder state.  The first call to #decode_chunk# or
      #encode_chunk# initializes the coder for encoding or decoding.  Function
      #close_codec# must be called after processing the last chunk in order to
      reset the coder and release the associated memory. */
  void close_codec(void) override;
protected:
  Codec::Encode *ycodec_enc;
};

/** IW44 encoded color image. This class provided functions for managing a
    color image represented as a collection of IW44 wavelet coefficients.  The
    coefficients are stored in a memory efficient data structure.  Member
    function \Ref{get_pixmap} renders an arbitrary segment of the image into a
    \Ref{GPixmap}.  Member functions \Ref{decode_iff} and \Ref{encode_iff}
    read and write DjVu IW44 files (see \Ref{IW44Image.h}).  Both the copy
    constructor and the copy operator are declared as private members. It is
    therefore not possible to make multiple copies of instances of this
    class. */

class IWPixmap::Encode : public IWPixmap
{
public:
  enum CRCBMode { 
    CRCBnone=IW44Image::CRCBnone, 
    CRCBhalf=IW44Image::CRCBhalf, 
    CRCBnormal=IW44Image::CRCBnormal, 
    CRCBfull=IW44Image::CRCBfull };
  /// Destructor
  ~Encode(void) override;
  /** Creates an empty image. Use the pixmap factory or decode
      compressed input to populate the wavelet maps. */
  Encode(void);
  struct Source;
#if !DJVU_LEGACY_ITANIUM_X64
  // Keep the compiler's native calling convention on other targets.
  void init(const GPixmap &bm, const GP<GBitmap> mask=0, CRCBMode crcbmode=CRCBnormal);
#endif
  // CODER
  /** Encodes one data chunk into ByteStream #bs#.  Parameter #parms# controls
      how much data is generated.  The chunk data is written to ByteStream
      #bs# with no IFF header.  Successive calls to #encode_chunk# encode
      successive chunks.  You must call #close_codec# after encoding the last
      chunk of a file. */
  int  encode_chunk(GP<ByteStream> gbs, const IWEncoderParms &parms) override;
  /** Writes a color image into a DjVu IW44 file.  This function creates a
      composite chunk (identifier #FORM:PM44#) composed of #nchunks# chunks
      (identifier #PM44#).  Data for each chunk is generated with
      #encode_chunk# using the corresponding parameters in array #parms#. */
  void encode_iff(IFFByteStream &iff, int nchunks, const IWEncoderParms *parms) override;
  /** Resets the encoder/decoder state.  The first call to #decode_chunk# or
      #encode_chunk# initializes the coder for encoding or decoding.  Function
      #close_codec# must be called after processing the last chunk in order to
      reset the coder and release the associated memory. */
  void close_codec(void) override;
protected:
  Codec::Encode *ycodec_enc, *cbcodec_enc, *crcodec_enc;
};

class IW44Image::Map::Encode : public IW44Image::Map // DJVU_CLASS
{
public:
  Encode(const int w, const int h) : Map(w,h) {}
  // creation (from image)
  void create(const signed char *img8, int imgrowsize, 
              const signed char *msk8=0, int mskrowsize=0);
  // slash resolution
  void slashres(int res);
};

class IW44Image::Codec::Encode : public IW44Image::Codec
{
public:
  struct State;
  Encode(IW44Image::Map &map);
  // Coding
  int code_slice(ZPCodec &zp) override;
  float estimate_decibel(float frac);
  // Data
  void encode_buckets(ZPCodec &zp, int bit, int band,
    IW44Image::Block &blk, IW44Image::Block &eblk, int fbucket, int nbucket);
  int encode_prepare(int band, int fbucket, int nbucket, IW44Image::Block &blk, IW44Image::Block &eblk);
  IW44Image::Map emap;
};

IW44Image::Codec::Encode::Encode(IW44Image::Map &map)
: Codec(map), emap(map.iw,map.ih) {}

//////////////////////////////////////////////////////
/** IW44Image::Transform::Encode
*/

class IW44Image::Transform::Encode : IW44Image::Transform
{
 public:
 // WAVELET TRANSFORM
  /** Forward transform. */
  static void forward(short *p, int w, int h, int rowsize, int begin, int end);
  
  // COLOR TRANSFORM
  /** Extracts Y */
  static void RGB_to_Y(const GPixel *p, int w, int h, int rowsize, 
                       signed char *out, int outrowsize);
  /** Extracts Cb */
  static void RGB_to_Cb(const GPixel *p, int w, int h, int rowsize, 
                        signed char *out, int outrowsize);
  /** Extracts Cr */
  static void RGB_to_Cr(const GPixel *p, int w, int h, int rowsize, 
                        signed char *out, int outrowsize);
};


//////////////////////////////////////////////////////
// MMX IMPLEMENTATION HELPERS
//////////////////////////////////////////////////////


// Note:
// MMX implementation for vertical transforms only.
// Speedup is basically related to faster memory transfer
// The IW44 transform is not CPU bound, it is memory bound.

#ifdef MMX

static const short w9[]  = {9,9,9,9};
static const short w1[]  = {1,1,1,1};
static const int   d8[]  = {8,8};
static const int   d16[] = {16,16};


static inline void
mmx_fv_1 ( short* &q, short* e, int s, int s3 )
{
  while (q<e && (((size_t)q)&0x7))
    {
      int a = (int)q[-s] + (int)q[s];
      int b = (int)q[-s3] + (int)q[s3];
      *q -= iw44_interpolate(a, b);
      q++;
    }
  while (q+3<e)
    {
      MMXar( movq,       q-s,mm0);  // MM0=[ b3, b2, b1, b0 ]
      MMXar( movq,       q+s,mm2);  // MM2=[ c3, c2, c1, c0 ]
      MMXrr( movq,       mm0,mm1);  
      MMXrr( punpcklwd,  mm2,mm0);  // MM0=[ c1, b1, c0, b0 ]
      MMXrr( punpckhwd,  mm2,mm1);  // MM1=[ c3, b3, c2, b2 ]
      MMXar( pmaddwd,    w9,mm0);   // MM0=[ (c1+b1)*9, (c0+b0)*9 ]
      MMXar( pmaddwd,    w9,mm1);   // MM1=[ (c3+b3)*9, (c2+b2)*9 ]
      MMXar( movq,       q-s3,mm2);
      MMXar( movq,       q+s3,mm4);
      MMXrr( movq,       mm2,mm3);
      MMXrr( punpcklwd,  mm4,mm2);  // MM2=[ d1, a1, d0, a0 ]
      MMXrr( punpckhwd,  mm4,mm3);  // MM3=[ d3, a3, d2, a2 ]
      MMXar( pmaddwd,    w1,mm2);   // MM2=[ (a1+d1)*1, (a0+d0)*1 ]
      MMXar( pmaddwd,    w1,mm3);   // MM3=[ (a3+d3)*1, (a2+d2)*1 ]
      MMXar( paddd,      d8,mm0);
      MMXar( paddd,      d8,mm1);
      MMXrr( psubd,      mm2,mm0);  // MM0=[ (c1+b1)*9-a1-d1+8, ...
      MMXrr( psubd,      mm3,mm1);  // MM1=[ (c3+b3)*9-a3-d3+8, ...
      MMXir( psrad,      4,mm0);
      MMXar( movq,       q,mm7);    // MM7=[ p3,p2,p1,p0 ]
      MMXir( psrad,      4,mm1);
      MMXrr( packssdw,   mm1,mm0);  // MM0=[ x3,x2,x1,x0 ]
      MMXrr( psubw,      mm0,mm7);  // MM7=[ p3-x3, p2-x2, ... ]
      MMXra( movq,       mm7,q);
#if defined(_MSC_VER) && defined(_DEBUG)
      MMXemms;
#endif
      q += 4;
    }
}

static inline void
mmx_fv_2 ( short* &q, short* e, int s, int s3 )
{
  while (q<e && (((size_t)q)&0x7))
    {
      int a = (int)q[-s] + (int)q[s];
      int b = (int)q[-s3] + (int)q[s3];
      *q += iw44_lift(a, b);
      q ++;
    }
  while (q+3<e)
    {
      MMXar( movq,       q-s,mm0);  // MM0=[ b3, b2, b1, b0 ]
      MMXar( movq,       q+s,mm2);  // MM2=[ c3, c2, c1, c0 ]
      MMXrr( movq,       mm0,mm1);  
      MMXrr( punpcklwd,  mm2,mm0);  // MM0=[ c1, b1, c0, b0 ]
      MMXrr( punpckhwd,  mm2,mm1);  // MM1=[ c3, b3, c2, b2 ]
      MMXar( pmaddwd,    w9,mm0);   // MM0=[ (c1+b1)*9, (c0+b0)*9 ]
      MMXar( pmaddwd,    w9,mm1);   // MM1=[ (c3+b3)*9, (c2+b2)*9 ]
      MMXar( movq,       q-s3,mm2);
      MMXar( movq,       q+s3,mm4);
      MMXrr( movq,       mm2,mm3);
      MMXrr( punpcklwd,  mm4,mm2);  // MM2=[ d1, a1, d0, a0 ]
      MMXrr( punpckhwd,  mm4,mm3);  // MM3=[ d3, a3, d2, a2 ]
      MMXar( pmaddwd,    w1,mm2);   // MM2=[ (a1+d1)*1, (a0+d0)*1 ]
      MMXar( pmaddwd,    w1,mm3);   // MM3=[ (a3+d3)*1, (a2+d2)*1 ]
      MMXar( paddd,      d16,mm0);
      MMXar( paddd,      d16,mm1);
      MMXrr( psubd,      mm2,mm0);  // MM0=[ (c1+b1)*9-a1-d1+8, ...
      MMXrr( psubd,      mm3,mm1);  // MM1=[ (c3+b3)*9-a3-d3+8, ...
      MMXir( psrad,      5,mm0);
      MMXar( movq,       q,mm7);    // MM7=[ p3,p2,p1,p0 ]
      MMXir( psrad,      5,mm1);
      MMXrr( packssdw,   mm1,mm0);  // MM0=[ x3,x2,x1,x0 ]
      MMXrr( paddw,      mm0,mm7);  // MM7=[ p3+x3, p2+x2, ... ]
      MMXra( movq,       mm7,q);
#if defined(_MSC_VER) && defined(_DEBUG)
      MMXemms;
#endif
      q += 4;
    }
}

#endif /* MMX */

//////////////////////////////////////////////////////
// NEW FILTERS
//////////////////////////////////////////////////////

static void 
filter_fv(short *p, int w, int h, int rowsize, int scale)
{
  int y = 0;
  int s = scale*rowsize;
  int s3 = s+s+s;
  h = (h>0) ? ((h-1)/scale)+1 : 0;
  y += 1;
  p += s;
  while (y-3 < h)
    {
      // 1-Delta
      {
        short *q = p;
        short *e = q+w;
        if (y>=3 && y+3<h)
          {
            // Generic case
#ifdef MMX
            if (scale==1 && MMXControl::mmxflag>0)
              mmx_fv_1(q, e, s, s3);
#endif
            interpolate_vertical<-1>(q, e, s, scale);
          }
        else if (y<h)
          {
            // Special cases
            interpolate_vertical_edge<-1>(q, w, y, h, s, scale);
          }
      }
      // 2-Update
      {
        short *q = p-s3;
        short *e = q+w;
        if (y>=6 && y<h)
          {
            // Generic case
#ifdef MMX
            if (scale==1 && MMXControl::mmxflag>0)
              mmx_fv_2(q, e, s, s3);
#endif
            lift_vertical<1>(q, e, s, scale);
          }
        else if (y>=3)
          {
            // Special cases
            lift_vertical_edge<1>(q, w, y-3, h, s, scale);
          }
      }
      y += 2;
      p += s+s;
    }
}

static void 
filter_fh(short *p, int w, int h, int rowsize, int scale)
{
  int y = 0;
  int s = scale;
  int s3 = s+s+s;
  rowsize *= scale;
  while (y<h)
    {
      short *q = p+s;
      short *e = p+w;
      int a0=0, a1=0, a2=0, a3=0;
      int b0=0, b1=0, b2=0, b3=0;
      if (q < e)
        {
          // Special case: x=1
          a1 = a2 = a3 = q[-s];
          if (q+s<e)
            a2 = q[s];
          if (q+s3<e)
            a3 = q[s3];
          b3 = q[0] - ((a1+a2+1)>>1);
          q[0] = b3;
          q += s+s;
        }
      while (q+s3 < e)
        {
          // Generic case
          a0=a1; 
          a1=a2; 
          a2=a3;
          a3=q[s3];
          b0=b1; 
          b1=b2; 
          b2=b3;
          b3 = q[0] - iw44_interpolate(a1+a2, a0+a3);
          q[0] = b3;
          q[-s3] = q[-s3] + iw44_lift(b1+b2, b0+b3);
          q += s+s;
        }
      while (q < e)
        {
          // Special case: w-3 <= x < w
          a1=a2; 
          a2=a3;
          b0=b1; 
          b1=b2; 
          b2=b3;
          b3 = q[0] - ((a1+a2+1)>>1);
          q[0] = b3;
          q[-s3] = q[-s3] + iw44_lift(b1+b2, b0+b3);
          q += s+s;
        }
      while (q-s3 < e)
        {
          // Special case  w <= x < w+3
          b0=b1; 
          b1=b2; 
          b2=b3;
          b3=0;
          if (q-s3 >= p)
            q[-s3] = q[-s3] + iw44_lift(b1+b2, b0+b3);
          q += s+s;
        }
      y += scale;
      p += rowsize;
    }
}


//////////////////////////////////////////////////////
// WAVELET TRANSFORM 
//////////////////////////////////////////////////////


//----------------------------------------------------
// Function for applying bidimensional IW44 between 
// scale intervals begin(inclusive) and end(exclusive)

void
IW44Image::Transform::Encode::forward(short *p, int w, int h, int rowsize, int begin, int end)
{ 

  // PREPARATION
  filter_begin(w,h);
  // LOOP ON SCALES
  for (int scale=begin; scale<end; scale<<=1)
    {
#ifdef IWTRANSFORM_TIMER
      int tv,th;
      th = tv = GOS::ticks();
#endif
      filter_fh(p, w, h, rowsize, scale);
#ifdef IWTRANSFORM_TIMER
      th = GOS::ticks();
      tv = th - tv;
#endif
      filter_fv(p, w, h, rowsize, scale);
#ifdef IWTRANSFORM_TIMER
      th = GOS::ticks()-th;
      DjVuPrintErrorUTF8("forw%d\tv=%dms h=%dms\n", scale,th,tv);
#endif
    }
  // TERMINATE
  filter_end();
}

//////////////////////////////////////////////////////
// COLOR TRANSFORM 
//////////////////////////////////////////////////////

static const float 
rgb_to_ycc[3][3] = 
{ { 0.304348F,  0.608696F,  0.086956F },      
  { 0.463768F, -0.405797F, -0.057971F },
  {-0.173913F, -0.347826F,  0.521739F } };


#ifdef min
#undef min
#endif
static inline int min(const int x,const int y) {return (x<y)?x:y;}
#ifdef max
#undef max
#endif
static inline int max(const int x,const int y) {return (x>y)?x:y;}

namespace {
enum ColorChannel { Luma, RedChroma, BlueChroma };

// Keep the fixed-point rounding of the 8-bit entry points. Encoders can
// write the same values directly at the wavelet transform's scale.
template<ColorChannel channel, class Sample>
void convert_rgb(const GPixel *p, int w, int h, int rowsize,
                 Sample *out, int outrowsize, int scale = 1, bool invert = false)
{
  int rmul[256], gmul[256], bmul[256];
  for (int k = 0; k < 256; ++k)
    {
      rmul[k] = (int)(k*0x10000*rgb_to_ycc[channel][0]);
      gmul[k] = (int)(k*0x10000*rgb_to_ycc[channel][1]);
      bmul[k] = (int)(k*0x10000*rgb_to_ycc[channel][2]);
    }
  for (int y = 0; y < h; ++y, p += rowsize, out += outrowsize)
    for (int x = 0; x < w; ++x)
      {
        const int c = (rmul[p[x].r] + gmul[p[x].g] + bmul[p[x].b] + 32768) >> 16;
        // A luminance-only pixmap follows the inverted gray bitmap convention.
        const int value = channel == Luma ? (invert ? 127-c : c-128) : max(-128, min(127, c));
        out[x] = static_cast<Sample>(value * scale);
      }
}
}

void
IW44Image::Transform::Encode::RGB_to_Y(const GPixel *p, int w, int h, int rowsize,
                                       signed char *out, int outrowsize)
{
  convert_rgb<Luma>(p, w, h, rowsize, out, outrowsize);
}

void
IW44Image::Transform::Encode::RGB_to_Cb(const GPixel *p, int w, int h, int rowsize,
                                       signed char *out, int outrowsize)
{
  convert_rgb<BlueChroma>(p, w, h, rowsize, out, outrowsize);
}

void
IW44Image::Transform::Encode::RGB_to_Cr(const GPixel *p, int w, int h, int rowsize,
                                       signed char *out, int outrowsize)
{
  convert_rgb<RedChroma>(p, w, h, rowsize, out, outrowsize);
}

//////////////////////////////////////////////////////
// MASKING DECOMPOSITION
//////////////////////////////////////////////////////

//----------------------------------------------------
// Function for applying bidimensional IW44 between 
// scale intervals begin(inclusive) and end(exclusive)
// with a MASK bitmap


namespace {
// Weights and gray levels share a compact grid. The destination image may
// have extra padding, so it always uses its own row stride.
struct MaskGrid
{
  short *weights;
  short *levels;
  int width;
  int height;

  void fill(short *image, int stride, int x, int y, int xmax, int ymax, int gray)
  {
    for (int i = y; i < ymax; ++i)
      for (int j = x; j < xmax; ++j)
        if (!weights[i*width+j])
          {
            image[ptrdiff_t(i)*stride+j] = gray;
            weights[i*width+j] = 1;
          }
  }

  // Return false for a completely masked block. A coarser scale can
  // still supply its missing pixels.
  bool interpolate(short *image, int stride, int x, int y, int scale)
  {
    const int split = scale / 2;
    const int xmax = min(x+scale, width);
    const int ymax = min(y+scale, height);
    // A partial block at the edge borrows samples from its neighbor.
    const int xmin = x+split > width ? x-scale : x;
    const int ymin = y+split > height ? y-scale : y;
    int weight = 0;
    int gray = 0;
    bool missing = false;
    for (int i = ymin; i < ymax; i += split)
      for (int j = xmin; j < xmax; j += split)
        {
          const int k = i*width+j;
          if (weights[k] > 0)
            {
              weight += weights[k];
              gray += weights[k] * levels[k];
            }
          else if (i >= y && j >= x)
            missing = true;
        }
    const int origin = y*width+x;
    if (!weight)
      {
        weights[origin] = 0;
        return false;
      }
    gray /= weight;
    if (missing)
      fill(image, stride, x, y, xmax, ymax, gray);
    weights[origin] = weight >> 2;
    levels[origin] = gray;
    return true;
  }
};
}

static void
interpolate_mask(short *data16, int w, int h, int rowsize,
                 const signed char *mask8, int mskrowsize)
{
  short *count, *sdata;
  GPBuffer<short> gcount(count, w*h);
  GPBuffer<short> gsdata(sdata, w*h);
  for (int i = 0; i < h; ++i)
    for (int j = 0; j < w; ++j)
      {
        count[i*w+j] = mask8[ptrdiff_t(i)*mskrowsize+j] ? 0 : 0x1000;
        sdata[i*w+j] = data16[ptrdiff_t(i)*rowsize+j];
      }
  MaskGrid grid = { count, sdata, w, h };
  bool again = true;
  for (int scale = 2; again && scale < w && scale < h; scale *= 2)
    {
      again = false;
      for (int y = 0; y < h; y += scale)
        for (int x = 0; x < w; x += scale)
          if (!grid.interpolate(data16, rowsize, x, y, scale))
            again = true;
    }
}

// Transfer coefficients selected at this scale. After reconstruction,
// only visible pixels should be restored from the original image.
static void
copy_scale(const short *src, int srcstride, short *dst, int dststride,
           int w, int h, int scale, const signed char *mask = nullptr)
{
  for (int y = 0; y < h; y += scale)
    for (int x = 0; x < w; x += scale)
      if (!mask || !mask[y*w+x])
        dst[ptrdiff_t(y)*dststride+x] = src[ptrdiff_t(y)*srcstride+x];
}

static void
cancel_masked_details(short *data, const signed char *mask, int w, int h, int scale)
{
  // Keep the low-pass sample of each square, even if it is masked.
  const int step = 2 * scale;
  for (int y = 0; y < h; y += step)
    {
      for (int x = scale; x < w; x += step)
        if (mask[y*w+x])
          data[y*w+x] = 0;
      if (y+scale < h)
        for (int x = 0; x < w; x += scale)
          if (mask[(y+scale)*w+x])
            data[(y+scale)*w+x] = 0;
    }
}

static void
coarsen_mask(signed char *mask, int w, int h, int scale)
{
  // Odd rows remain intact and supply the neighbors of the next even row.
  const signed char *below = mask;
  for (int y = 0; y < h; y += 2*scale)
    {
      signed char *row = mask + y*w;
      const signed char *above = y+scale < h ? row+w*scale : below;
      for (int x = 0; x < w; x += 2*scale)
        row[x] = row[x] && below[x] && above[x] &&
                 (x == 0 || row[x-scale]) && (x+scale >= w || row[x+scale]);
      below = above;
    }
}

static void
forward_mask(short *data16, int w, int h, int rowsize, int begin, int end,
             const signed char *mask8, int mskrowsize)
{
  short *sdata;
  GPBuffer<short> gsdata(sdata, w*h);
  signed char *smask;
  GPBuffer<signed char> gsmask(smask, w*h);
  for (int i = 0; i < h; ++i)
    memcpy(smask+i*w, mask8+ptrdiff_t(i)*mskrowsize, w);
  for (int scale = begin; scale < end; scale *= 2)
    {
      copy_scale(data16, rowsize, sdata, w, w, h, scale);
      IW44Image::Transform::Encode::forward(sdata, w, h, w, scale, 2*scale);
      cancel_masked_details(sdata, smask, w, h, scale);
      IW44Image::Transform::Decode::backward(sdata, w, h, w, 2*scale, scale);
      copy_scale(data16, rowsize, sdata, w, w, h, scale, smask);
      IW44Image::Transform::Encode::forward(sdata, w, h, w, scale, 2*scale);
      copy_scale(sdata, w, data16, rowsize, w, h, scale);
      coarsen_mask(smask, w, h, scale);
    }
}

namespace {
using EncodingMap = IW44Image::Map::Encode;
const int wavelet_scale = 1 << iw_shift;

void decompose_plane(EncodingMap &map, short *data16, const signed char *msk8, int mskrowsize)
{
  const int iw = map.iw, ih = map.ih, bw = map.bw, bh = map.bh;
  DJVU_PROGRESS_TASK(transf,"create iw44 map",3);
  // Handle bitmask
  if (msk8)
    {
      // Interpolate pixels below mask
      DJVU_PROGRESS_RUN(transf, 1);
      interpolate_mask(data16, iw, ih, bw, msk8, mskrowsize);
      // Multiscale iterative masked decomposition
      DJVU_PROGRESS_RUN(transf, 3);
      forward_mask(data16, iw, ih, bw, 1, 32, msk8, mskrowsize);
    }
  else
    {
      // Perform traditional decomposition
      DJVU_PROGRESS_RUN(transf, 3);
      IW44Image::Transform::Encode::forward(data16, iw, ih, bw, 1, 32);
    }
  // Copy coefficient into blocks
  short *p = data16;
  IW44Image::Block *block = map.blocks;
  for (int i=0; i<bh; i+=32)
    {
      for (int j=0; j<bw; j+=32)
        {
          short liftblock[1024];
          // transfer coefficients at (p+j) into aligned block
          short *pp = p + j;
          short *pl = liftblock;
          for (int ii=0; ii<32; ii++, pp+=bw)
            for (int jj=0; jj<32; jj++) 
              *pl++ = pp[jj];
          // transfer into IW44Image::Block (apply zigzag and scaling)
          block->read_liftblock(liftblock, &map);
          block++;
        }
      // next row of blocks
      p += 32*bw;
    }
}

// A producer writes the visible samples directly into the padded transform
// buffer. Only the right and bottom margins need explicit initialization.
template<class Fill>
void create_wavelet_map(EncodingMap &map, const signed char *mask, int maskstride, Fill fill)
{
  // Empty pixmaps have no blocks. Even a zero-length write would
  // require a valid buffer, and there is no first row to sample.
  if (!map.bw || !map.bh)
    return;
  // The filters index the padded grid using signed int offsets.
  if (map.bh > INT_MAX / map.bw)
    G_THROW("IW44Image: inconsistent image size (corrupted file?)");
  short *data;
  GPBuffer<short> storage(data, size_t(map.bw) * map.bh);
  fill(data, map.bw);
  if (map.iw < map.bw)
    for (int y = 0; y < map.ih; ++y)
      memset(data + size_t(y)*map.bw + map.iw, 0, (map.bw-map.iw)*sizeof(short));
  if (map.ih < map.bh)
    memset(data + size_t(map.ih)*map.bw, 0, size_t(map.bh-map.ih)*map.bw*sizeof(short));
  decompose_plane(map, data, mask, maskstride);
}
}

void
IW44Image::Map::Encode::create(const signed char *img8, int imgrowsize,
                              const signed char *msk8, int mskrowsize)
{
  create_wavelet_map(*this, msk8, mskrowsize, [&](short *data, int stride) {
    for (int y = 0; y < ih; ++y)
      for (int x = 0; x < iw; ++x)
        data[ptrdiff_t(y)*stride+x] = img8[ptrdiff_t(y)*imgrowsize+x] * wavelet_scale;
  });
}

void 
IW44Image::Map::Encode::slashres(int res)
{
  int minbucket = 1;
  if (res < 2)
    return;
  else if (res < 4)
    minbucket=16;
  else if (res < 8)
    minbucket=4;
  for (int blockno=0; blockno<nb; blockno++)
    for (int buckno=minbucket; buckno<64; buckno++)
      blocks[blockno].zero(buckno);
}

// A previously emitted coefficient stays active regardless of threshold.
static int
coefficient_state(int value, int estimate, int threshold)
{
  typedef IW44Image::Codec Codec;
  if (estimate)
    return Codec::ACTIVE;
  if (value >= threshold || value <= -threshold)
    return Codec::NEW | Codec::UNK;
  return Codec::UNK;
}

// encode_prepare
// -- compute the states prior to encoding the buckets
int
IW44Image::Codec::Encode::encode_prepare(int band, int fbucket, int nbucket, IW44Image::Block &blk, IW44Image::Block &eblk)
{
  int bbstate = 0;
  // compute state of all coefficients in all buckets
  if (band) 
    {
      // Band other than zero
      int thres = quant_hi[band];
      char *cstate = coeffstate;
      for (int buckno=0; buckno<nbucket; buckno++, cstate+=16)
        {
          const short *pcoeff = blk.data(fbucket+buckno);
          const short *epcoeff = eblk.data(fbucket+buckno);
          // A missing bucket needs no per-coefficient state.
          int bstatetmp = UNK;
          if (pcoeff)
            {
              bstatetmp = 0;
              for (int i=0; i<16; ++i)
                {
                  const int estimate = epcoeff ? epcoeff[i] : 0;
                  cstate[i] = coefficient_state(pcoeff[i], estimate, thres);
                  bstatetmp |= cstate[i];
                }
            }
          bucketstate[buckno] = bstatetmp;
          bbstate |= bstatetmp;
        }
    }
  else
    {
      // Band zero ( fbucket==0 implies band==zero and nbucket==1 )
      const short *pcoeff = blk.data(0, &map);
      const short *epcoeff = eblk.data(0, &emap);
      char *cstate = coeffstate;
      for (int i=0; i<16; i++)
        {
          if (cstate[i] != ZERO)
            cstate[i] = coefficient_state(pcoeff[i], epcoeff[i], quant_lo[i]);
          bbstate |= cstate[i];
        }
      bucketstate[0] = bbstate;
    }
  return bbstate;
}

static void
encode_mantissas(ZPCodec &zp, const IW44Band &group,
                  IW44Image::Block &blk, IW44Image::Map &emap)
{
  IW44Image::Codec &codec = group.codec;
  for (int b=0; b<group.count; ++b)
    if (codec.bucketstate[b] & IW44Image::Codec::ACTIVE)
      {
        const short *source = blk.data(group.first+b);
        short *values = group.reconstructed.data(group.first+b, &emap);
        for (int i=0; i<16; ++i)
          if (codec.coeffstate[16*b+i] & IW44Image::Codec::ACTIVE)
            {
              const int threshold = group.threshold(i);
              const int magnitude = source[i] < 0 ? -source[i] : source[i];
              const bool high = magnitude >= values[i];
              if (values[i] <= 3*threshold)
                zp.encoder(high, codec.ctxMant);
              else
                zp.IWencoder(high);
              values[i] += (threshold >> 1) - (high ? 0 : threshold);
            }
      }
}

void
IW44Image::Codec::Encode::encode_buckets(ZPCodec &zp, int bit, int band,
                                         IW44Image::Block &blk, IW44Image::Block &eblk,
                                         int fbucket, int nbucket)
{
  const IW44Band group = { *this, eblk, bit, band, fbucket, nbucket };
  int state = encode_prepare(band, fbucket, nbucket, blk, eblk);
  if (nbucket < 16 || (state & ACTIVE))
    state |= NEW;
  else if (state & UNK)
    {
      zp.encoder((state & NEW) != 0, ctxRoot);
#ifdef TRACE
      DjVuPrintMessage("bbstate[bit=%d,band=%d] = %d\n", bit, band, state);
#endif
    }
  if (state & NEW)
    {
      group.flags<true>(zp, state);
      for (int b=0; b<nbucket; ++b)
        if (bucketstate[b] & NEW)
          {
            const short *source = blk.data(fbucket+b);
            short *values = eblk.data(fbucket+b, &emap);
            group.starts(b, [&](int i, char flag, BitContext &ctx) {
              const bool active = (flag & NEW) != 0;
              zp.encoder(active, ctx);
              if (active)
                {
                  zp.IWencoder(source[i] < 0);
                  const int threshold = group.threshold(i);
                  values[i] = threshold + (threshold >> 1);
                }
            });
          }
    }
  if (state & ACTIVE)
    encode_mantissas(zp, group, blk, emap);
}

// The first bucket holds seven low-frequency bands. Its first four
// coefficients have distinct norms, followed by three groups of four.
// Each higher-frequency band uses one norm for all of its buckets.
static float
block_mse(const IW44Image::Block &source, const IW44Image::Block &encoded)
{
  float mse = 0;
  for (int band = 0; band < 10; ++band)
    for (int i = 0; i < bandbuckets[band].size; ++i)
      {
        const int bucket = bandbuckets[band].start + i;
        const short *coeff = source.data(bucket);
        if (!coeff)
          continue;
        const short *estimate = encoded.data(bucket);
        for (int k = 0; k < 16; ++k)
          {
            const int norm = band ? band+6 : (k < 4 ? k : 3+k/4);
            float delta = coeff[k];
            if (estimate)
              delta = (float)abs((int)coeff[k]) - estimate[k];
            mse += iw_norm[norm] * delta * delta;
          }
      }
  return mse / 1024;
}

static void
order_errors(float &lo, float &hi)
{
  if (lo > hi)
    {
      const float tmp = lo;
      lo = hi;
      hi = tmp;
    }
}

// Keep the original in-place partition order. The sum of the upper tail
// affects the slice at which a decibel-limited encoder stops.
static void
partition_errors(float *errors, int count, int point)
{
  int first = 0;
  int last = count-1;
  while (first < point)
    {
      int lo = first;
      int hi = last;
      order_errors(errors[lo], errors[hi]);
      float pivot = errors[(lo+hi)/2];
      order_errors(errors[lo], pivot);
      order_errors(pivot, errors[hi]);
      while (lo < hi)
        {
          order_errors(errors[lo], errors[hi]);
          while (errors[lo] < pivot || (errors[lo] == pivot && lo < hi))
            ++lo;
          while (errors[hi] > pivot)
            --hi;
        }
      if (point >= lo)
        first = lo;
      else
        last = lo-1;
    }
}

float
IW44Image::Codec::Encode::estimate_decibel(float frac)
{
  float *errors;
  GPBuffer<float> buffer(errors, map.nb);
  for (int i = 0; i < map.nb; ++i)
    errors[i] = block_mse(map.blocks[i], emap.blocks[i]);

  const int last = map.nb-1;
  const int point = min(last, max(0, (int)floor(last*(1.0-frac)+0.5)));
  partition_errors(errors, map.nb, point);
  float mse = 0;
  for (int i = point; i < map.nb; ++i)
    mse += errors[i];
  mse /= map.nb-point;
  const float factor = 255 << iw_shift;
  return (float)(10.0 * log(factor * factor / mse) / 2.302585125);
}


//////////////////////////////////////////////////////
// IW44IMAGE ENCODING ROUTINES
//////////////////////////////////////////////////////


void 
IW44Image::PrimaryHeader::encode(GP<ByteStream> gbs)
{
  gbs->write8(serial);
  gbs->write8(slices);
}

void 
IW44Image::SecondaryHeader::encode(GP<ByteStream> gbs)
{
  gbs->write8(major);
  gbs->write8(minor);
}

void 
IW44Image::TertiaryHeader::encode(GP<ByteStream> gbs)
{
  gbs->write8(xhi);
  gbs->write8(xlo);
  gbs->write8(yhi);
  gbs->write8(ylo);
  gbs->write8(crcbdelay);
}



GP<IW44Image>
IW44Image::create_encode(const ImageType itype)
{
  return Factory::empty<IWBitmap::Encode, IWPixmap::Encode>(itype);
}

// Each encoder describes the inputs needed to build its maps. Keep
// references only for the duration of import, never in the image.
template<class Encoder, class... Args>
static GP<IW44Image>
initialize_encoder(const Args &...args)
{
  Encoder *encoder = new Encoder();
  // Acquire the reference before importing the source, which can throw.
  GP<IW44Image> owner = encoder;
  const typename Encoder::Source source = {args...};
  source(*encoder);
  return owner;
}

GP<IW44Image>
IW44Image::create_encode(const GBitmap &bm, const GP<GBitmap> mask)
{
  return initialize_encoder<IWBitmap::Encode>(bm, mask);
}


IWBitmap::Encode::Encode(void)
: IWBitmap(), ycodec_enc(0)
{}

IWBitmap::Encode::~Encode()
{
  close_codec();
}

// A short-lived view of the maps and progressive counters in the image.
// No map or counter is copied when another chunk is started.
struct IW44Image::Codec::Encode::State
{
  explicit State(IW44Image &image)
    : y(image.ymap), cb(image.cbmap), cr(image.crmap), slices(image.cslice),
      serial(image.cserial), bytes(image.cbytes), db_frac(image.db_frac) {}

  Map *&y, *&cb, *&cr;
  int &slices, &serial, &bytes;
  const float &db_frac;
};

namespace {
using EncoderState = IW44Image::Codec::Encode::State;

struct WaveletMask
{
  explicit WaveletMask(GBitmap *mask)
    : pixels(mask ? reinterpret_cast<const signed char *>((*mask)[0]) : nullptr),
      stride(mask ? mask->rowsize() : 0) {}

  const signed char *pixels;
  int stride;
};

// Publish each allocation to the owner before transforming its pixels.
IW44Image::Map::Encode *create_plane(IW44Image::Map *&plane, int w, int h)
{
  auto *map = new IW44Image::Map::Encode(w, h);
  plane = map;
  return map;
}

void prepare_bitmap(IWBitmap &image, const GBitmap &bm, GBitmap *gmask)
{
  EncoderState state(image);
  delete state.y;
  state.y = nullptr;
  const int w = bm.columns(), h = bm.rows();
  const int g = bm.get_grays() - 1;
  if (w <= 0 || h <= 0 || g <= 0)
    G_THROW("IW44Image: inconsistent image size (corrupted file?)");
  short bconv[256];
  for (int i = 0; i < 256; ++i)
    bconv[i] = (max(0,min(255,i*255/g)) - 128) * wavelet_scale;
  const WaveletMask mask(gmask);
  auto *map = create_plane(state.y, w, h);
  create_wavelet_map(*map, mask.pixels, mask.stride, [&](short *data, int stride) {
    for (int y = 0; y < h; ++y)
      {
        const unsigned char *src = bm[y];
        short *row = data + ptrdiff_t(y)*stride;
        for (int x = 0; x < w; ++x)
          row[x] = bconv[src[x]];
      }
  });
}

template<ColorChannel channel>
void create_rgb_map(EncodingMap &map, const GPixmap &pm, const WaveletMask &mask, bool invert = false)
{
  create_wavelet_map(map, mask.pixels, mask.stride, [&](short *data, int stride) {
    convert_rgb<channel>(pm[0], map.iw, map.ih, pm.rowsize(), data, stride, wavelet_scale, invert);
  });
}

void prepare_pixmap(IWPixmap &image, const GPixmap &pm, GBitmap *gmask,
                    IW44Image::CRCBMode mode, int &crcb_delay, int &crcb_half)
{
  image.close_codec();
  switch (mode)
    {
    case IW44Image::CRCBnone:   crcb_half=1; crcb_delay=-1; break;
    case IW44Image::CRCBhalf:   crcb_half=1; crcb_delay=10; break;
    case IW44Image::CRCBnormal: crcb_half=0; crcb_delay=10; break;
    case IW44Image::CRCBfull:   crcb_half=0; crcb_delay= 0; break;
    }
  EncoderState state(image);
  delete state.y;
  delete state.cb;
  delete state.cr;
  state.y = state.cb = state.cr = nullptr;
  const int w = pm.columns(), h = pm.rows();
  auto *eymap = create_plane(state.y, w, h);
  const WaveletMask mask(gmask);
  // Construct the luminance map first.
  DJVU_PROGRESS_TASK(create,"initialize pixmap",3);
  DJVU_PROGRESS_RUN(create,(crcb_delay>=0 ? 1 : 3));
  create_rgb_map<Luma>(*eymap, pm, mask, crcb_delay < 0);
  // Create chrominance maps
  if (crcb_delay >= 0)
    {
      auto *ecbmap = create_plane(state.cb, w, h);
      auto *ecrmap = create_plane(state.cr, w, h);
      // Process CB information
      DJVU_PROGRESS_RUN(create,2);
      create_rgb_map<BlueChroma>(*ecbmap, pm, mask);
      // Process CR information
      DJVU_PROGRESS_RUN(create,3);
      create_rgb_map<RedChroma>(*ecrmap, pm, mask);
      // Perform chrominance reduction (CRCBhalf)
      if (crcb_half)
        {
          ecbmap->slashres(2);
          ecrmap->slashres(2);
        }
    }
}

} // namespace

void
IWBitmap::Encode::init(const GBitmap &bm, const GP<GBitmap> gmask)
{
  close_codec();
  prepare_bitmap(*this, bm, gmask);
}

void
IWBitmap::Encode::close_codec(void)
{
  delete ycodec_enc;
  ycodec_enc = 0;
  IWBitmap::close_codec();
}

namespace {

// A pixmap may be encoded without chrominance (CRCBnone). It still uses
// the pixmap progress labels and writes a PM44 form.
struct ChromaEncoding
{
  IW44Image::Codec::Encode *&cb, *&cr;
  const int &delay;
  const int &half;
  bool has_maps;
};

void
write_chunk_headers(const GP<ByteStream> &out, int serial, int nslices,
                    const IW44Image::Map &map, const ChromaEncoding *chroma)
{
  IW44Image::PrimaryHeader primary;
  primary.serial = serial;
  primary.slices = nslices;
  primary.encode(out);
  if (serial != 0)
    return;

  IW44Image::SecondaryHeader secondary;
  secondary.major = IWCODEC_MAJOR;
  secondary.minor = IWCODEC_MINOR;
  if (!chroma || !chroma->has_maps)
    secondary.major |= 0x80;
  secondary.encode(out);

  IW44Image::TertiaryHeader tertiary;
  tertiary.xhi = (map.iw >> 8) & 0xff;
  tertiary.xlo = map.iw & 0xff;
  tertiary.yhi = (map.ih >> 8) & 0xff;
  tertiary.ylo = map.ih & 0xff;
  tertiary.crcbdelay = 0;
  if (chroma)
    {
      tertiary.crcbdelay = chroma->half ? 0x00 : 0x80;
      if (chroma->delay >= 0)
        tertiary.crcbdelay |= chroma->delay;
    }
  tertiary.encode(out);
}

// Byte and slice limits are cumulative across progressive chunks.
bool
reached_chunk_limit(const IWEncoderParms &parm, const EncoderState &pos,
                    ByteStream &payload, float estdb, int nslices)
{
  return (parm.decibels > 0 && estdb >= parm.decibels) ||
         (parm.bytes > 0 && payload.tell()+pos.bytes >= parm.bytes) ||
         (parm.slices > 0 && nslices+pos.slices >= parm.slices);
}

int
write_wavelet_chunk(const GP<ByteStream> &out, const IWEncoderParms &parm,
                    EncoderState &pos, IW44Image::Codec::Encode &y,
                    const ChromaEncoding *chroma)
{
  pos.bytes += sizeof(IW44Image::PrimaryHeader);
  if (pos.serial == 0)
    pos.bytes += sizeof(IW44Image::SecondaryHeader) + sizeof(IW44Image::TertiaryHeader);

  int flag = 1;
  int nslices = 0;
  GP<ByteStream> payload = ByteStream::create();
  DJVU_PROGRESS_TASK(chunk, chroma ? "encode pixmap chunk" : "encode chunk",
                     parm.slices-pos.slices);
  {
    // The ZP codec must finish flushing the stream before the payload is copied.
    float estdb = -1.0;
    GP<ZPCodec> zp = ZPCodec::create(payload, true, true);
    while (flag)
      {
        if (reached_chunk_limit(parm, pos, *payload, estdb, nslices))
          break;
        DJVU_PROGRESS_RUN(chunk, (1+nslices-pos.slices)|0xf);
        flag = y.code_slice(*zp);
        if (flag && parm.decibels>0 &&
            (y.curband==0 || estdb>=parm.decibels-DECIBEL_PRUNE))
          estdb = y.estimate_decibel(pos.db_frac);
        if (chroma && chroma->cr && chroma->cb && pos.slices+nslices>=chroma->delay)
          {
            flag |= chroma->cb->code_slice(*zp);
            flag |= chroma->cr->code_slice(*zp);
          }
        ++nslices;
      }
  }
  write_chunk_headers(out, pos.serial, nslices, y.map, chroma);
  payload->seek(0);
  out->copy(*payload);
  pos.bytes += payload->tell();
  pos.slices += nslices;
  ++pos.serial;
  return flag;
}

// A non-null luma encoder marks the entire progressive session as open.
// Publish it only after both optional chroma planes have been constructed.
// A failed first call can then be retried on the same pixmap.
void
open_encoders(EncoderState &pos, IW44Image::Codec::Encode *&codec,
              ChromaEncoding *chroma)
{
  typedef IW44Image::Codec::Encode Plane;
  // Keep the temporary owner and its template instantiations local to this file.
  auto destroy = [](Plane *plane) { delete plane; };
  typedef std::unique_ptr<Plane, decltype(destroy)> Pending;
  Pending y(new Plane(*pos.y), destroy);
  if (chroma && chroma->has_maps)
    {
      Pending cb(new Plane(*pos.cb), destroy);
      chroma->cr = new Plane(*pos.cr);
      chroma->cb = cb.release();
    }
  pos.slices = pos.serial = pos.bytes = 0;
  codec = y.release();
}

template<class Image>
int
encode_wavelet_chunk(const GP<ByteStream> &out, const IWEncoderParms &parm,
                     Image &image, IW44Image::Codec::Encode *&codec,
                     ChromaEncoding *chroma = nullptr)
{
  EncoderState pos(image);
  if (parm.slices == 0 && parm.bytes == 0 && parm.decibels == 0)
    G_THROW(chroma ? ERR_MSG("IW44Image.need_stop2") : ERR_MSG("IW44Image.need_stop"));
  if (!pos.y)
    G_THROW(chroma ? ERR_MSG("IW44Image.empty_object2") : ERR_MSG("IW44Image.empty_object"));
  if (chroma)
    chroma->has_maps = pos.cr && pos.cb;
  if (!codec)
    open_encoders(pos, codec, chroma);
  return write_wavelet_chunk(out, parm, pos, *codec, chroma);
}

template<class Image>
void
encode_iw44_form(Image &encoder, IFFByteStream &iff, int nchunks,
                 const IWEncoderParms *parms, bool open)
{
  const bool pixmap = std::is_base_of<IWPixmap, Image>::value;
  if (open)
    G_THROW(pixmap ? ERR_MSG("IW44Image.left_open3") : ERR_MSG("IW44Image.left_open1"));
  iff.put_chunk(pixmap ? "FORM:PM44" : "FORM:BM44", 1);
  DJVU_PROGRESS_TASK(iff, pixmap ? "encode pixmap chunk" : "encode iff chunk", nchunks);
  int flag = 1;
  for (int i=0; flag && i<nchunks; ++i)
    {
      DJVU_PROGRESS_RUN(iff, i+1);
      iff.put_chunk(pixmap ? "PM44" : "BM44");
      flag = encoder.encode_chunk(iff.get_bytestream(), parms[i]);
      iff.close_chunk();
    }
  iff.close_chunk();
  encoder.close_codec();
}

} // namespace

int
IWBitmap::Encode::encode_chunk(GP<ByteStream> gbs, const IWEncoderParms &parm)
{
  return encode_wavelet_chunk(gbs, parm, *this, ycodec_enc);
}

void
IWBitmap::Encode::encode_iff(IFFByteStream &iff, int nchunks, const IWEncoderParms *parms)
{
  encode_iw44_form(*this, iff, nchunks, parms, ycodec_enc != nullptr);
}

// A source is consumed synchronously. The progressive encoder retains only
// the resulting maps and coding parameters, never the pixmap or its mask.
struct IWPixmap::Encode::Source
{
  const GPixmap &pixels;
  const GP<GBitmap> &mask;
  IW44Image::CRCBMode mode;

#if defined(__MINGW32__) && defined(__clang__)
  // As in IW44Image::Factory, avoid a new auto-exported private helper.
  __attribute__((always_inline))
#endif
  void operator()(Encode &image) const
  {
    prepare_pixmap(image, pixels, mask, mode, image.crcb_delay, image.crcb_half);
  }

#if DJVU_LEGACY_ITANIUM_X64
  // The old out-of-line initializer was exported despite its definition
  // being private to this translation unit. Its first argument is 'this'.
  static void init(Encode *image, const GPixmap &, GP<GBitmap>, CRCBMode)
    __asm__("_ZN4DJVU8IWPixmap6Encode4initERKNS_7GPixmapENS_2GPINS_7GBitmapEEENS1_8CRCBModeE");
#endif
};

GP<IW44Image>
IW44Image::create_encode(
  const GPixmap &pm, const GP<GBitmap> gmask, CRCBMode crcbmode)
{
  return initialize_encoder<IWPixmap::Encode>(pm, gmask, crcbmode);
}

IWPixmap::Encode::Encode(void)
: IWPixmap(), ycodec_enc(0), cbcodec_enc(0), crcodec_enc(0)
{}

IWPixmap::Encode::~Encode()
{
  close_codec();
}

#if DJVU_LEGACY_ITANIUM_X64
void
IWPixmap::Encode::Source::init(Encode *image, const GPixmap &pm, GP<GBitmap> mask, CRCBMode mode)
{
  Source{pm, mask, static_cast<IW44Image::CRCBMode>(mode)}(*image);
}
#else
void
IWPixmap::Encode::init(const GPixmap &pm, const GP<GBitmap> mask, CRCBMode mode)
{
  Source{pm, mask, static_cast<IW44Image::CRCBMode>(mode)}(*this);
}
#endif

void
IWPixmap::Encode::encode_iff(IFFByteStream &iff, int nchunks, const IWEncoderParms *parms)
{
  encode_iw44_form(*this, iff, nchunks, parms, ycodec_enc != nullptr);
}

void
IWPixmap::Encode::close_codec(void)
{
  delete ycodec_enc;
  delete cbcodec_enc;
  delete crcodec_enc;
  ycodec_enc = crcodec_enc = cbcodec_enc = 0;
  IWPixmap::close_codec();
}

int
IWPixmap::Encode::encode_chunk(GP<ByteStream> gbs, const IWEncoderParms &parm)
{
  ChromaEncoding chroma = {cbcodec_enc, crcodec_enc, crcb_delay, crcb_half, false};
  return encode_wavelet_chunk(gbs, parm, *this, ycodec_enc, &chroma);
}

// code_slice
// -- read/write a slice of datafile

int
IW44Image::Codec::Encode::code_slice(ZPCodec &zp)
{
  // Check that code_slice can still run
  if (curbit < 0)
    return 0;
  // Perform coding
  if (! is_null_slice(curbit, curband))
    {
      for (int blockno=0; blockno<map.nb; blockno++)
        {
          const int fbucket = bandbuckets[curband].start;
          const int nbucket = bandbuckets[curband].size;
          encode_buckets(zp, curbit, curband, 
                         map.blocks[blockno], emap.blocks[blockno], 
                         fbucket, nbucket);
        }
    }
  return finish_code_slice(zp);
}



#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif
#endif // NEED_DECODER_ONLY


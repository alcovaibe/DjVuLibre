// SPDX-License-Identifier: GPL-2.0-or-later
// Private IW44 helpers shared by the forward and inverse transforms.
// Include after IW44Image.h with IW44IMAGE_IMPLIMENTATION enabled.
#ifndef DJVU_IW44_CODEC_HELPERS_H
#define DJVU_IW44_CODEC_HELPERS_H

#include "IW44Image.h"
#include "ZPCodec.h"

#ifdef HAVE_NAMESPACES
namespace DJVU {
#endif
namespace {

// The four-tap filters use signed samples. Multiplication by nine
// is defined for negative sums too, unlike shifting them left in C++11.
// Keep the two rounding constants identical in both transform directions.
inline int iw44_interpolate(int near_sum, int far_sum)
{
  return (9*near_sum - far_sum + 8) >> 4;
}

inline int iw44_lift(int near_sum, int far_sum)
{
  return (9*near_sum - far_sum + 16) >> 5;
}

// The MMX paths leave any unprocessed tail for these scalar kernels.
template<int Direction>
inline void
lift_vertical(short *q, short *end, int stride, int scale)
{
  const int far_stride = 3 * stride;
  for (; q<end; q+=scale)
    {
      const int near_sum = q[-stride] + q[stride];
      const int far_sum = q[-far_stride] + q[far_stride];
      *q += Direction * iw44_lift(near_sum, far_sum);
    }
}

template<int Direction>
inline void
interpolate_vertical(short *q, short *end, int stride, int scale)
{
  const int far_stride = 3 * stride;
  for (; q<end; q+=scale)
    {
      const int near_sum = q[-stride] + q[stride];
      const int far_sum = q[-far_stride] + q[far_stride];
      *q += Direction * iw44_interpolate(near_sum, far_sum);
    }
}

// Boundary interpolation repeats the last even row if the next is absent.
template<int Direction>
inline void
interpolate_vertical_edge(short *row, int width, int y, int height, int stride, int scale)
{
  const short *next = y+1 < height ? row+stride : row-stride;
  for (int x=0; x<width; x+=scale)
    row[x] += Direction * ((row[x-stride] + next[x] + 1) >> 1);
}

// At the top and bottom, missing samples in the lifting step are zero.
// Use the same rounded update for the forward (+1) and inverse (-1) pass.
template<int Direction>
inline void
lift_vertical_edge(short *row, int width, int y, int height, int stride, int scale)
{
  const int far_stride = 3 * stride;
  for (int x=0; x<width; x+=scale)
    {
      const int near_sum = (y >= 1 ? row[x-stride] : 0)
                         + (y+1 < height ? row[x+stride] : 0);
      const int far_sum = (y >= 3 ? row[x-far_stride] : 0)
                        + (y+3 < height ? row[x+far_stride] : 0);
      row[x] += Direction * iw44_lift(near_sum, far_sum);
    }
}

// Both directions must visit buckets and coefficients in the same order.
// The encoder predicts contexts from its reconstructed block, just as
// the decoder does from the partially decoded block.
struct IW44Band
{
  using Codec = IW44Image::Codec;
  Codec &codec;
  IW44Image::Block &reconstructed;
  int bit, band, first, count;

  int threshold(int i) const
  {
    return band == 0 ? codec.quant_lo[i] : codec.quant_hi[band];
  }

  int bucket_context(int bucket, int state) const
  {
    int ctx = 0;
#ifndef NOCTX_BUCKET_UPPER
    if (band > 0)
      {
        const int index = (first + bucket) << 2;
        const short *upper = reconstructed.data(index >> 4);
        if (upper)
          {
            upper += index & 15;
            for (int i=0; i<4 && ctx<3; ++i)
              if (upper[i])
                ++ctx;
          }
      }
#endif
#ifndef NOCTX_BUCKET_ACTIVE
    if (state & Codec::ACTIVE)
      ctx |= 4;
#endif
    return ctx;
  }

  template<bool Encoding>
  void flags(ZPCodec &zp, int state) const
  {
    for (int b=0; b<count; ++b)
      {
        char &flag = codec.bucketstate[b];
        if (!(flag & Codec::UNK))
          continue;
        BitContext &ctx = codec.ctxBucket[band][bucket_context(b, state)];
        if (Encoding)
          zp.encoder((flag & Codec::NEW) != 0, ctx);
        else if (zp.decoder(ctx))
          flag |= Codec::NEW;
#ifdef TRACE
        DjVuPrintMessage("  bucketstate[bit=%d,band=%d,buck=%d] = %d\n",
                         bit, band, b, Encoding ? (flag & ~Codec::ZERO) : flag);
#endif
      }
  }

  // The number of still unknown coefficients contributes to the context
  // until the first new coefficient in this bucket.
  template<class CodeStart>
  void starts(int bucket, CodeStart code_start) const
  {
    char *states = codec.coeffstate + 16*bucket;
#ifndef NOCTX_EXPECT
    int remaining = 0;
    for (int i=0; i<16; ++i)
      if (states[i] & Codec::UNK)
        ++remaining;
#endif
    for (int i=0; i<16; ++i)
      {
        if (!(states[i] & Codec::UNK))
          continue;
        int ctx = 0;
#ifndef NOCTX_EXPECT
        ctx = remaining < 7 ? remaining : 7;
#endif
#ifndef NOCTX_ACTIVE
        if (codec.bucketstate[bucket] & Codec::ACTIVE)
          ctx |= 8;
#endif
        code_start(i, states[i], codec.ctxStart[ctx]);
#ifndef NOCTX_EXPECT
        if (states[i] & Codec::NEW)
          remaining = 0;
        else if (remaining > 0)
          --remaining;
#endif
#ifdef TRACE
        DjVuPrintMessage("    coeffstate[bit=%d,band=%d,buck=%d,c=%d] = %d\n",
                         bit, band, bucket, i, states[i]);
#endif
      }
  }
};

}
#ifdef HAVE_NAMESPACES
}
#endif
#endif

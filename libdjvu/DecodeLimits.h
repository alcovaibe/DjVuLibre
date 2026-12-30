// Internal per-decode limits for master2. A build may choose lower ceilings.
#ifndef DJVU_DECODE_LIMITS_H
#define DJVU_DECODE_LIMITS_H

// Each IW44 map is a grid of 32 by 32 sample blocks. A color layer has
// at most three such maps. Count the padded grid, including partial edges.
#ifndef DJVU_MAX_IW44_BLOCKS
# define DJVU_MAX_IW44_BLOCKS 98304
#endif
#if DJVU_MAX_IW44_BLOCKS < 1 || DJVU_MAX_IW44_BLOCKS > 98304
# error DJVU_MAX_IW44_BLOCKS must be in the range 1 to 98304
#endif

#endif

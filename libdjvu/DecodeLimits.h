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

// One shared allowance for a complete hidden-text tree, including its root.
#ifndef DJVU_MAX_TEXT_ZONES
# define DJVU_MAX_TEXT_ZONES 262144
#endif
#if DJVU_MAX_TEXT_ZONES < 1 || DJVU_MAX_TEXT_ZONES > 262144
# error DJVU_MAX_TEXT_ZONES must be in the range 1 to 262144
#endif

// JPEG decoding can hold a three-byte P6 stream and an RGB pixmap together.
#ifndef DJVU_MAX_JPEG_PIXELS
# define DJVU_MAX_JPEG_PIXELS 41943040
#endif
#if DJVU_MAX_JPEG_PIXELS < 1 || DJVU_MAX_JPEG_PIXELS > 41943040
# error DJVU_MAX_JPEG_PIXELS must be in the range 1 to 41943040
#endif

#endif

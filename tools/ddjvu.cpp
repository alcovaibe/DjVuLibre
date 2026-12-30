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


/* Program ddjvu has been rewritten to use the ddjvuapi only.
 * This file should compile both as C and C++. 
 */

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <locale.h>
#include <fcntl.h>
#include <errno.h>

#ifdef UNIX
# include <sys/time.h>
# include <sys/types.h>
# include <unistd.h>
#endif
#if defined(_WIN32) || defined(__CYGWIN32__)
# include <io.h>
#endif
#if defined(_WIN32) && !defined(__CYGWIN32__)
# include <mbctype.h>
#endif

#include "libdjvu/ddjvuapi.h"
#include "libdjvu/miniexp.h"
#include "tiff2pdf.h"


#if HAVE_PUTC_UNLOCKED
# undef putc
# define putc putc_unlocked
#endif

/* Some day we'll redo i18n right. */
#ifndef i18n
# define i18n(x) (x)
# define I18N(x) (x)
#endif


unsigned long 
ticks(void)
{
#ifdef UNIX
  struct timeval tv;
  if (gettimeofday(&tv, NULL) >= 0)
    return (unsigned long)(((tv.tv_sec & 0xfffff)*1000)+(tv.tv_usec/1000));
#endif
  return 0;
}

ddjvu_context_t *ctx;
ddjvu_document_t *doc;

unsigned long timingdata[4];

double       flag_scale = -1;
int          flag_size = -1;
int          flag_aspect = -1;
int          flag_subsample = -1;
int          flag_segment = 0;
int          flag_verbose = 0;
char         flag_mode = 0;     /* 'c', 'k', 's', 'f','b' */
char         flag_format = 0;   /* '4','5','6','p','r','t', 'f' */
int          flag_quality = -1; /* 1-100 jpg, 900 zip, 901 lzw, 1000 raw */
int          flag_skipcorrupted = 0;
int          flag_eachpage = 0;
int          flag_pdftext = 0;
const char  *flag_pagespec = 0; 
ddjvu_rect_t info_size;
ddjvu_rect_t info_segment;
const char  *programname = 0;
const char  *inputfilename = 0;
const char  *outputfilename = 0;

size_t pagefilenamesz = 0;
char *pagefilename = 0;
#if HAVE_TIFF2PDF
char *tempfilename = 0;
int tiffd = -1;
#endif
#if HAVE_TIFF
TIFF *tiff = 0;
#endif
FILE *fout = 0;



/* Djvuapi events */

void
handle(int wait)
{
  const ddjvu_message_t *msg;
  if (!ctx)
    return;
  if (wait)
    msg = ddjvu_message_wait(ctx);
  while ((msg = ddjvu_message_peek(ctx)))
    {
      switch(msg->m_any.tag)
        {
        case DDJVU_ERROR:
          fprintf(stderr,"ddjvu: %s\n", msg->m_error.message);
          if (msg->m_error.filename)
            fprintf(stderr,"ddjvu: '%s:%d'\n", 
                    msg->m_error.filename, msg->m_error.lineno);
        default:
          break;
        }
      ddjvu_message_pop(ctx);
    }
}


void 
die(const char *fmt, ...)
{
  /* Handling messages might give a better error message */
  handle(FALSE);
  /* Print */
  va_list args;
  fprintf(stderr,"ddjvu: ");
  va_start(args, fmt);
  vfprintf(stderr, fmt, args);
  va_end(args);
  fprintf(stderr,"\n");
  /* Cleanup */
#if HAVE_TIFF2PDF
  if (tiffd >= 0)
    close(tiffd);
  if (tempfilename)
    remove(tempfilename);
#endif
  /* Terminates */
  exit(10);
}


#if HAVE_TIFF2PDF
/* Keep only the original page numbers and orientations while rendering.
   The PDF pass consumes one text tree at a time in TIFF directory order. */
typedef struct pdf_page_s {
  int number, width, height, rotation;
  struct pdf_page_s *next;
} pdf_page_t;

static pdf_page_t *pdf_head = 0, **pdf_tail = &pdf_head;

static void
pdf_record_page(ddjvu_page_t *page, int number)
{
  pdf_page_t *p = (pdf_page_t*)malloc(sizeof(pdf_page_t));
  if (!p)
    die(i18n("Out of memory."));
  p->number = number;
  p->width = ddjvu_page_get_width(page);
  p->height = ddjvu_page_get_height(page);
  p->rotation = ddjvu_page_get_rotation(page);
  p->next = 0;
  *pdf_tail = p;
  pdf_tail = &p->next;
}

/* Return a Unicode scalar and advance even on invalid legacy data. */
static unsigned int
pdf_scalar(const unsigned char **cursor, const unsigned char *end)
{
  unsigned int c = *(*cursor)++;
  if (c < 0x80)
    return c < 32 ? 32 : c;
  if (c < 0xc2 || c > 0xf4)
    return 0xfffd;
  int count = (c < 0xe0) ? 1 : (c < 0xf0) ? 2 : 3;
  static const unsigned int minimum[] = {0, 0x80, 0x800, 0x10000};
  const unsigned int lower = minimum[count];
  c &= 0x3f >> count;
  while (count--)
    {
      if (*cursor == end || (**cursor & 0xc0) != 0x80)
        return 0xfffd;
      c = (c << 6) | (*(*cursor)++ & 0x3f);
    }
  if (c < lower || (c >= 0xd800 && c <= 0xdfff) || c > 0x10ffff)
    return 0xfffd;
  return c;
}

static size_t
pdf_zone(FILE *file, miniexp_t zone, t2p_text_map *map)
{
  size_t written = 0;
  miniexp_t children = zone;
  for (int i = 0; i < 5; i++)
    children = miniexp_cdr(children);
  if (!miniexp_stringp(miniexp_car(children)))
    {
      for (; miniexp_consp(children); children = miniexp_cdr(children))
        written += pdf_zone(file, miniexp_car(children), map);
      return written;
    }

  const char *data = 0;
  size_t len = miniexp_to_lstr(miniexp_car(children), &data);
  if (!len)
    return 0;
  double left = miniexp_to_int(miniexp_nth(1, zone));
  double bottom = miniexp_to_int(miniexp_nth(2, zone));
  double width = miniexp_to_int(miniexp_nth(3, zone)) - left;
  double height = miniexp_to_int(miniexp_nth(4, zone)) - bottom;
  if (width <= 0 || height <= 0)
    return 0;

  const unsigned char *start = (const unsigned char*)data;
  const unsigned char *end = start + len;
  const unsigned char *p = start;
  size_t count = 0;
  while (p < end)
    {
      pdf_scalar(&p, end);
      count++;
    }
  /* A blank glyph advances half an em. The baseline sits 0.2 em above
     the bottom of the unrotated DjVu box. Send hex bytes only to PDF. */
  written += fprintf(file, "%.8f 0 0 %.4f %.4f %.4f Tm ",
                     2 * width / count, height, left, bottom + height * 0.2);
  int block = -1;
  p = start;
  while (p < end)
    {
      int c = t2p_text_code(map, pdf_scalar(&p, end));
      if (c < 0)
        die(i18n("Cannot allocate the PDF character map."));
      if ((c >> 8) != block)
        {
          if (block >= 0)
            written += fprintf(file, "> Tj ");
          block = c >> 8;
          written += fprintf(file, "/U%d 1 Tf <", block);
        }
      written += fprintf(file, "%02X", (unsigned int)c & 255);
    }
  written += fprintf(file, "> Tj\n");
  return written;
}

static size_t
pdf_write_text(FILE *file, double width, double height, t2p_text_map *map)
{
  pdf_page_t *page = pdf_head;
  miniexp_t root;
  size_t written = 0;
  if (!page)
    die(i18n("Missing PDF page metadata."));
  pdf_head = page->next;
  if (!pdf_head)
    pdf_tail = &pdf_head;
  while ((root = ddjvu_document_get_pagetext(doc, page->number-1, "word"))
         == miniexp_dummy)
    handle(TRUE);
  if (root && !miniexp_consp(root))
    die(i18n("Cannot read text for page %d."), page->number);
  if (root)
    {
      /* Both coordinate systems start at bottom left. PDF dimensions
         already reflect the initial counterclockwise DjVu rotation. */
      written += fprintf(file, "q %.10f 0 0 %.10f 0 0 cm\n",
                         width / page->width, height / page->height);
      switch (page->rotation)
        {
        case 1:
          written += fprintf(file, "0 1 -1 0 %d 0 cm\n", page->width);
          break;
        case 2:
          written += fprintf(file, "-1 0 0 -1 %d %d cm\n", page->width, page->height);
          break;
        case 3:
          written += fprintf(file, "0 -1 1 0 0 %d cm\n", page->height);
          break;
        }
      written += fprintf(file, "BT 3 Tr\n");
      written += pdf_zone(file, root, map);
      written += fprintf(file, "ET Q\n");
      ddjvu_miniexp_release(doc, root);
    }
  free(page);
  return written;
}
#endif

void
inform(ddjvu_page_t *page, int pageno)
{
  if (flag_verbose)
    {
      const char *desctype;
      char *description = ddjvu_page_get_long_description(page);
      ddjvu_page_type_t type = ddjvu_page_get_type(page);
      fprintf(stderr,i18n("\n-------- page %d -------\n"), pageno);
      if (type == DDJVU_PAGETYPE_BITONAL)
        desctype = i18n("This is a legal Bitonal DjVu image");
      else if (type == DDJVU_PAGETYPE_PHOTO)
        desctype = i18n("This is a legal Photo DjVu image");
      else if (type == DDJVU_PAGETYPE_COMPOUND)
        desctype = i18n("This is a legal Compound DjVu image");
      else
        desctype = i18n("This is a malformed DjVu image");
      fprintf(stderr,"%s.\n", desctype);
      if (description)
        fprintf(stderr,"%s\n", description);
      if (description)
        free(description);
      if (timingdata[0] != timingdata[1])
	fprintf(stderr,"Decoding time:  %5ld ms\n",
		timingdata[1] - timingdata[0] );
    }
}


#if HAVE_TIFF
static int
select_lossless_compression(char format, int quality)
{
# ifdef ZIP_SUPPORT
  // Use the standard Deflate tag for the private PDF intermediate.
  // Keep the historical tag in TIFF files requested by the caller.
  if (format == 'f' && TIFFFindCODEC(COMPRESSION_ADOBE_DEFLATE))
    return COMPRESSION_ADOBE_DEFLATE;
  if ((format == 'f' || quality == 900) && TIFFFindCODEC(COMPRESSION_DEFLATE))
    return COMPRESSION_DEFLATE;
# endif
# ifdef LZW_SUPPORT
  /* Some older libtiff versions advertise LZW but only support decoding. */
  if (quality == 901 && TIFFFindCODEC(COMPRESSION_LZW))
    return COMPRESSION_LZW;
# endif
# ifdef PACKBITS_SUPPORT
  if (TIFFFindCODEC(COMPRESSION_PACKBITS))
    return COMPRESSION_PACKBITS;
# endif
  return COMPRESSION_NONE;
}

/* PDF uses the same encoder for its temporary TIFF. The first available
   codec wins, except that raw output suppresses all compression. */
static int
select_tiff_compression(ddjvu_format_style_t style, char format, int quality)
{
  if (quality >= 1000)
    return COMPRESSION_NONE;
# ifdef CCITT_SUPPORT
  if (style == DDJVU_FORMAT_MSBTOLSB && TIFFFindCODEC(COMPRESSION_CCITT_T6))
    return COMPRESSION_CCITT_T6;
# endif
# ifdef JPEG_SUPPORT
  if (style != DDJVU_FORMAT_MSBTOLSB && quality > 0 && quality <= 100
      && TIFFFindCODEC(COMPRESSION_JPEG))
    return COMPRESSION_JPEG;
# endif
  return select_lossless_compression(format, quality);
}
#endif


static void
write_rle(const char *image, int rowsize, ddjvu_rect_t rrect)
{
  int i;
  const unsigned char *s = (const unsigned char *)image;
  if (flag_verbose)
    fprintf(stderr,i18n("Producing RLE file.\n"));
  fprintf(fout,"R4\n%d %d\n", rrect.w, rrect.h);
  for (i=0; i<(int)rrect.h; i++,s+=rowsize)
    {
      int j = 0;
      int c = 0xff;
      while (j < (int)rrect.w)
        {
          int l = j;
          while ((j<(int)rrect.w) && ((s[j]^c)<128))
            j += 1;
          c = c ^ 0xff;
          l = j - l;
          while (l > 0x3fff) {
            putc( 0xff, fout);
            putc( 0xff, fout);
            putc( 0x00, fout);
            l -= 0x3fff;
          }
          if (l > 0xbf) {
            putc( (l >> 8) + 0xc0, fout);
            putc( (l & 0xff), fout);
          } else {
            putc( l, fout);
          }
        }
    }
  if (ferror(fout))
    die(i18n("writing rle file: %s"), strerror(errno));
}


#if HAVE_TIFF
static void
report_tiff_compression(int compression)
{
  if (compression == COMPRESSION_NONE)
    fprintf(stderr,i18n("Producing uncompressed TIFF file.\n"));
# ifdef CCITT_SUPPORT
  else if (compression == COMPRESSION_CCITT_T6)
    fprintf(stderr,i18n("Producing TIFF/G4 file.\n"));
# endif
# ifdef JPEG_SUPPORT
  else if (compression == COMPRESSION_JPEG)
    fprintf(stderr,i18n("Producing TIFF/JPEG file.\n"));
# endif
# ifdef ZIP_SUPPORT
  else if (compression == COMPRESSION_DEFLATE || compression == COMPRESSION_ADOBE_DEFLATE)
    fprintf(stderr,i18n("Producing TIFF/DEFLATE file.\n"));
# endif
# ifdef PACKBITS_SUPPORT
  else if (compression == COMPRESSION_PACKBITS)
    fprintf(stderr,i18n("Producing TIFF/PACKBITS file.\n"));
# endif
  else
    fprintf(stderr,i18n("Producing TIFF file.\n"));
}

static void
write_tiff(char *image, int rowsize, ddjvu_rect_t rrect,
           ddjvu_format_style_t style, int compression, float xres, float yres)
{
  int i;
  char *s = image;
  TIFFSetField(tiff, TIFFTAG_IMAGEWIDTH, (uint32_t)rrect.w);
  TIFFSetField(tiff, TIFFTAG_IMAGELENGTH, (uint32_t)rrect.h);
  TIFFSetField(tiff, TIFFTAG_XRESOLUTION, xres);
  TIFFSetField(tiff, TIFFTAG_YRESOLUTION, yres);
  TIFFSetField(tiff, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
  TIFFSetField(tiff, TIFFTAG_ORIENTATION, ORIENTATION_TOPLEFT);
# ifdef CCITT_SUPPORT
  if (compression != COMPRESSION_CCITT_T6)
# endif
# ifdef JPEG_SUPPORT
    if (compression != COMPRESSION_JPEG)
# endif
# ifdef ZIP_SUPPORT
      if (compression != COMPRESSION_DEFLATE && compression != COMPRESSION_ADOBE_DEFLATE)
# endif
        TIFFSetField(tiff, TIFFTAG_ROWSPERSTRIP, (uint32_t)64);
  if (style == DDJVU_FORMAT_MSBTOLSB) {
    TIFFSetField(tiff, TIFFTAG_BITSPERSAMPLE, (uint16_t)1);
    TIFFSetField(tiff, TIFFTAG_SAMPLESPERPIXEL, (uint16_t)1);
    TIFFSetField(tiff, TIFFTAG_FILLORDER, FILLORDER_MSB2LSB);
    TIFFSetField(tiff, TIFFTAG_COMPRESSION, compression);
    TIFFSetField(tiff, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_MINISWHITE);
  } else {
    TIFFSetField(tiff, TIFFTAG_BITSPERSAMPLE, (uint16_t)8);
    if (style == DDJVU_FORMAT_GREY8) {
      TIFFSetField(tiff, TIFFTAG_SAMPLESPERPIXEL, (uint16_t)1);
      TIFFSetField(tiff, TIFFTAG_COMPRESSION, compression);
      TIFFSetField(tiff, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_MINISBLACK);
    } else {
      TIFFSetField(tiff, TIFFTAG_SAMPLESPERPIXEL, (uint16_t)3);
      TIFFSetField(tiff, TIFFTAG_COMPRESSION, compression);
# ifdef JPEG_SUPPORT
      if (compression == COMPRESSION_JPEG) {
        TIFFSetField(tiff, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_YCBCR);
        TIFFSetField(tiff, TIFFTAG_JPEGCOLORMODE, JPEGCOLORMODE_RGB);
        TIFFSetField(tiff, TIFFTAG_JPEGQUALITY, flag_quality);
      } else
# endif
        TIFFSetField(tiff, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_RGB);
    }
  }
  if (flag_verbose)
    report_tiff_compression(compression);
  if (rowsize != TIFFScanlineSize(tiff))
    die("internal error (%d!=%d)", rowsize, (int)TIFFScanlineSize(tiff));
  for (i=0; i<(int)rrect.h; i++,s+=rowsize)
    TIFFWriteScanline(tiff, s, i, 0);
}
#endif


static ddjvu_rect_t
page_rect(int iw, int ih, int dpi)
{
  ddjvu_rect_t prect;
  /* Process size specification */
  prect.x = 0;
  prect.y = 0;
  if (flag_size > 0)
    {
      prect.w = info_size.w;
      prect.h = info_size.h;
    }
  else if (flag_subsample > 0)
    {
      prect.w = (iw + flag_subsample - 1) / flag_subsample;
      prect.h = (ih + flag_subsample - 1) / flag_subsample;
    }
  else if (flag_scale > 0)
    {
      prect.w = (unsigned int) (iw * flag_scale) / dpi;
      prect.h = (unsigned int) (ih * flag_scale) / dpi;
    }
  else if (flag_format)
    {
      prect.w = iw;
      prect.h = ih;
    }
  else
    {
      prect.w = (iw * 100) / dpi;
      prect.h = (ih * 100) / dpi;
    }
  /* Process aspect ratio */
  if (flag_aspect <= 0 && iw>0 && ih>0)
    {
      double dw = (double)iw / prect.w;
      double dh = (double)ih / prect.h;
      if (dw > dh)
        prect.h = (int)(ih / dw);
      else
        prect.w = (int)(iw / dh);
    }
  return prect;
}

static ddjvu_rect_t
segment_rect(ddjvu_rect_t prect)
{
  ddjvu_rect_t rrect;
  /* Process segment specification */
  rrect = prect;
  if (flag_segment > 0)
    {
      rrect = info_segment;
      if (rrect.x < 0)
        rrect.x = prect.w - rrect.w + rrect.x;
      if (rrect.y < 0)
        rrect.y = prect.h - rrect.h + rrect.y;
    }
  return rrect;
}

static ddjvu_render_mode_t
render_mode(void)
{
  switch (flag_mode)
    {
    case 'f': return DDJVU_RENDER_FOREGROUND;
    case 'b': return DDJVU_RENDER_BACKGROUND;
    case 'c': return DDJVU_RENDER_COLOR;
    case 'k': return DDJVU_RENDER_BLACK;
    case 's': return DDJVU_RENDER_MASKONLY;
    default:
      return flag_format == 'r' || flag_format == '4'
             ? DDJVU_RENDER_BLACK : DDJVU_RENDER_COLOR;
    }
}

static ddjvu_format_style_t
pixel_style(ddjvu_render_mode_t mode, ddjvu_page_type_t type, int full_size)
{
  switch (flag_format)
    {
    case '4': return DDJVU_FORMAT_MSBTOLSB;
    case 'r':
    case '5': return DDJVU_FORMAT_GREY8;
    case '6': return DDJVU_FORMAT_RGB24;
    default:
      if (mode == DDJVU_RENDER_BLACK || mode == DDJVU_RENDER_MASKONLY ||
          (mode == DDJVU_RENDER_COLOR && type == DDJVU_PAGETYPE_BITONAL))
        return full_size ? DDJVU_FORMAT_MSBTOLSB : DDJVU_FORMAT_GREY8;
      return DDJVU_FORMAT_RGB24;
    }
}

static void
write_pnm(char *image, int rowsize, ddjvu_rect_t rrect, ddjvu_format_style_t style)
{
  int i;
  char *s = image;
  if (style == DDJVU_FORMAT_MSBTOLSB) {
    if (flag_verbose)
      fprintf(stderr,i18n("Producing PBM file.\n"));
    fprintf(fout,"P4\n%d %d\n", rrect.w, rrect.h);
  } else if (style == DDJVU_FORMAT_GREY8) {
    if (flag_verbose)
      fprintf(stderr,i18n("Producing PGM file.\n"));
    fprintf(fout,"P5\n%d %d\n255\n", rrect.w, rrect.h);
  } else {
    if (flag_verbose)
      fprintf(stderr,i18n("Producing PPM file.\n"));
    fprintf(fout,"P6\n%d %d\n255\n", rrect.w, rrect.h);
  }
  for (i=0; i<(int)rrect.h; i++,s+=rowsize)
    if (fwrite(s, 1, rowsize, fout) < (size_t)rowsize)
      die(i18n("writing pnm file: %s"), strerror(errno));
}

static int
row_size(ddjvu_format_style_t style, unsigned int width)
{
  if (style == DDJVU_FORMAT_MSBTOLSB)
    return (width + 7) / 8;
  if (style == DDJVU_FORMAT_GREY8)
    return width;
  return width * 3;
}

static char *
allocate_image(int rowsize, unsigned int height, int pageno)
{
  char *image;
  size_t bufsize = (size_t)rowsize * height;
  if (bufsize / rowsize != height)
    die(i18n("Integer overflow when allocating image buffer for page %d"), pageno);
  if (! (image = (char*)malloc(bufsize)))
    die(i18n("Cannot allocate image buffer for page %d"), pageno);
  return image;
}

void
render(ddjvu_page_t *page, int pageno)
{
  int iw = ddjvu_page_get_width(page);
  int ih = ddjvu_page_get_height(page);
  int dpi = ddjvu_page_get_resolution(page);
  ddjvu_page_type_t type = ddjvu_page_get_type(page);
  ddjvu_rect_t prect = page_rect(iw, ih, dpi);
  ddjvu_rect_t rrect = segment_rect(prect);
  ddjvu_render_mode_t mode = render_mode();
  int full_size = (int)prect.w == iw && (int)prect.h == ih;
  ddjvu_format_style_t style = pixel_style(mode, type, full_size);
  int rowsize = row_size(style, rrect.w);
  char white = style == DDJVU_FORMAT_MSBTOLSB ? 0 : (char)0xff;
  char *image;
  ddjvu_format_t *fmt;
#if HAVE_TIFF
  int compression = COMPRESSION_NONE;
  if (flag_format == 'f' || flag_format == 't')
    compression = select_tiff_compression(style, flag_format, flag_quality);
#endif
  if (! (fmt = ddjvu_format_create(style, 0, 0)))
    die(i18n("Cannot determine pixel style for page %d"), pageno);
  ddjvu_format_set_row_order(fmt, 1);
  /* Allocate buffer */
  image = allocate_image(rowsize, rrect.h, pageno);

  /* Render */
  timingdata[2] = ticks();
  if (! ddjvu_page_render(page, mode, &prect, &rrect, fmt, rowsize, image))
    memset(image, white, rowsize * rrect.h);
  timingdata[3] = ticks();
  if (flag_verbose)
    if (timingdata[2] != timingdata[3])
      fprintf(stderr,"Rendering time: %5ld ms\n",
	      timingdata[3] - timingdata[2] );

  switch (flag_format)
    {
    default:
      write_pnm(image, rowsize, rrect, style);
      break;
    case 'r':
      write_rle(image, rowsize, rrect);
      break;
      /* -------------- TIFF or PDF output */
    case 't':
    case 'f':
#if HAVE_TIFF
      write_tiff(image, rowsize, rrect, style, compression,
                 (float)((dpi*prect.w+iw/2)/iw),
                 (float)((dpi*prect.h+ih/2)/ih));
#else
      die(i18n("TIFF output is not compiled"));
#endif
      break;
    }

  /* Free */
  ddjvu_format_release(fmt);
  free(image);
}



static const char *
output_path(int pageno)
{
  if (!flag_eachpage || pageno <= 0)
    return outputfilename;
#if HAVE_SNPRINTF
  snprintf(pagefilename, pagefilenamesz, outputfilename, pageno);
#else
  sprintf(pagefilename, outputfilename, pageno);
#endif
  return pagefilename;
}

static void
open_tiff(const char *filename)
{
#if HAVE_TIFF
  if (tiff)
    {
      if (! TIFFWriteDirectory(tiff))
        die(i18n("Problem writing TIFF directory."));
    }
  else
    {
      if (! strcmp(filename,"-"))
        die(i18n("TIFF output requires a valid output file name."));
      if (! (tiff = TIFFOpen(filename, "w")))
        die(i18n("Cannot open output tiff file '%s'."), filename);
    }
#else
  die(i18n("TIFF output is not compiled"));
#endif
}

static void
open_pdf(const char *filename)
{
#if HAVE_TIFF2PDF
  if (tiff)
    {
      if (! TIFFWriteDirectory(tiff))
        die(i18n("Problem writing directory in temporary TIFF file."));
    }
  else
    {
      if (! strcmp(filename,"-"))
        die(i18n("PDF output requires a valid output file name."));
      if (! (tempfilename = (char*)malloc(strlen(outputfilename) + 8)))
        die(i18n("Out of memory."));
      strcpy(tempfilename, outputfilename);
      strcat(tempfilename, ".XXXXXX");
      tiff = 0;
# ifdef _WIN32
      if (_mktemp(tempfilename))
        tiff = TIFFOpen(tempfilename,"w");
# elif HAVE_MKSTEMP
      if ((tiffd = mkstemp(tempfilename)) >= 0)
        tiff = TIFFFdOpen(tiffd, tempfilename, "w");
# else
      if (mktemp(tempfilename))
        if ((tiffd = open(tempfilename, O_RDWR|O_CREAT)) >= 0)
          tiff = TIFFFdOpen(tiffd, tempfilename, "w");
# endif
      if (! tiff)
        die(i18n("Cannot create temporary TIFF file '%s'."), tempfilename);
    }
#else
  die(i18n("PDF output is not compiled"));
#endif
}

void
openfile(int pageno)
{
  const char *filename = output_path(pageno);
  if (flag_format == 't')
    open_tiff(filename);
  else if (flag_format == 'f')
    open_pdf(filename);
  else if (! fout) /* file output */
    {
      if (! strcmp(filename,"-")) {
        fout = stdout;
#if defined(__CYGWIN32__)
        setmode(fileno(fout), O_BINARY);
#elif defined(_WIN32)
        _setmode(_fileno(fout), _O_BINARY);
#endif
      } else if (! (fout = fopen(filename, "wb")))
        die(i18n("Cannot open output file '%s'."), filename);
    }
}

#if HAVE_TIFF2PDF
static void
finish_pdf(const char *filename)
{
  const char *args[3];
  if (! TIFFFlush(tiff))
    die(i18n("Error while flushing TIFF file."));
  if (flag_verbose)
    fprintf(stderr,i18n("Converting temporary TIFF to PDF.\n"));
#ifndef _WIN32
  if (tiffd >= 0)
    {
      int fd = dup(tiffd);
      TIFFClose(tiff);
      close(tiffd);
      tiffd = fd;
      lseek(tiffd, 0, SEEK_SET);
      if (! (tiff = TIFFFdOpen(tiffd, tempfilename, "r")))
        die(i18n("Cannot reopen temporary TIFF file '%s'."), tempfilename);
    }
  else
#endif
    {
      TIFFClose(tiff);
      if (!(tiff = TIFFOpen(tempfilename, "r")))
        die(i18n("Cannot reopen temporary TIFF file '%s'."), tempfilename);
    }
  // Convert
  if (! (fout = fopen(filename, "wb")))
    die(i18n("Cannot open output file '%s'."), filename);
  args[0] = programname;
  args[1] = "-o";
  args[2] = filename;
  if (tiff2pdf(tiff, fout, 3, args, flag_pdftext ? pdf_write_text : 0)
      != EXIT_SUCCESS || pdf_head)
    die(i18n("Error occurred while creating PDF file."));
  TIFFClose(tiff);
  tiff = 0;
#ifndef _WIN32
  close(tiffd);
  tiffd = -1;
#endif
  remove(tempfilename);
  free(tempfilename);
  tempfilename = 0;
}
#endif

void
closefile(int pageno)
{
  /* Do not close when generating a single file */
  if (pageno > 0 && !flag_eachpage)
    return;
#if HAVE_TIFF2PDF
  if (tiff && tempfilename)
    finish_pdf(output_path(pageno));
#endif
  /* Close tiff */
#if HAVE_TIFF
  if (tiff)
    {
      if (! TIFFFlush(tiff))
        die(i18n("Error while flushing tiff file."));
      TIFFClose(tiff);
      tiff = 0;
    }
#endif
  /* Close fout */
  if (fout)
    {
      if (fflush(fout) < 0)
        die(i18n("Error while flushing output file: %s"), strerror(errno));
      fclose(fout);
      fout = 0;
    }
}


void
dopage(int pageno)
{
  ddjvu_page_t *page;
  /* Decode page */
  timingdata[0] = ticks();
  if (! (page = ddjvu_page_create_by_pageno(doc, pageno-1)))
    die(i18n("Cannot access page %d."), pageno);
  while (! ddjvu_page_decoding_done(page))
    handle(TRUE);
  if (ddjvu_page_decoding_error(page))
    {
      handle(FALSE);
      fprintf(stderr,"ddjvu: ");
      fprintf(stderr,i18n("Cannot decode page %d."), pageno);
      fprintf(stderr,"\n");
      if (flag_skipcorrupted)
        return;
      else
        exit(10);
    }
  timingdata[1] = ticks();
  /* Render */
  openfile(pageno);
  inform(page, pageno);
  render(page, pageno);
#if HAVE_TIFF2PDF
  if (flag_pdftext)
    pdf_record_page(page, pageno);
#endif
  ddjvu_page_release(page);
  closefile(pageno);
}



static void
visit_range(int start_page, int end_page, int max_page, void (*dopage)(int))
{
  int pageno;
  if (end_page <= 0)
    end_page = 1;
  if (start_page <= 0)
    start_page = 1;
  if (end_page > max_page)
    end_page = max_page;
  if (start_page > max_page)
    start_page = max_page;
  if (start_page <= end_page)
    for(pageno=start_page; pageno<=end_page; pageno++)
      (*dopage)(pageno);
  else
    for(pageno=start_page; pageno>=end_page; pageno--)
      (*dopage)(pageno);
}

static int
read_page_number(char **cursor, int max_page, int *number)
{
  char *p = *cursor;
  if (*p >= '0' && *p <= '9')
    *number = strtol(p, cursor, 10);
  else if (*p == '$')
    {
      *number = max_page;
      *cursor = p + 1;
    }
  else
    return 0;
  return 1;
}

void
parse_pagespec(const char *s, int max_page, void (*dopage)(int))
{
  static const char *err = 
    I18N("invalid page specification: %s");
  int spec = 0;
  int both = 1;
  int start_page = 1;
  int end_page = max_page;
  char *p = (char*)s;
  while (*p)
    {
      spec = 0;
      while (*p==' ')
        p += 1;
      if (! *p)
        break;
      spec = read_page_number(&p, max_page, &end_page);
      if (!spec)
        end_page = both ? 1 : max_page;
      while (*p==' ')
        p += 1;
      if (both) {
        start_page = end_page;
        if (*p == '-') {
          p += 1;
          both = 0;
          continue;
        }
      }
      both = 1;
      if (*p && *p != ',')
        die(i18n(err), s);
      if (*p == ',')
        p += 1;
      if (! spec)
        die(i18n(err), s);
      visit_range(start_page, end_page, max_page, dopage);
    }
  if (! spec)
    die(i18n(err), s);
}



void
parse_geometry(const char *s, ddjvu_rect_t *r)
{
  static const char *fmt = 
    I18N("syntax error in geometry specification: %s");
  char *curptr = (char*) s;
  char *endptr;

  r->w = strtol(curptr, &endptr, 10);
  if (endptr<=curptr || r->w<=0 || *endptr!='x')
    die(i18n(fmt), s);
  curptr = endptr+1;
  r->h = strtol(curptr, &endptr, 10);
  if (endptr<=curptr || r->h<=0)
    die(i18n(fmt), s);
  curptr = endptr;
  r->x = 0;
  r->y = 0;
  if (curptr[0])
    {
      if (curptr[0]=='+')
        curptr++;
      else if (curptr[0]!='-')
        die(i18n(fmt), s);
      r->x = strtol(curptr, &endptr, 10);
      curptr = endptr;
      if (curptr[0])
        {
          if (curptr[0]=='+')
            curptr++;
          else if (curptr[0]!='-')
            die(i18n(fmt), s);
          r->y = strtol(curptr, &endptr, 10);
          if (endptr[0])
            die(i18n(fmt), s);
        }
    }
}



void
usage()
{
#ifdef DJVULIBRE_VERSION
  fprintf(stderr, "DDJVU --- DjVuLibre-" DJVULIBRE_VERSION "\n");
#endif
  fprintf(stderr, "%s",
    i18n("DjVu decompression utility\n\n"
         "Usage: ddjvu [options] [<djvufile> [<outputfile>]]\n\n"
         "Options:\n"
         "  -verbose          Print various informational messages.\n"
         "  -format=FMT       Select output format: pbm,pgm,ppm,pnm,rle,tiff,pdf.\n"
         "  -scale=N          Select display scale.\n"
         "  -size=WxH         Select size of rendered image.\n"
         "  -subsample=N      Select direct subsampling factor.\n"
         "  -aspect=no        Authorize aspect ratio changes\n"
         "  -segment=WxH+X+Y  Select which segment of the rendered image\n"
         "  -mode=black       Render a meaningful bitonal image.\n"
         "  -mode=mask        Only render the mask layer.\n"
         "  -mode=foreground  Only render the foreground layer.\n"
         "  -mode=background  Only render the background layer.\n"
         "  -page=PAGESPEC    Select page(s) to be decoded.\n"
         "  -skip             Skip corrupted pages instead of aborting.\n"
         "  -eachpage         Produce one file per page (using %d in outputfile).\n"
         "  -pdftext          Copy existing hidden text into full PDF pages.\n"
         "  -quality=QUALITY  Specify jpeg quality for lossy tiff output.\n"
         "\n"
         "If <outputfile> is a single dash or omitted, the decompressed image\n"
         "is sent to the standard output.  If <djvufile> is a single dash or\n"
         "omitted, the djvu file is read from the standard input.\n\n" ));
  exit(1);
}



static const char *errarg = I18N("option '-%s' needs no argument.");
static const char *errnoarg = I18N("option '-%s' needs an argument.");
static const char *errbadarg = I18N("valid arguments for option '-%s' %s.");
static const char *errdupl = I18N("option '%s' specified multiple times.");
static const char *errconfl = I18N("option '%s' conflicts with another option.");

typedef struct {
  const char *name;
  char code;
} option_value_t;

static const option_value_t formats[] = {
  {"pbm", '4'}, {"pgm", '5'}, {"ppm", '6'}, {"pnm", 'p'},
  {"rle", 'r'}, {"tiff", 't'}, {"tif", 't'}, {"pdf", 'f'}, {0, 0}
};

static const option_value_t modes[] = {
  {"color", 'c'}, {"black", 'k'}, {"mask", 's'}, {"stencil", 's'},
  {"foreground", 'f'}, {"fg", 'f'}, {"background", 'b'}, {"bg", 'b'}, {0, 0}
};

static char
parse_value(const char *opt, const char *arg, const option_value_t *values,
            const char *choices)
{
  for (; values->name; ++values)
    if (!strcmp(arg, values->name))
      return values->code;
  die(i18n(errbadarg), opt, choices);
  return 0;
}

static int
parse_switch(const char *opt, const char *arg)
{
  static const struct {
    const char *name;
    int *flag;
  } switches[] = {
    {"v", &flag_verbose}, {"verbose", &flag_verbose}, {"pdftext", &flag_pdftext},
    {"skip", &flag_skipcorrupted}, {"eachpage", &flag_eachpage}, {0, 0}
  };
  int i;
  for (i = 0; switches[i].name; ++i)
    if (!strcmp(opt, switches[i].name))
      {
        if (arg)
          die(i18n(errarg), opt);
        *switches[i].flag = 1;
        return 1;
      }
  return 0;
}

static void
parse_aspect(const char *opt, const char *arg)
{
  if (flag_aspect >= 0)
    die(i18n(errdupl), opt);
  if (!arg || !strcmp(arg, "no"))
    flag_aspect = 1;
  else if (!strcmp(arg, "yes"))
    flag_aspect = 0;
  else
    die(i18n(errbadarg), opt, i18n("are 'yes' or 'no'"));
}

static void
parse_quality(const char *opt, const char *arg)
{
  char *end;
  if (flag_quality >= 0)
    die(i18n(errdupl), opt);
  if (!arg)
    flag_quality = 100;
  else if (!strcmp(arg, "deflate") || !strcmp(arg, "zip"))
    flag_quality = 900;
  else if (!strcmp(arg, "lzw"))
    flag_quality = 901;
  else if (!strcmp(arg, "uncompressed") || !strcmp(arg, "raw"))
    flag_quality = 1000;
  else
    {
      flag_quality = strtol(arg, &end, 10);
      if (*end || flag_quality < 25 || flag_quality > 150)
        die(i18n(errbadarg), opt, i18n("an integer between 25 and 150"));
    }
}

static void
parse_dimensions(const char *opt, const char *arg, const char *original)
{
  char *end;
  if (flag_subsample >= 0 || flag_scale >= 0 || flag_size >= 0)
    die(i18n(errconfl), original);
  if (!strcmp(opt, "scale"))
    {
      flag_scale = strtol(arg, &end, 10);
      if (*end == '%')
        end++;
      if (*end || flag_scale < 1 || flag_scale > 999)
        die(i18n(errbadarg), opt, i18n("range from 1% to 999%"));
    }
  else if (!strcmp(opt, "size"))
    {
      parse_geometry(arg, &info_size);
      if (info_size.x || info_size.y)
        die(i18n(errbadarg), opt, i18n("have the form <width>x<height>"));
      flag_size = 1;
    }
  else
    {
      flag_subsample = strtol(arg, &end, 10);
      if (*end || flag_subsample < 1)
        die(i18n(errbadarg), opt, i18n("are positive integers"));
    }
}

static void
parse_selection(const char *opt, const char *arg, const char *original)
{
  if (!arg)
    die(i18n(errnoarg), opt);
  if (!strcmp(opt, "segment"))
    {
      if (flag_segment)
        die(i18n(errdupl), opt);
      parse_geometry(arg, &info_segment);
      flag_segment = 1;
    }
  else if (!strcmp(opt, "format"))
    {
      if (flag_format)
        die(i18n(errdupl), opt);
      flag_format = parse_value(opt, arg, formats, i18n("are: pbm,pgm,ppm,pnm,rle,tiff,pdf"));
    }
  else if (!strcmp(opt, "mode"))
    {
      if (flag_mode)
        die(i18n(errdupl), opt);
      flag_mode = parse_value(opt, arg, modes, i18n("are: color,black,mask,fg,bg"));
    }
  else if (!strcmp(opt, "page") || !strcmp(opt, "pages"))
    {
      if (flag_pagespec)
        die(i18n(errdupl), opt);
      flag_pagespec = arg;
    }
  else
    parse_dimensions(opt, arg, original);
}

/* Only these four spellings accept a separate numeric argument. */
static int
accepts_numeric_argument(const char *opt)
{
  return !strcmp(opt, "segment") || !strcmp(opt, "scale") ||
         !strcmp(opt, "size") || !strcmp(opt, "page");
}

static void
apply_option(const char *opt, const char *arg, const char *original)
{
  if (parse_switch(opt, arg))
    return;
  if (!strcmp(opt, "aspect"))
    parse_aspect(opt, arg);
  else if (!strcmp(opt, "quality") || !strcmp(opt, "jpeg"))
    parse_quality(opt, arg);
  else if (accepts_numeric_argument(opt) || !strcmp(opt, "subsample") ||
           !strcmp(opt, "format") || !strcmp(opt, "mode") || !strcmp(opt, "pages"))
    parse_selection(opt, arg, original);
  else if (!strcmp(opt, "help"))
    usage();
  else
    die(i18n("Invalid option '%s'. Try 'ddjvu --help'."), original);
}

static int
is_subsample_alias(const char *opt)
{
  char *end;
  return strtol(opt, &end, 10) && !*end;
}

int
parse_option(int argc, char **argv, int i)
{
  char buf[32];
  const char *original = argv[i];
  const char *opt = original;
  const char *arg = strchr(opt, '=');
  if (*opt == '-')
    ++opt;
  if (*opt == '-')
    ++opt;
  if (arg)
    {
      size_t len = arg - opt;
      if (len >= sizeof(buf))
        len = sizeof(buf) - 1;
      memcpy(buf, opt, len);
      buf[len] = 0;
      opt = buf;
      ++arg;
    }

  /* Preserve the legacy short forms and the original token for diagnostics. */
  if (!strcmp(opt, "black") || !strcmp(opt, "foreground") || !strcmp(opt, "background"))
    apply_option("mode", opt, original);
  else if (!strcmp(opt, "rle"))
    apply_option("format", opt, original);
  else if (is_subsample_alias(opt))
    apply_option("subsample", opt, original);
  else
    {
      if (!arg && accepts_numeric_argument(opt) && i < argc - 1 &&
          argv[i+1][0] >= '0' && argv[i+1][0] <= '9')
        arg = argv[++i];
      apply_option(opt, arg, original);
    }
  return i;
}


int
check_eachpage(const char *s)
{
  const char *p = s;
  int hasd = 0;
  int size = 0;
  char c;
  while ((c = *s++))
    if (c == '%')
      {
        c = *s++;
        if (c == '%')
          continue;
        if (hasd)
          return 0;
        if (c == '-' || c == '+' || c == ' ')
          c = *s++;
        while (c >= '0' && c <= '9')
          {
            size = 10 * size + c - '0';
            c = *s++;
          }
        if (c != 'd')
          return 0;
        hasd = 1;
      }
  if (size == 0)
    size = 30;
  if (hasd == 1 && size>0 && size<1000)
    return size + s - p;
  return 0;
}


static void
parse_arguments(int argc, char **argv)
{
  int i;
  /* Parse options */
  for (i=1; i<argc; i++)
    {
      char *s = argv[i];
      if (s[0] == '-' && s[1] != 0)
        i = parse_option(argc, argv, i);
      else if (!inputfilename)
        inputfilename = s;
      else if (! outputfilename)
        outputfilename = s;
      else
        usage();
    }
}

static void
set_defaults(void)
{
  /* Do not embed text from outside a selected crop. */
  if (flag_pdftext && (flag_format != 'f' || flag_segment))
    die(i18n("Option -pdftext requires -format=pdf without -segment."));

  /* Defaults */
  if (! inputfilename)
    inputfilename = "-";
  if (! outputfilename)
    outputfilename = "-";
  if (! flag_pagespec)
    flag_pagespec = (flag_format) ? "1-$" : "1";
  if (flag_eachpage)
    {
      pagefilenamesz = check_eachpage(outputfilename);
      if (! pagefilenamesz)
        die(i18n("Flag -eachpage demands a '%%d' specification in the output file name."));
      pagefilename = (char*)malloc(pagefilenamesz);
      if (! pagefilename)
        die(i18n("Out of memory"));
    }
}

int
main(int argc, char **argv)
{
  int i;
#if defined(_WIN32) && !defined(__CYGWIN32__)
  _setmbcp(_MB_CP_OEM);
#endif
  parse_arguments(argc, argv);
  set_defaults();

  /* Create context and document */
  programname = argv[0];
  if (! (ctx = ddjvu_context_create(programname)))
    die(i18n("Cannot create djvu context."));
  if (! (doc = ddjvu_document_create_by_filename(ctx, inputfilename, TRUE)))
    die(i18n("Cannot open djvu document '%s'."), inputfilename);
  while (! ddjvu_document_decoding_done(doc))
    handle(TRUE);
  if (ddjvu_document_decoding_error(doc))
    die(i18n("Cannot decode document."));
  
  /* Process all pages */
  i = ddjvu_document_get_pagenum(doc);
  parse_pagespec(flag_pagespec, i, dopage);

  /* Close output file */
  closefile(0);

  /* Release */
  if (doc)
    ddjvu_document_release(doc);
  if (ctx)
    ddjvu_context_release(ctx);
  return 0;
}

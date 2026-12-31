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

#include "DjVuImage.h"
#include "UnicodeByteStream.h"
#include "GScaler.h"
#include "DjVuDocument.h"
#include "DjVuPalette.h"
#include "GContainer.h"
#include "GSmartPointer.h"
#include "JB2Image.h"
#include "IW44Image.h"
#include "DataPool.h"
#include "ByteStream.h"
#include "GMapAreas.h"
#include "DjVuText.h"
#include "IFFByteStream.h"
#include "BSByteStream.h"
#include "debug.h"
#include <stdarg.h>


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif



//// DJVUIMAGE: CONSTRUCTION

DjVuImage::DjVuImage(void) 
: rotate_count(-1),relayout_sent(false)
{
}

void
DjVuImage::connect(const GP<DjVuFile> & xfile)
{
   file=xfile;
   DjVuPort::get_portcaster()->add_route(file, this);
}




//// DJVUIMAGE: DATA COLLECTORS

// Look up a decoded layer in file order, before visiting included files.
template<class T>
static GP<T>
find_layer(const GP<DjVuFile> &file, GP<T> DjVuFile::*layer)
{
  GP<T> value = (*file).*layer;
  if (value)
    return value;
  GPList<DjVuFile> includes = file->get_included_files();
  for (GPosition pos=includes; pos; ++pos)
    {
      value = find_layer(includes[pos], layer);
      if (value)
        return value;
    }
  return 0;
}

GP<DjVuInfo>
DjVuImage::get_info(const GP<DjVuFile> &file) const
{
  GP<DjVuInfo> info = find_layer(file, &DjVuFile::info);
  if (info && rotate_count<0)
    const_cast<DjVuImage *>(this)->init_rotate(*info);
  return info;
}

GP<IW44Image>
DjVuImage::get_bg44(const GP<DjVuFile> &file) const
{
  return find_layer(file, &DjVuFile::bg44);
}

GP<GPixmap>
DjVuImage::get_bgpm(const GP<DjVuFile> &file) const
{
  return find_layer(file, &DjVuFile::bgpm);
}

GP<JB2Image>
DjVuImage::get_fgjb(const GP<DjVuFile> &file) const
{
  return find_layer(file, &DjVuFile::fgjb);
}

GP<GPixmap>
DjVuImage::get_fgpm(const GP<DjVuFile> &file) const
{
  return find_layer(file, &DjVuFile::fgpm);
}

GP<DjVuPalette>
DjVuImage::get_fgbc(const GP<DjVuFile> &file) const
{
  return find_layer(file, &DjVuFile::fgbc);
}

GP<DjVuInfo>   
DjVuImage::get_info() const
{
   if (file)
   {
     return get_info(file);
   }else
   {
     return 0;
   }
}

// These readers all append to a stream. The image API returns a rewound
// stream, or a null pointer when the requested layer is absent.
static GP<ByteStream>
read_page_layer(const GP<DjVuFile> &file, void (DjVuFile::*read)(ByteStream &))
{
  GP<ByteStream> out = ByteStream::create();
  if (file)
    ((*file).*read)(*out);
  out->seek(0);
  if (!out->size())
    return 0;
  return out;
}

GP<ByteStream>
DjVuImage::get_anno() const
{
  return read_page_layer(file, &DjVuFile::merge_anno);
}

GP<ByteStream>
DjVuImage::get_text() const
{
  return read_page_layer(file, &DjVuFile::get_text);
}

GP<ByteStream>
DjVuImage::get_meta() const
{
  return read_page_layer(file, &DjVuFile::get_meta);
}

GP<IW44Image>   
DjVuImage::get_bg44() const
{
   if (file)
     return get_bg44(file);
   else
     return 0;
}

GP<GPixmap>   
DjVuImage::get_bgpm() const
{
   if (file)
     return get_bgpm(file);
   else
     return 0;
}

GP<JB2Image>   
DjVuImage::get_fgjb() const
{
   if (file)
     return get_fgjb(file);
   else
     return 0;
}

GP<GPixmap>    
DjVuImage::get_fgpm() const
{
   if (file)
     return get_fgpm(file);
   else
     return 0;
}

GP<DjVuPalette>    
DjVuImage::get_fgbc() const
{
   if (file)
     return get_fgbc(file);
   else
     return 0;
}

int
DjVuImage::get_width() const
{
   GP<DjVuInfo> info=get_info();
   return info?((rotate_count&1)?(info->height):(info->width)):0;
}

int
DjVuImage::get_height() const
{
   GP<DjVuInfo> info=get_info();
   return info?((rotate_count&1)?(info->width):(info->height)):0;
}

int
DjVuImage::get_real_width() const
{
   GP<DjVuInfo> info=get_info();
   return info ? info->width : 0;
}

int
DjVuImage::get_real_height() const
{
   GP<DjVuInfo> info=get_info();
   return info ? info->height : 0;
}

int
DjVuImage::get_version() const
{
   GP<DjVuInfo> info=get_info();
   return info ? info->version : DJVUVERSION;
}

int
DjVuImage::get_dpi() const
{
   GP<DjVuInfo> info=get_info();
   return info ? info->dpi : 300;
}

int
DjVuImage::get_rounded_dpi() const
{
   return (get_dpi()+5)/10*10;
#if 0   
      /* This code used to round the reported dpi to 25, 50, 75, 100, 150,
	 300, and 600. Now we just round the dpi to 10ths and return it */
   int dpi=get_dpi();
   if (dpi>700) return dpi;
  
   const int std_dpi[]={ 25, 50, 75, 100, 150, 300, 600 };
   const int std_dpis=sizeof(std_dpi)/sizeof(std_dpi[0]);
   int min_dist=abs(dpi-std_dpi[0]);
   int min_idx=0;
   for(int i=1;i<std_dpis;i++)
      if (abs(std_dpi[i]-dpi)<min_dist)
      {
         min_dist=abs(std_dpi[i]-dpi);
         min_idx=i;
      };
   return std_dpi[min_idx];
#endif
}

double
DjVuImage::get_gamma() const
{
   GP<DjVuInfo> info=get_info();
   return info ? info->gamma : 2.2;
}

GUTF8String
DjVuImage::get_mimetype() const
{
   return file ? file->mimetype : GUTF8String();
}


//// DJVUIMAGE: UTILITIES

GUTF8String
DjVuImage::get_short_description() const
{
  GUTF8String msg = "Empty";
  int width = get_width();
  int height = get_height();
  if (width && height)
    {
      if (file && file->file_size>100)
	//msg.format("%dx%d in %0.1f Kb", width, height, file->file_size/1024.0);
	msg.format( ERR_MSG("DjVuImage.short1") "\t%d\t%d\t%0.1f",
		    width, height, file->file_size/1024.0 );
      else
	//msg.format("%dx%d", width, height);
	msg.format( ERR_MSG("DjVuImage.short2") "\t%d\t%d", width, height );
    }
  return msg;
}

GUTF8String
DjVuImage::get_long_description() const
{
  return file?(file->description):GUTF8String();
}


// PM and BM chunks carry both geometry and pixels. Give the first
// layout notification priority over a redisplay for the same chunk.
namespace {
enum ImageUpdate { NoUpdate, Relayout, Redisplay };
}

static ImageUpdate
chunk_update(const GUTF8String &name, bool layout_sent)
{
  const bool bitmap = !name.cmp("PM", 2) || !name.cmp("BM", 2);
  if (!layout_sent && (bitmap || !name.cmp("INFO", 4)))
    return Relayout;
  if (bitmap || !name.cmp("S", 1) || !name.cmp("BG", 2) || !name.cmp("FG", 2))
    return Redisplay;
  return NoUpdate;
}

void
DjVuImage::notify_chunk_done(const DjVuPort *, const GUTF8String &name)
{
  const ImageUpdate update = chunk_update(name, relayout_sent);
  if (update == Relayout)
    {
      DjVuPort::get_portcaster()->notify_relayout(this);
      relayout_sent = true;
    }
  else if (update == Redisplay)
    DjVuPort::get_portcaster()->notify_redisplay(this);
}


//// DJVUIMAGE: OLD-STYLE DECODING

DjVuInterface::~DjVuInterface() 
{
}

// A sequential decode has one source. Unlike a document port this
// must reject requests for other URLs, including external INCL files.
namespace SinglePage {
// The legacy API accepts a sequential stream. Complete the pool before
// publishing it to the port so the decoder can seek through the page.
static GP<DataPool>
read(ByteStream &str)
{
  GP<DataPool> pool = DataPool::create();
  int length;
  char buffer[1024];
  while ((length = str.read(buffer, sizeof(buffer))))
    pool->add_data(buffer, length);
  pool->set_eof();
  return pool;
}

static GP<DataPool>
lookup(const GURL &requested, const GURL &source, const GP<DataPool> &pool)
{
  if (requested != source)
    G_THROW( ERR_MSG("DjVuImage.not_decode") );
  return pool;
}
}

class DjVuImageNotifier : public DjVuPort
{
  DjVuInterface  *notifier;
  GP<DataPool>	  stream_pool;
  GURL		  stream_url;
public:
  DjVuImageNotifier(DjVuInterface *notifier);
  void set_source(const GURL &url, const GP<DataPool> &pool)
    {
      stream_url = url;
      stream_pool = pool;
    }
  GP<DataPool> request_data(const DjVuPort *src, const GURL & url) override;
  void notify_chunk_done(const DjVuPort *, const GUTF8String &name) override;
  void notify_redisplay(const class DjVuImage * source) override;
  void notify_relayout(const class DjVuImage * source) override;
};

DjVuImageNotifier::DjVuImageNotifier(DjVuInterface *notifier)
  : notifier(notifier)
{
}

GP<DataPool> 
DjVuImageNotifier::request_data(const DjVuPort *src, const GURL & url)
{
  return SinglePage::lookup(url, stream_url, stream_pool);
}

void 
DjVuImageNotifier::notify_redisplay(const class DjVuImage * source)
{
  if (notifier)
    notifier->notify_redisplay();
}

void 
DjVuImageNotifier::notify_relayout(const class DjVuImage * source)
{
  if (notifier)
    notifier->notify_relayout();
}

void 
DjVuImageNotifier::notify_chunk_done(const DjVuPort *, const GUTF8String &name)
{
  if (notifier)
    notifier->notify_chunk(name, "" );
}

static void
decode_single_page(ByteStream &str, DjVuInterface *notifier, GP<DjVuFile> &file)
{
  if (file)
    G_THROW( ERR_MSG("DjVuImage.bad_call") );
  GP<DjVuImageNotifier> pport = new DjVuImageNotifier(notifier);
  const GURL url = GURL::UTF8("internal://fake/fake.djvu");
  pport->set_source(url, SinglePage::read(str));
  GP<DjVuDocument> doc = DjVuDocument::create_wait(url, (DjVuImageNotifier*)pport);
  GP<DjVuImage> dimg=doc->get_page(-1, true, (DjVuImageNotifier*)pport);
  file=dimg->get_djvu_file();
  if (file->is_decode_stopped())
    G_THROW( DataPool::Stop );
  if (file->is_decode_failed())
    G_THROW( ByteStream::EndOfFile ); // guess
  if (!file->is_decode_ok())
    G_THROW( ERR_MSG("DjVuImage.mult_error") );
}

void
DjVuImage::decode(ByteStream & str, DjVuInterface *notifier)
{
  DEBUG_MSG("DjVuImage::decode(): decoding old way...\n");
  DEBUG_MAKE_INDENT(3);
  decode_single_page(str, notifier, file);
  DEBUG_MSG("decode DONE\n");
}


//// DJVUIMAGE: CHECKING

static int
compute_red(int w, int h, int rw, int rh)
{
  for (int red=1; red<16; red++)
    if (((w+red-1)/red==rw) && ((h+red-1)/red==rh))
      return red;
  return 16;
}


int 
DjVuImage::is_legal_bilevel() const
{
  // Components
  GP<DjVuInfo> info = get_info();
  GP<JB2Image> fgjb = get_fgjb();
  GP<IW44Image> bg44 = get_bg44();
  GP<GPixmap>  bgpm = get_bgpm();
  GP<GPixmap>  fgpm = get_fgpm();
  // Check info
  if (! info)
    return 0;
  int width = info->width;
  int height = info->height;
  if (! (width>0 && height>0))
    return 0;
  // Check fgjb
  if (!fgjb)
    return 0;
  if (fgjb->get_width()!=width || fgjb->get_height()!=height)
    return 0;
  // Check that color information is not present.
  if (bg44 || bgpm || fgpm)
    return 0;
  // Ok.
  return 1;
}

int 
DjVuImage::is_legal_photo() const
{
  // Components
  GP<DjVuInfo> info = get_info();
  GP<JB2Image> fgjb = get_fgjb(); 
  GP<IW44Image> bg44 = get_bg44();
  GP<GPixmap>  bgpm = get_bgpm();
  GP<GPixmap>  fgpm = get_fgpm();
  // Check info
  if (! info)
    return 0;
  int width = info->width;
  int height = info->height;
  if (! (width>0 && height>0))
    return 0;
  // Check that extra information is not present.
  if (fgjb || fgpm)
    return 0;
  // Check bg44
  if (bg44 && bg44->get_width()==width && bg44->get_height()==height)
    return 1;
  // Check bgpm
  if (bgpm && (int)bgpm->columns()==width && (int)bgpm->rows()==height)
    return 1;
  // Ok.
  return 0;
}

int 
DjVuImage::is_legal_compound() const
{
  // Components
  GP<DjVuInfo>     info = get_info();
  GP<JB2Image>     fgjb = get_fgjb();
  GP<IW44Image>     bg44 = get_bg44();
  GP<GPixmap>      bgpm = get_bgpm();
  GP<GPixmap>      fgpm = get_fgpm();
  GP<DjVuPalette>  fgbc = get_fgbc();
  // Check size
  if (! info)
    return 0;
  int width = info->width;
  int height = info->height;
  if (! (width>0 && height>0))
    return 0;
  // Check fgjb
  if (!fgjb)
    return 0;
  if (fgjb->get_width()!=width || fgjb->get_height()!=height)
    return 0;
  // Check background
  int bgred = 0;
  if (bg44)
    bgred = compute_red(width, height, bg44->get_width(), bg44->get_height());
  else if (bgpm)
    bgred = compute_red(width, height, bgpm->columns(), bgpm->rows());
  if (bgred<1 || bgred>12)
    return 0;
  // Check foreground colors
  int fgred = 0;
  if (fgbc)
    fgred = 1;
  else if (fgpm)
    fgred = compute_red(width, height, fgpm->columns(), fgpm->rows());
  // The JB2 layer and background reduction have already been validated.
  return fgred >= 1 && fgred <= 12;
}


//// DJVUIMAGE: LOW LEVEL RENDERING

GP<GBitmap>
DjVuImage::get_bitmap(const GRect &rect, 
                      int subsample, int align) const
{
  // Access image size
  int width = get_real_width();
  int height = get_real_height();
  GP<JB2Image> fgjb = get_fgjb();
  if ( width && height && fgjb && 
       (fgjb->get_width() == width) && 
       (fgjb->get_height() == height) ) 
    {
      return fgjb->get_bitmap(rect, subsample, align);
    }
  return 0;
}

static double
image_gamma(double gamma, const DjVuInfo &info)
{
  double correction = gamma > 0 ? gamma / info.gamma : 1.0;
  if (correction < 0.1)
    return 0.1;
  if (correction > 10)
    return 10;
  return correction;
}

static GP<GPixmap>
render_iw44_background(IW44Image &bg44, const GRect &rect,
                       int width, int height, int subsample)
{
  GP<GPixmap> pm;
  int w = bg44.get_width();
  int h = bg44.get_height();
  if (w==0 || h==0)
    return 0;
  // Determine how much bg44 is reduced
  int red = compute_red(width,height,w,h);
  if (red<1 || red>12)
    return 0;
  // Handle pure downsampling cases
  if (subsample == red)
    pm = bg44.get_pixmap(1,rect);
  else if (subsample == 2*red)
    pm = bg44.get_pixmap(2,rect);
  else if (subsample == 4*red)
    pm = bg44.get_pixmap(4,rect);
  else if (subsample == 8*red)
    pm = bg44.get_pixmap(8,rect);
  // Handle fractional downsampling case
  else if (red*4 == subsample*3)
    {
      GRect nrect = rect;
      GRect xrect = rect;
      xrect.xmin = (xrect.xmin/3)*4;
      xrect.ymin = (xrect.ymin/3)*4;
      xrect.xmax = ((xrect.xmax+2)/3)*4;
      xrect.ymax = ((xrect.ymax+2)/3)*4;
      nrect.translate(-xrect.xmin*3/4, -xrect.ymin*3/4);
      if (xrect.xmax > w)
        xrect.xmax = w;
      if (xrect.ymax > h)
        xrect.ymax = h;
      GP<GPixmap> ipm = bg44.get_pixmap(1,xrect);
      pm = GPixmap::create();
      pm->downsample43(ipm, &nrect);
    }
  // Handle all other cases with pixmapscaler
  else
    {
      // find suitable power of two
      int po2 = 16;
      while (po2>1 && subsample<po2*red)
        po2 >>= 1;
      // setup pixmap scaler
      int inw = (w+po2-1)/po2;
      int inh = (h+po2-1)/po2;
      int outw = (width+subsample-1)/subsample;
      int outh = (height+subsample-1)/subsample;
      GP<GPixmapScaler> gps=GPixmapScaler::create(inw, inh, outw, outh);
      GPixmapScaler &ps=*gps;
      ps.set_horz_ratio(red*po2, subsample);
      ps.set_vert_ratio(red*po2, subsample);
      // run pixmap scaler
      GRect xrect;
      ps.get_input_rect(rect,xrect);
      GP<GPixmap> ipm = bg44.get_pixmap(po2,xrect);
      pm = GPixmap::create();
      ps.scale(xrect, *ipm, rect, *pm);
    }
  return pm;
}

static GP<GPixmap>
render_raw_background(GPixmap &bgpm, const GRect &rect,
                       int width, int height, int subsample)
{
  GP<GPixmap> pm;
  int w = bgpm.columns();
  int h = bgpm.rows();
  if (w==0 || h==0)
    return 0;
  // Determine how much bgpm is reduced
  int red = compute_red(width,height,w,h);
  if (red<1 || red>12)
    return 0;
  // Handle pure downsampling cases
  int ratio = subsample/red;
  if (subsample==ratio*red && ratio>=1)
    {
      pm = GPixmap::create();
      if (ratio == 1)
        pm->init(bgpm, rect);
      else if (ratio > 1)
        pm->downsample(&bgpm, ratio, &rect);
    }
  // Handle all other cases with pixmapscaler
  else
    {
      // setup pixmap scaler
      int outw = (width+subsample-1)/subsample;
      int outh = (height+subsample-1)/subsample;
      GP<GPixmapScaler> gps=GPixmapScaler::create(w, h, outw, outh);
      GPixmapScaler &ps=*gps;
      ps.set_horz_ratio(red, subsample);
      ps.set_vert_ratio(red, subsample);
      // run pixmap scaler
      pm = GPixmap::create();
      GRect xrect(0,0,w,h);
      ps.scale(xrect, bgpm, rect, *pm);
    }
  return pm;
}

GP<GPixmap>
DjVuImage::get_bg_pixmap(const GRect &rect, 
                         int subsample, double gamma, GPixel white) const
{
  GP<GPixmap> pm = 0;
  // Access image size
  
  GP<DjVuInfo> info = get_info();
  int width = get_real_width();
  int height = get_real_height();


  if (width<=0 || height<=0 || !info) return 0;
  const double gamma_correction = image_gamma(gamma, *info);
  
  GP<IW44Image> bg44 = get_bg44();
  if (bg44)
    pm = render_iw44_background(*bg44, rect, width, height, subsample);
  else
    {
      GP<GPixmap> bgpm = get_bgpm();
      if (bgpm)
        pm = render_raw_background(*bgpm, rect, width, height, subsample);
    }
  if (pm && (gamma_correction!=1.0 || white != GPixel::WHITE))
    pm->color_correct(gamma_correction, white);
  return pm;
}

GP<GPixmap>
DjVuImage::get_bg_pixmap(const GRect &rect, int subsample, double gamma) const
{
  return get_bg_pixmap(rect, subsample, gamma, GPixel::WHITE);
}


// Build the coverage mask. Only palette pages need the visible blit list.
static GP<GBitmap>
render_mask(JB2Image *jimg, const GRect &rect, int subsample,
            GList<int> *components)
{
  // Decode bitmap
  GP<GBitmap> bm = GBitmap::create(rect.height(), rect.width());
  bm->set_grays(1+subsample*subsample);
  int rxmin = rect.xmin * subsample;
  int rymin = rect.ymin * subsample;
  for (int blitno = 0; blitno < jimg->get_blit_count(); blitno++)
    {
      const JB2Blit *pblit = jimg->get_blit(blitno);
      const JB2Shape  &pshape = jimg->get_shape(pblit->shapeno);
      if (pshape.bits &&
          pblit->left <= rect.xmax * subsample &&
          pblit->bottom <= rect.ymax * subsample &&
          pblit->left+(int)pshape.bits->columns() >= rect.xmin*subsample &&
          pblit->bottom+(int)pshape.bits->rows() >= rect.ymin*subsample )
        {
          // Record component list
          if (components) components->append(blitno);
          // Blit
          bm->blit(pshape.bits,
                   pblit->left - rxmin, pblit->bottom - rymin,
                   subsample);
        }
    }
  return bm;
}

static int
stencil_palette(GPixmap *pm, const GRect &rect, int subsample,
                double gamma_correction, GPixel white,
                JB2Image *jimg, DjVuPalette *fg)
{
  GList<int> components;
  GP<GBitmap> bm = render_mask(jimg, rect, subsample, &components);
  // Perform attenuation from scratch
  pm->attenuate(bm, 0, 0);
  // Check that fgbc has the correct size
  if (jimg->get_blit_count() != fg->colordata.size())
    return 0;
  // Copy and color correct palette
  int palettesize = fg->size();
  GTArray<GPixel> colors(0,palettesize-1);
  for (int i=0; i<palettesize; i++)
    fg->index_to_color(i, colors[i]);
  GPixmap::color_correct(gamma_correction, white, colors, palettesize);
  // Blit all components (one color at a time)
  while (components.size() > 0)
    {
      GPosition nullpos;
      GPosition pos = components;
      int lastx = 0;
      int colorindex = fg->colordata[components[pos]];
      if (colorindex >= palettesize)
        G_THROW( ERR_MSG("DjVuImage.corrupted") );
      // Gather relevant components and relevant rectangle
      GList<int> compset;
      GRect comprect;
      while (pos)
        {
          int blitno = components[pos];
          const JB2Blit *pblit = jimg->get_blit(blitno);
          if (pblit->left < lastx) break;
          lastx = pblit->left;
          if (fg->colordata[blitno] == colorindex)
            {
              const JB2Shape  &pshape = jimg->get_shape(pblit->shapeno);
              GRect rect(pblit->left, pblit->bottom,
                         pshape.bits->columns(), pshape.bits->rows());
              comprect.recthull(comprect, rect);
              compset.insert_before(nullpos, components, pos);
              continue;
            }
          ++pos;
        }
      // Round alpha map rectangle
      comprect.xmin = comprect.xmin / subsample;
      comprect.ymin = comprect.ymin / subsample;
      comprect.xmax = (comprect.xmax+subsample-1) / subsample;
      comprect.ymax = (comprect.ymax+subsample-1) / subsample;
      comprect.intersect(comprect, rect);
      // Compute alpha map for that color
      bm = 0;
      bm = GBitmap::create(comprect.height(), comprect.width());
      bm->set_grays(1+subsample*subsample);
      int rxmin = comprect.xmin * subsample;
      int rymin = comprect.ymin * subsample;
      for (pos=compset; pos; ++pos)
        {
          int blitno = compset[pos];
          const JB2Blit *pblit = jimg->get_blit(blitno);
          const JB2Shape  &pshape = jimg->get_shape(pblit->shapeno);
          bm->blit(pshape.bits,
                   pblit->left - rxmin, pblit->bottom - rymin,
                   subsample);
        }
      // Blend color into background pixmap
      pm->blit(bm, comprect.xmin-rect.xmin, comprect.ymin-rect.ymin,
               &colors[colorindex]);
    }
  return 1;
}

#ifndef SIMPLE_THREE_LAYER_RENDERING
static GP<GPixmap>
warp_foreground(const GPixmap &source, int desw, int desh, int red, int wantedred)
{
  int w = source.columns(), h = source.rows();
  GP<GPixmapScaler> gps=GPixmapScaler::create(w,h,desw,desh);
  GPixmapScaler &ps=*gps;
  ps.set_horz_ratio(red, wantedred);
  ps.set_vert_ratio(red, wantedred);
  GP<GPixmap> nfg = GPixmap::create();
  GRect provided(0,0,w,h);
  GRect desired(0,0,desw,desh);
  ps.scale(provided, source, desired, *nfg);
  return nfg;
}
#endif

static int
stencil_foreground(const DjVuImage &page, GPixmap *pm, const GRect &rect,
                   int subsample, double gamma_correction, GPixel white,
                   JB2Image *fgjb, const GP<GPixmap> &fgpm)
{
  const int width = fgjb->get_width();
  const int height = fgjb->get_height();
  GP<GBitmap> bm = render_mask(fgjb, rect, subsample, 0);

  // THREE LAYER MODEL
  if (bm && fgpm)
    {
      // This follows fig. 4 in Adelson "Layered representations for image
      // coding" (1991) http://www-bcs.mit.edu/people/adelson/papers.html.
      // The properly warped background is already in PM.  The properly warped
      // alpha map is already in BM.  We just have to warp the foreground and
      // perform alpha blending.
#ifdef SIMPLE_THREE_LAYER_RENDERING
      int w = fgpm->columns();
      int h = fgpm->rows();
      // Determine foreground reduction
      int red = compute_red(width,height, w, h);
      if (red<1 || red>12)
        return 0;
      // Warp foreground pixmap
      GPixmapScaler ps(w,h,width/subsample+1,height/subsample+1);
      ps.set_horz_ratio(red,subsample);
      ps.set_vert_ratio(red,subsample);
      GP<GPixmap> nfg = new GPixmap;
      GRect provided(0,0,w,h);
      ps.scale(provided, *fgpm, rect, *nfg);
      // Attenuate background and blit
      nfg->color_correct(gamma_correction, white);
      pm->blend(bm, 0, 0, nfg); // blend == attenuate + blit
      return 1;
#else 
      // Things are now a little bit more complex because the convenient
      // function GPixmap::stencil() simultaneously upsamples the foreground 
      // by an integer factor and performs the alpha blending.  We have
      // to determine how and when this facility can be used.
      int w = fgpm->columns();
      int h = fgpm->rows();
      // Determine foreground reduction
      int red = compute_red(width,height,w,h);
      if (red<1 || red>12)
        return 0;
      // Try supersampling foreground pixmap by an integer factor
      int supersample = ( red>subsample ? red/subsample : 1);
      int wantedred = supersample*subsample;
      // Try simple foreground upsampling
      if (red == wantedred)
        {
          // Simple foreground upsampling is enough.
          pm->stencil(bm, fgpm, supersample, &rect, gamma_correction, white);
          return 1;
        }
      else 
        {
          // Must pre-warp foreground pixmap
          GP<GPixmap> nfg;
          int desw = (w*red+wantedred-1)/wantedred;
          int desh = (h*red+wantedred-1)/wantedred;
          // Cache rescaled fgpm for speed
          static const DjVuImage *tagimage  = 0;
          static const GPixmap *tagfgpm   = 0;
          static GP<GPixmap> cachednfg = 0;
          // Check whether cached fgpm applies.
          if ( cachednfg && &page==tagimage && fgpm==tagfgpm
               && desw==(int)cachednfg->columns()
               && desh==(int)cachednfg->rows() )
            {
              nfg = cachednfg;
            }
          else
            {
              nfg = warp_foreground(*fgpm, desw, desh, red, wantedred);
            }
          // Use combined warp+blend function
          pm->stencil(bm, nfg, supersample, &rect, gamma_correction, white);
          // Cache
          tagimage = &page;
          tagfgpm = fgpm;
          cachednfg = nfg;
          return 1;
        }
#endif
    }
  
  return 0;
}


int
DjVuImage::stencil(GPixmap *pm, const GRect &rect,
                   int subsample, double gamma, GPixel white) const
{
  if (!pm)
    return 0;
  GP<DjVuInfo> info = get_info();
  if (!info || info->width <= 0 || info->height <= 0)
    return 0;
  GP<JB2Image> fgjb = get_fgjb();
  GP<GPixmap> fgpm = get_fgpm();
  GP<DjVuPalette> fgbc = get_fgbc();
  const double gamma_correction = image_gamma(gamma, *info);

  if (!fgjb || fgjb->get_width() != info->width || fgjb->get_height() != info->height)
    return 0;
  if (fgbc)
    return stencil_palette(pm, rect, subsample, gamma_correction, white, fgjb, fgbc);
  return stencil_foreground(*this, pm, rect, subsample, gamma_correction, white,
                            fgjb, fgpm);
}


GP<GPixmap>
DjVuImage::get_fg_pixmap(const GRect &rect, 
                         int subsample, double gamma, GPixel white) const
{
  // Obtain white background pixmap
  GP<GPixmap> pm;
  // Access components
  const int width = get_real_width();
  const int height = get_real_height();
  if (width && height)
  {
    pm = GPixmap::create(rect.height(),rect.width(), &GPixel::WHITE);
    if (!stencil(pm, rect, subsample, gamma, white))
      pm=0;
  }
  return pm;
}


GP<GPixmap>
DjVuImage::get_fg_pixmap(const GRect &rect, 
                         int subsample, double gamma) const
{
  return get_fg_pixmap(rect, subsample, gamma, GPixel::WHITE);
}


GP<GPixmap>
DjVuImage::get_pixmap(const GRect &rect, int subsample, 
                      double gamma, GPixel white) const
{
  // Get background
  GP<GPixmap> pm = get_bg_pixmap(rect, subsample, gamma, white);
  // Superpose foreground
  if (! stencil(pm, rect, subsample, gamma, white))
    // Avoid ugly progressive display (hack)
    if (get_fgjb()) return 0;
  // Return
  return pm;
}


GP<GPixmap>
DjVuImage::get_pixmap(const GRect &rect, int subsample, 
                      double gamma) const
{
  return get_pixmap(rect, subsample, gamma, GPixel::WHITE);
}


//// DJVUIMAGE: RENDERING (ARBITRARY SCALE)

typedef GP<GBitmap>(DjVuImage::*BImager)(const GRect&,int,int) const;
typedef GP<GPixmap>(DjVuImage::*PImager)(const GRect&,int,double,GPixel) const;

// A second interpolation after integer subsampling softens thin strokes.
// For moderate reductions integrate native pixel coverage directly. Keep
// coordinates relative to the whole page so adjacent tiles agree exactly.
enum { max_area_reduction=12 };

static bool
area_reduction(int w, int h, int rw, int rh)
{
  return rw>0 && rh>0 && rw<w && rh<h &&
         w<=65535 && h<=65535 && max_area_reduction*rw>=w && max_area_reduction*rh>=h;
}

struct Coverage
{
  int first, last, start, end;

  Coverage() {}
  Coverage(int pos, int src, int dst)
  {
    unsigned int left=(unsigned int)pos*src;
    unsigned int right=left+src;
    first=left/dst;
    last=(right-1)/dst;
    start=dst-left%dst;
    end=1+(right-1)%dst;
  }

  int weight(int pos, int dst) const
  {
    return pos==first ? start : (pos==last ? end : dst);
  }
};

struct AreaSum
{
  unsigned long long r, g, b;
  AreaSum() : r(0), g(0), b(0) {}
  void add(unsigned char ink, unsigned int weight)
  {
    if (ink) r+=weight;
  }
  void add(GPixel pixel, unsigned int weight)
  {
    const unsigned long long k=weight;
    r+=pixel.r*k;
    g+=pixel.g*k;
    b+=pixel.b*k;
  }
  void store(unsigned char &ink, unsigned int size) const
  {
    ink=(unsigned char)((r*255+size/2)/size);
  }
  void store(GPixel &pixel, unsigned int size) const
  {
    pixel.r=(unsigned char)((r+size/2)/size);
    pixel.g=(unsigned char)((g+size/2)/size);
    pixel.b=(unsigned char)((b+size/2)/size);
  }
};

// Limit each native band to about two million pixels. The one-pixel
// overlap at a fractional boundary supplies both neighbouring rows.
template<class Image, class Fetch>
static bool
area_scale(Image &out, const Fetch &fetch, const GRect &rect,
           int w, int h, int rw, int rh)
{
  if (rect.width()<=0 || rect.height()<=0)
    return false;
  GTArray<Coverage> columns(rect.xmin,rect.xmax-1);
  for (int x=rect.xmin; x<rect.xmax; ++x)
    columns[x]=Coverage(x,w,rw);
  const int left=columns[rect.xmin].first;
  const int right=columns[rect.xmax-1].last+1;
  const int band=(int)(((2097152/(right-left))-1)*(long long)rh/h);
  const unsigned int size=(unsigned int)w*h;
  for (int first=rect.ymin; first<rect.ymax; )
    {
      int end=first+band;
      if (end>rect.ymax) end=rect.ymax;
      int bottom=Coverage(first,h,rh).first;
      int top=Coverage(end-1,h,rh).last+1;
      GP<Image> src=fetch(GRect(left,bottom,right-left,top-bottom));
      if (!src) return false;
      for (int y=first; y<end; ++y)
        {
          const Coverage cy(y,h,rh);
          typedef typename Fetch::Sample Sample;
          const Image &input=*src;
          const Sample *lines[max_area_reduction+1];
          unsigned int weights[max_area_reduction+1];
          for (int j=cy.first; j<=cy.last; ++j)
            {
              lines[j-cy.first]=input[j-bottom];
              weights[j-cy.first]=cy.weight(j,rh);
            }
          Sample *row=out[y-rect.ymin];
          for (int x=rect.xmin; x<rect.xmax; ++x)
            {
              const Coverage &cx=columns[x];
              AreaSum sum;
              for (int j=0; j<=cy.last-cy.first; ++j)
                for (int i=cx.first; i<=cx.last; ++i)
                  sum.add(lines[j][i-left],weights[j]*cx.weight(i,rw));
              sum.store(row[x-rect.xmin],size);
            }
        }
      first=end;
    }
  return true;
}

struct BitmapBand
{
  typedef unsigned char Sample;
  const DjVuImage &image;
  BImager get;
  GP<GBitmap> operator()(const GRect &r) const { return (image.*get)(r,1,1); }
};

struct PixmapBand
{
  typedef GPixel Sample;
  const DjVuImage &image;
  PImager get;
  double gamma;
  GPixel white;
  GP<GPixmap> operator()(const GRect &r) const { return (image.*get)(r,1,gamma,white); }
};

// Accept the rounding error of a single subsampling step in each axis.
static int
integral_reduction(int w, int h, int rw, int rh)
{
  for (int red=1; red<=15; ++red)
    if (rw*red>w-red && rw*red<w+red && rh*red>h-red && rh*red<h+red)
      return red;
  return 0;
}

static bool
suitable_reduction(int w, int h, int rw, int rh, int red)
{
  return (rw*red < w && rh*red < h) || rw*red*3 < w || rh*red*3 < h;
}

static GP<GBitmap>
do_bitmap(const DjVuImage &dimg, BImager get,
          const GRect &inrect, const GRect &inall, int align )
{
  GRect rect=inrect;
  GRect all=inall;
  if (! dimg.get_info())
    return 0;
  if( dimg.get_rotate() )
    {
      GRectMapper mapper;
      mapper.rotate(-dimg.get_rotate());
      mapper.map(rect);
      mapper.map(all);
    }
  // Sanity
  if (! ( all.contains(rect.xmin, rect.ymin) &&
          all.contains(rect.xmax-1, rect.ymax-1) ))
    G_THROW( ERR_MSG("DjVuImage.bad_rect") );
  const int w = dimg.get_real_width(), h = dimg.get_real_height();
  const int rw = all.width(), rh = all.height();
  GRect zrect = rect;
  zrect.translate(-all.xmin, -all.ymin);
  int red = integral_reduction(w, h, rw, rh);
  if (red)
    {
        GP<GBitmap> bm=(dimg.*get)(zrect, red, align);
        if(bm)
            return bm->rotate(dimg.get_rotate());
        else
	        return NULL;
    }
  if (area_reduction(w,h,rw,rh))
    {
      const BitmapBand fetch={dimg,get};
      const int border=((zrect.width()+align-1)&~(align-1))-zrect.width();
      GP<GBitmap> bm=GBitmap::create(zrect.height(),zrect.width(),border);
      bm->set_grays(256);
      if (!area_scale(*bm,fetch,zrect,w,h,rw,rh))
        return 0;
      return bm->rotate(dimg.get_rotate());
    }
  // Find best reduction
  for (red=15; red>1; red--)
    if (suitable_reduction(w, h, rw, rh, red))
      break;
  // Setup bitmap scaler
  if (w<=0 || h<=0) return 0;
  GP<GBitmapScaler> gbs=GBitmapScaler::create();
  GBitmapScaler &bs=*gbs;
  bs.set_input_size( (w+red-1)/red, (h+red-1)/red );
  bs.set_output_size( rw, rh );
  bs.set_horz_ratio( rw*red, w );
  bs.set_vert_ratio( rh*red, h );
  // Scale
  GRect srect;
  bs.get_input_rect(zrect, srect);
  GP<GBitmap> sbm = (dimg.*get)(srect, red, 1);
  if (!sbm) return 0;
  int border = ((zrect.width() + align - 1) & ~(align - 1)) - zrect.width();
  GP<GBitmap> bm = GBitmap::create(zrect.height(), zrect.width(), border);
  bs.scale(srect, *sbm, zrect, *bm);
  if( bm )
      return bm->rotate(dimg.get_rotate());
  else
      return NULL;
}

static GP<GPixmap>
do_pixmap(const DjVuImage &dimg, PImager get,
          const GRect &inrect, const GRect &inall, 
          double gamma, GPixel white )
{
  GRect rect=inrect;
  GRect all=inall;
  if (! dimg.get_info())
    return 0;
  if( dimg.get_rotate()%4 )
    {
      GRectMapper mapper;
      mapper.rotate(-dimg.get_rotate());
      mapper.map(rect);
      mapper.map(all);
    }
  
  // Sanity
  if (! ( all.contains(rect.xmin, rect.ymin) &&
          all.contains(rect.xmax-1, rect.ymax-1) ))
    G_THROW( ERR_MSG("DjVuImage.bad_rect2") );
  const int w = dimg.get_real_width(), h = dimg.get_real_height();
  const int rw = all.width(), rh = all.height();
  GRect zrect = rect;
  zrect.translate(-all.xmin, -all.ymin);
  int red = integral_reduction(w, h, rw, rh);
  if (red)
    {
      GP<GPixmap> pm = (dimg.*get)(zrect, red, gamma, white);
        if( pm ) 
            return pm->rotate(dimg.get_rotate());
        else
            return NULL;
    }
  if (area_reduction(w,h,rw,rh))
    {
      const PixmapBand fetch={dimg,get,gamma,white};
      GP<GPixmap> pm=GPixmap::create(zrect.height(),zrect.width());
      if (!area_scale(*pm,fetch,zrect,w,h,rw,rh))
        return 0;
      return pm->rotate(dimg.get_rotate());
    }
  // These reductions usually go faster (improve!)
  static int fastred[] = { 12,6,4,3,2,1 };
  // Find best reduction
  for (int i=0; (red=fastred[i])>1; i++)
    if (suitable_reduction(w, h, rw, rh, red))
      break;
  // Setup pixmap scaler
  if (w<=0 || h<=0) return 0;
  GP<GPixmapScaler> gps=GPixmapScaler::create();
  GPixmapScaler &ps=*gps;
  ps.set_input_size( (w+red-1)/red, (h+red-1)/red );
  ps.set_output_size( rw, rh );
  ps.set_horz_ratio( rw*red, w );
  ps.set_vert_ratio( rh*red, h );
  // Scale
  GRect srect;
  ps.get_input_rect(zrect, srect);
  GP<GPixmap> spm = (dimg.*get)(srect, red, gamma, white);
  if (!spm) return 0;
  GP<GPixmap> pm = GPixmap::create();
  ps.scale(srect, *spm, zrect, *pm);
  if(pm)
      return pm->rotate(dimg.get_rotate());
  else
      return NULL;
}

GP<GPixmap>  
DjVuImage::get_pixmap(const GRect &r, const GRect &a, double g, GPixel w) const
{
  return do_pixmap(*this, &DjVuImage::get_pixmap, r, a, g, w);
}

GP<GPixmap>  
DjVuImage::get_pixmap(const GRect &r, const GRect &a, double g) const
{
  return do_pixmap(*this, &DjVuImage::get_pixmap, r, a, g, GPixel::WHITE);
}

GP<GBitmap>  
DjVuImage::get_bitmap(const GRect &rect, const GRect &all, int align) const
{
  return do_bitmap(*this, &DjVuImage::get_bitmap, rect, all, align);
}

GP<GPixmap>  
DjVuImage::get_bg_pixmap(const GRect&r, const GRect&a, double g, GPixel w) const
{
  return do_pixmap(*this, &DjVuImage::get_bg_pixmap, r, a, g, w);
}

GP<GPixmap>  
DjVuImage::get_bg_pixmap(const GRect&r, const GRect&a, double g) const
{
  return do_pixmap(*this, &DjVuImage::get_bg_pixmap, r, a, g, GPixel::WHITE);
}

GP<GPixmap>  
DjVuImage::get_fg_pixmap(const GRect&r, const GRect&a, double g, GPixel w) const
{
  return do_pixmap(*this, &DjVuImage::get_fg_pixmap, r, a, g, w);
}

GP<GPixmap>  
DjVuImage::get_fg_pixmap(const GRect&r, const GRect&a, double g) const
{
  return do_pixmap(*this, &DjVuImage::get_fg_pixmap, r, a, g, GPixel::WHITE);
}

int 
DjVuImage::get_rotate() const
{
  return (rotate_count<0) ? 0 : rotate_count;
}

void
DjVuImage::init_rotate(const DjVuInfo &info)
{ 
  rotate_count = info.orientation;
}

void DjVuImage::set_rotate(int count) 
{ 
  rotate_count = count % 4;
}

static void
rotate_links(DjVuAnno &anno, const DjVuImage &page, int rotate_count)
{
  GRect input, output;
  input = GRect(0,0,page.get_width(),page.get_height());
  if (rotate_count & 1)
    output = GRect(0,0,page.get_height(),page.get_width());
  else
    output = GRect(0,0,page.get_width(),page.get_height());
  GRectMapper mapper;
  mapper.clear();
  mapper.set_input(input);
  mapper.set_output(output);
  mapper.rotate(-rotate_count);
  GPList<GMapArea> &list=anno.ant->map_areas;
  for(GPosition pos=list;pos;++pos)
    list[pos]->unmap(mapper);
}

GP<DjVuAnno> 
DjVuImage::get_decoded_anno()
{
    GP<DjVuInfo> djvuinfo = get_info();
    GP<DjVuAnno> djvuanno = DjVuAnno::create();
    GP<ByteStream> bs=get_anno();
    if( bs )
    {
      int rotate_count=get_rotate(); 
      // Account for the orientation flag in the INFO chunk.
      if (djvuinfo)
        rotate_count = rotate_count - djvuinfo->orientation;
      djvuanno->decode(bs);
      if (rotate_count & 3)
        rotate_links(*djvuanno, *this, rotate_count);
      return djvuanno;
    }
    else
      return NULL;
}


static GRectMapper
page_mapper(const DjVuImage &page, int rotation)
{
  GRectMapper mapper;
  mapper.clear();
  mapper.set_input(GRect(0, 0, page.get_width(), page.get_height()));
  mapper.set_output(GRect(0, 0, page.get_real_width(), page.get_real_height()));
  mapper.rotate(-rotation);
  return mapper;
}

// Keep the identity case independent of page dimensions. In particular,
// a page can receive a coordinate query before INFO has been decoded.
static void
transform_page(const DjVuImage &page, GRect &rect, bool inverse)
{
  const int rotation = page.get_rotate();
  if (rotation > 0)
    {
      GRectMapper mapper = page_mapper(page, rotation);
      if (inverse) mapper.unmap(rect);
      else mapper.map(rect);
    }
}

static void
transform_page(const DjVuImage &page, int &x, int &y, bool inverse)
{
  const int rotation = page.get_rotate();
  if (rotation > 0)
    {
      GRectMapper mapper = page_mapper(page, rotation);
      if (inverse) mapper.unmap(x, y);
      else mapper.map(x, y);
    }
}

void
DjVuImage::map(GRect &rect) const
{
  transform_page(*this, rect, false);
}

void
DjVuImage::unmap(GRect &rect) const
{
  transform_page(*this, rect, true);
}

void
DjVuImage::map(int &x, int &y) const
{
  transform_page(*this, x, y, false);
}

void
DjVuImage::unmap(int &x, int &y) const
{
  transform_page(*this, x, y, true);
}

bool
DjVuImage::wait_for_complete_decode(void)
{
  if (file) 
  {
    file->resume_decode(true);
    return file->is_decode_ok();
  }
  return 0;
}

// Write out a DjVuXML object tag and map tag.
void
DjVuImage::writeXML(ByteStream &str_out,const GURL &doc_url,const int flags) const
{
  const GP<DjVuInfo> info(get_info());
  writeXMLPage(str_out,doc_url,flags,info,get_rotate(),get_mimetype());
}

static void
write_xml_text(ByteStream &out, const GP<ByteStream> &data, int height)
{
  GP<DjVuText> text = DjVuText::create();
  if (data)
    text->decode(data);
  text->writeText(out, height);
}

static void
write_xml_metadata(ByteStream &out, const GP<ByteStream> &data)
{
  if (!data)
    return;
  GP<IFFByteStream> iff = IFFByteStream::create(data);
  GUTF8String id;
  while (iff->get_chunk(id))
    {
      GP<ByteStream> chunk = iff->get_bytestream();
      if (id == "METz") chunk = BSByteStream::create(chunk);
      if (id == "METa" || id == "METz")
        {
          GP<XMLByteStream> xml = XMLByteStream::create(chunk);
          for (GUTF8String line = xml->gets(); line.length(); line = xml->gets())
            out.writall((const char *)line, line.length());
        }
      iff->close_chunk();
    }
}

// Both decoded images and metadata-only document exports use this writer.
void
DjVuImage::writeXMLPage(ByteStream &str_out, const GURL &doc_url, int flags,
                        const GP<DjVuInfo> &info, int rotation,
                        const GUTF8String &mime) const
{
  int width = 0, height = 0;
  if (info)
    {
      width = info->width;
      height = info->height;
      if (rotation & 1)
        {
          const int unrotated_width = width;
          width = height;
          height = unrotated_width;
        }
    }
  static const char *Object="<OBJECT data=\"";
  const GURL url(get_djvu_file()->get_url());
  const GUTF8String pagename(url.fname());
  GUTF8String page_param;
  if(doc_url.is_valid() && !doc_url.is_empty() && (doc_url != url))
  {
    str_out.writestring(Object+doc_url.get_string());
    page_param="<PARAM name=\"PAGE\" value=\""+pagename.toEscaped()+"\" />\n";
  }else
  {
    str_out.writestring(Object+doc_url.get_string());
  }
  GUTF8String usemap;
  if(!(flags & NOMAP))
    usemap=" usemap=\""+pagename.toEscaped()+"\"";
  str_out.writestring("\" type=\""+mime+"\" height=\""
    +GUTF8String(height)+"\" width=\""+GUTF8String(width)
    +"\""+usemap+" >\n");
  if(info && !(flags & NOINFO))
    info->writeParam(str_out);
  str_out.writestring(page_param);
  const GP<DjVuAnno> anno(DjVuAnno::create());
  if(!(flags & NOMAP))
  {
    const GP<ByteStream> anno_str(get_anno());
    if(anno_str)
    {
      anno->decode(anno_str);
    }
    if(!(flags & NOINFO))
    {
      anno->writeParam(str_out);
    }
  }
  if (!(flags & NOTEXT))
    write_xml_text(str_out, get_text(), height);
  if (!(flags & NOMETA))
    write_xml_metadata(str_out, get_meta());
  str_out.writestring(GUTF8String("</OBJECT>\n"));
  if(!(flags & NOMAP))
  {
    anno->writeMap(str_out,pagename,height);
  }
}

// Write out a DjVuXML object tag and map tag.
void
DjVuImage::writeXML(ByteStream &str_out) const
{
  writeXML(str_out,GURL());
}

// Write out a DjVuXML object tag and map tag.
GUTF8String
DjVuImage::get_XML(const GURL &doc_url,const int flags) const
{
  GP<ByteStream> gbs(ByteStream::create());
  ByteStream &bs=*gbs;
  writeXML(bs,doc_url,flags);
  bs.seek(0L);
  return bs.getAsUTF8();
}

// Write out a DjVuXML object tag and map tag.
GUTF8String
DjVuImage::get_XML(void) const
{
  return get_XML(GURL());
}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

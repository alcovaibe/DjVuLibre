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

// Internal rendering shared by live document requests and editor thumbnails.
#ifndef DJVU_THUMBNAIL_H
#define DJVU_THUMBNAIL_H

#include "ByteStream.h"
#include "DjVuImage.h"
#include "GBitmap.h"
#include "GPixmap.h"
#include "GRect.h"
#include "IW44Image.h"

#ifdef HAVE_NAMESPACES
namespace DJVU {
#endif

// The caller chooses the aspect ratio and whether to rewind the TH44 data.
static inline GP<ByteStream>
encode_thumbnail(const DjVuImage &image, int width, int height, double gamma)
{
  const GRect rect(0, 0, width, height);
  GP<GPixmap> pixels=image.get_pixmap(rect, rect, gamma);
  if (!pixels)
    {
      const GP<GBitmap> mask=image.get_bitmap(rect, rect, sizeof(int));
      if (mask)
        pixels=GPixmap::create(*mask);
      else
        pixels=GPixmap::create(rect.height(), rect.width(), &GPixel::WHITE);
    }

  const GP<IW44Image> encoder=IW44Image::create_encode(*pixels);
  const GP<ByteStream> data=ByteStream::create();
  IWEncoderParms parms;
  parms.slices=97;
  parms.bytes=0;
  parms.decibels=0;
  encoder->encode_chunk(data, parms);
  return data;
}

#ifdef HAVE_NAMESPACES
}
#endif
#endif

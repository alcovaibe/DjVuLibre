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

#include "DjVuErrorList.h"
#include "DjVmDoc.h"
#include "GException.h"
#include "GContainer.h"
#include "GOS.h"
#include "DataPool.h"
#include <string.h>


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif


DjVuErrorList::DjVuErrorList() {}

// Rebinding the same stream must still produce a fresh data URL.
static GURL
stream_address(const ByteStream *stream)
{
  GUTF8String name;
  static unsigned long serial=0;
  name.format("data://%08lx/%08lx.djvu",
    ++serial,(unsigned long)(size_t)stream);
  return GURL::UTF8(name);
}

GURL
DjVuErrorList::set_stream(GP<ByteStream> xibs)
{
  pool=DataPool::create(xibs);
  pool_url=stream_address(xibs);
  return pool_url;
}

static bool
queue_message(GList<GUTF8String> &messages, const GUTF8String &msg)
{
  messages.append(msg);
  return true;
}

bool
DjVuErrorList::notify_error(const DjVuPort * source, const GUTF8String & msg)
{
  return queue_message(Errors, msg);
}

bool
DjVuErrorList::notify_status(const DjVuPort * source, const GUTF8String &msg)
{
  return queue_message(Status, msg);
}

static GUTF8String
pop_message(GList<GUTF8String> &messages)
{
  GPosition first = messages;
  if (!first)
    return GUTF8String();
  const GUTF8String message = messages[first];
  messages.del(first);
  return message;
}

GUTF8String
DjVuErrorList::GetError(void)
{
  return pop_message(Errors);
}

GUTF8String
DjVuErrorList::GetStatus(void)
{
  return pop_message(Status);
}

// Only a child request needs to decode a bundled document.
static GP<DataPool>
resolve_stream(const GP<DataPool> &pool, const GURL &address, const GURL &url)
{
  if (!pool || url.protocol().downcase() != "data")
    return 0;
  if (url == address)
    return pool;
  if (url.base() != address)
    return 0;
  const GUTF8String name = url.fname();
  GP<DjVmDoc> doc = DjVmDoc::create();
  GP<ByteStream> stream = pool->get_stream();
  doc->read(*stream);
  return doc->get_data(name);
}

GP<DataPool>
DjVuErrorList::request_data(const DjVuPort *source, const GURL &url)
{
  G_TRY
    {
      GP<DataPool> data = resolve_stream(pool, pool_url, url);
      if (data)
        return data;
      return DjVuSimplePort::request_data(source, url);
    }
  G_CATCH_ALL {} G_ENDCATCH;
  return 0;
}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

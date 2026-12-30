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

#include "DjVuNavDir.h"
#include "debug.h"
#include "GException.h"
#include "GOS.h"
#include "ByteStream.h"
#include "GURL.h"
#include <ctype.h>



#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif



namespace {
using PageNames = GArray<GUTF8String>;
using NameIndex = GMap<GUTF8String, int>;
using UrlIndex = GMap<GURL, int>;

void check_directory_url(const GURL &url)
{
  if (!url)
    G_THROW( ERR_MSG("DjVuNavDir.zero_dir") );
}

GURL page_url(const GUTF8String &name, const GURL &base)
{
  return GURL::UTF8(name, base);
}

void index_page(NameIndex &names, UrlIndex &urls, const GURL &base,
                const GUTF8String &name, int page)
{
  names[name] = page;
  urls[page_url(name, base)] = page;
}

template<class Index, class Key>
int find_page(GCriticalSection &lock, const Index &index, const Key &key)
{
  GCriticalSectionLock guard(&lock);
  if (!index.contains(key))
    return -1;
  return index[key];
}

// Blank lines and duplicate names do not consume page numbers. Keep the
// last unterminated line and finish reading before replacing the array.
void read_page_names(ByteStream &stream, PageNames &pages)
{
  GList<GUTF8String> names;
  bool eof = false;
  while (!eof)
    {
      char buffer[1024];
      char *ptr = buffer;
      for (; ptr != buffer + sizeof(buffer); ++ptr)
        if ((eof = !stream.read(ptr, 1)) || *ptr == '\n')
          break;
      if (ptr == buffer + sizeof(buffer))
        G_THROW( ERR_MSG("DjVuNavDir.long_line") );
      *ptr = 0;
      if (*buffer && !names.contains(buffer))
        names.append(buffer);
    }
  pages.resize(names.size() - 1);
  int page = 0;
  for (GPosition pos = names; pos; ++pos)
    pages[page++] = names[pos];
}

void read_directory(GCriticalSection &lock, ByteStream &stream, const GURL &base,
                    PageNames &pages, NameIndex &names, UrlIndex &urls)
{
  GCriticalSectionLock guard(&lock);
  read_page_names(stream, pages);
  for (int i = 0; i < pages.size(); ++i)
    index_page(names, urls, base, pages[i], i);
}

#ifndef NEED_DECODER_ONLY
void write_page_names(GCriticalSection &lock, ByteStream &stream, const PageNames &pages)
{
  GCriticalSectionLock guard(&lock);
  for (int i = 0; i < pages.size(); ++i)
    {
      const char *name = pages[i];
      stream.writall(name, pages[i].length());
      stream.writall("\n", 1);
    }
}

void remove_page(GCriticalSection &lock, PageNames &pages, int number)
{
  GCriticalSectionLock guard(&lock);
  const int count = pages.size();
  if (number < 0 || number >= count)
    G_THROW( ERR_MSG("DjVuNavDir.bad_page") );
  for (int i = number; i < count - 1; ++i)
    pages[i] = pages[i + 1];
  pages.resize(count - 2);
}
#endif

void insert_name(GCriticalSection &lock, const GURL &base, PageNames &pages,
                 NameIndex &names, UrlIndex &urls, int where, const char *name)
{
  GCriticalSectionLock guard(&lock);
  const int count = pages.size();
  if (where < 0)
    where = count;
  pages.resize(count);
  for (int i = count; i > where; --i)
    pages[i] = pages[i - 1];
  pages[where] = name;
  index_page(names, urls, base, name, where);
}

GUTF8String name_at(GCriticalSection &lock, const PageNames &names, int page)
{
  GCriticalSectionLock guard(&lock);
  if (page < 0)
    G_THROW( ERR_MSG("DjVuNavDir.neg_page") );
  if (page >= names.size())
    G_THROW( ERR_MSG("DjVuNavDir.large_page") );
  return names[page];
}

GURL url_at(GCriticalSection &lock, const DjVuNavDir &directory, int page, const GURL &base)
{
  GCriticalSectionLock guard(&lock);
  return page_url(directory.page_to_name(page), base);
}
} // namespace

DjVuNavDir::DjVuNavDir(const GURL &dirURL)
{
  check_directory_url(dirURL);
  baseURL = dirURL.base();
}

DjVuNavDir::DjVuNavDir(ByteStream &stream, const GURL &dirURL)
{
  check_directory_url(dirURL);
  baseURL = GURL(dirURL).base();
  decode(stream);
}

void
DjVuNavDir::decode(ByteStream &stream)
{
  read_directory(lock, stream, baseURL, pages.names, lookup.by_name, lookup.by_url);
}

#ifndef NEED_DECODER_ONLY
void
DjVuNavDir::encode(ByteStream &stream)
{
  write_page_names(lock, stream, pages.names);
}
#endif

int
DjVuNavDir::get_pages_num(void) const
{
  return pages.size(lock);
}

int
DjVuNavDir::name_to_page(const char *name) const
{
  return find_page(lock, lookup.by_name, name);
}

int
DjVuNavDir::url_to_page(const GURL &url) const
{
  return find_page(lock, lookup.by_url, url);
}

GUTF8String
DjVuNavDir::page_to_name(int page) const
{
  return name_at(lock, pages.names, page);
}

GURL
DjVuNavDir::page_to_url(int page) const
{
  return url_at(lock, *this, page, baseURL);
}

void
DjVuNavDir::insert_page(int where, const char *name)
{
  insert_name(lock, baseURL, pages.names, lookup.by_name, lookup.by_url, where, name);
}

#ifndef NEED_DECODER_ONLY
void
DjVuNavDir::delete_page(int page_num)
{
  remove_page(lock, pages.names, page_num);
}
#endif

#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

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
// This has been heavily changed by Lizardtech.
// They decided to use URLs for everyting, including
// the most basic file access.  The URL class now is a unholy 
// mixture of code for syntactically parsing the urls (which it was)
// and file status code (only for local file: urls).

#include "GException.h"
#include "GOS.h"
#include "GURL.h"
#include "debug.h"

#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <math.h>
#include <string.h>

#ifdef _WIN32
# include <tchar.h>
# include <windows.h>
# include <direct.h>
#endif /* WIN32 */

// -- MAXPATHLEN
#ifndef MAXPATHLEN
# ifdef _MAX_PATH
#  define MAXPATHLEN _MAX_PATH
# else
#  define MAXPATHLEN 1024
# endif
#else
# if ( MAXPATHLEN < 1024 )
#  undef MAXPATHLEN
#  define MAXPATHLEN 1024
# endif
#endif

#if defined(UNIX) || defined(OS2)
# include <unistd.h>
# include <sys/types.h>
# include <sys/stat.h>
# include <errno.h>
# include <fcntl.h>
# include <pwd.h>
# include <stdio.h>
# ifdef AUTOCONF
#  ifdef TIME_WITH_SYS_TIME
#   include <sys/time.h>
#   include <time.h>
#  else
#   ifdef HAVE_SYS_TIME_H
#    include <sys/time.h>
#   else
#    include <time.h>
#   endif
#  endif
#  ifdef HAVE_DIRENT_H
#   include <dirent.h>
#   define NAMLEN(dirent) strlen((dirent)->d_name)
#  else
#   define dirent direct
#   define NAMLEN(dirent) (dirent)->d_namlen
#   ifdef HAVE_SYS_NDIR_H
#    include <sys/ndir.h>
#   endif
#   ifdef HAVE_SYS_DIR_H
#    include <sys/dir.h>
#   endif
#   ifdef HAVE_NDIR_H
#    include <ndir.h>
#   endif
#  endif
# else /* !AUTOCONF */ 
#  include <sys/time.h>
#  if defined(XENIX)
#   define USE_DIRECT
#   include <sys/ndir.h>
#  elif defined(OLDBSD)
#   define USE_DIRECT
#   include <sys/dir.h>
#  endif
#  ifdef USE_DIRECT
#   define dirent direct
#   define NAMLEN(dirent) (dirent)->d_namlen
#  else
#   include <dirent.h>
#   define NAMLEN(dirent) strlen((dirent)->d_name)
#  endif 
# endif /* !AUTOCONF */
#endif /* UNIX */

#ifdef macintosh
#include <unix.h>
#include <errno.h>
#include <unistd.h>
#endif


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif


static const char djvuopts[]="DJVUOPTS";
static const char localhost[]="file://localhost/";
static const char colon=':';
static const char dot='.';
static const char filespecslashes[] = "file://";
static const char filespec[] = "file:";
static const char slash='/';
static const char percent='%';
static const char localhostspec1[] = "//localhost/";
static const char localhostspec2[] = "///";
#if defined(UNIX)
  static const char tilde='~';
  static const char root[] = "/";
#elif defined(_WIN32) || defined(OS2)
  static const char root[] = "\\";
  static const char backslash='\\';  
#elif defined(macintosh)
  static const char nillchar=0;
  static char const * const root = &nillchar; 
#else
#error "Define something here for your operating system"
#endif


static const int
pathname_start(const GUTF8String &url, const int protolength);

// hexval --
// -- Returns the hexvalue of a character.
//    Returns -1 if illegal;

static int 
hexval(char c)
{
  return ((c>='0' && c<='9')
    ?(c-'0')
    :((c>='A' && c<='F')
      ?(c-'A'+10)
      :((c>='a' && c<='f')
        ?(c-'a'+10):(-1))));
}


static bool
is_argument(const char * start)
      // Returns TRUE if 'start' points to the beginning of an argument
      // (either hash or CGI)
{
   // return (*start=='#' || *start=='?' || *start=='&' || *start==';');
   return (*start=='#' || *start=='?' );
}

static bool
is_argument_sep(const char * start)
      // Returns TRUE if 'start' points to the beginning of an argument
      // (either hash or CGI)
{
   return (*start=='&')||(*start == ';');
}

void
GURL::convert_slashes(void)
{
   GUTF8String xurl(get_string());
#if defined(_WIN32)
   const int protocol_length=protocol(xurl).length();
   for(char *ptr=(xurl.getbuf()+protocol_length);*ptr;ptr++)
     if(*ptr == backslash)
       *ptr=slash;
   url=xurl;
#endif
}

static void
collapse(char * ptr, const int chars)
      // Will remove the first 'chars' chars from the string and
      // move the rest toward the beginning. Will take into account
      // string length
{
   const int length=strlen(ptr);
   const char *srcptr=ptr+((chars>length)?length:chars);
   while((*(ptr++) = *(srcptr++)))
     EMPTY_LOOP;
}

#if defined(_WIN32) || defined(OS2)
static void
normalize_drive(const GUTF8String &url, char *&buffer, GPBuffer<char> &storage, char *&start)
{
  if (url.cmp(filespec, sizeof(filespec)-1))
    return;
  int offset = 1;
  if (start[0] == slash && !url.cmp("file:////", sizeof("file:////")-1))
    {
      collapse(start, 1);
      offset = 0;
    }
  for (char *ptr = start + offset; (ptr = strchr(ptr, slash)); )
    {
      ++ptr;
      if (isalpha((unsigned char)ptr[0]) && ptr[1] == colon && ptr[2] == slash)
        {
          GUTF8String drive_path(ptr);
          storage.resize(strlen(ptr) + sizeof(localhost));
          strcpy(buffer, localhost);
          strcat(buffer, drive_path);
          start = buffer + sizeof(localhost);
          ptr = start + 1;
        }
    }
}
#endif

static char *
previous_separator(char *start, char *end)
{
  while (end > start)
    if (*--end == slash)
      return end;
  return 0;
}

static void
resolve_url_parents(char *start)
{
  char *ptr;
  while ((ptr = strstr(start, "/../")) && ptr > start)
    {
      char *parent = previous_separator(start, ptr);
      if (!parent)
        break;
      collapse(parent, ptr - parent + 3);
    }
  size_t len = strlen(start);
  if (len >= 2 && !strcmp(start + len - 2, "/."))
    start[--len] = 0;
  if (len >= 3 && !strcmp(start + len - 3, "/.."))
    {
      char *parent = previous_separator(start, start + len - 3);
      if (parent)
        parent[1] = 0;
    }
}

static GUTF8String
normalize_url_path(GUTF8String &xurl, int offset)
{
  // Eats parts like ./ or ../ or ///
  char * buffer;
  GPBuffer<char> gbuffer(buffer,xurl.length()+1);
  strcpy(buffer, (const char *)xurl);
   
  // Find start point
  char * start=buffer+offset;

  // Find end of the url (don't touch arguments)
  char * ptr;
  GUTF8String args;
  for(ptr=start;*ptr;ptr++)
  {
    if (is_argument(ptr))
    {
      args=ptr;
      *ptr=0;
      break;
    }
  }

  // Eat multiple slashes
  for(;(ptr=strstr(start, "////"));collapse(ptr, 3))
    EMPTY_LOOP;
  for(;(ptr=strstr(start, "//"));collapse(ptr, 1))
    EMPTY_LOOP;
  // Convert /./ stuff into plain /
  for(;(ptr=strstr(start, "/./"));collapse(ptr, 2))
    EMPTY_LOOP;
#if defined(_WIN32) || defined(OS2)
  normalize_drive(xurl, buffer, gbuffer, start);
#endif
  resolve_url_parents(start);

  // Done. Copy the buffer back into the URL and add arguments.
  xurl=buffer;
  return (xurl+args);
}


GUTF8String
GURL::beautify_path(GUTF8String xurl)
{
  return normalize_url_path(xurl, pathname_start(xurl, protocol(xurl).length()));
}

void
GURL::beautify_path(void)
{
  url=beautify_path(get_string());
}

// Local file URLs need a filename round trip. Leave the arguments out of
// the conversion and preserve the failed state even when throwing.
static void
validate_url(const GURL &source, GUTF8String &url, bool &valid, bool nothrow)
{
  const GUTF8String proto = source.protocol();
  if (proto.length() < 2)
    {
      valid = false;
      if (!nothrow)
        G_THROW( ERR_MSG("GURL.no_protocol") "\t"+url);
      return;
    }
  if (proto != "file" || url[5] != slash ||
      (url[6] == slash && url.cmp(localhost, sizeof(localhost))))
    return;

  const char *start = url;
  const char *ptr = start;
  while (*ptr && !is_argument(ptr))
    ++ptr;
  const GUTF8String arguments(ptr);
  url = url.substr(0, ptr - start);
  const GUTF8String filename = source.UTF8Filename();
  if (!filename.length())
    {
      valid = false;
      if (!nothrow)
        G_THROW( ERR_MSG("GURL.fail_to_file") );
      return;
    }
  url = GURL::Filename::UTF8(filename).get_string();
  if (!url.length())
    {
      valid = false;
      if (!nothrow)
        G_THROW( ERR_MSG("GURL.fail_to_URL") );
      return;
    }
  url += arguments;
}

void
GURL::init(const bool nothrow)
{
  GCriticalSectionLock lock(&class_lock);
  // Accessors used during validation must not re-enter init().
  validurl = true;
  if (!url.length())
    return;
  validate_url(*this, url, validurl, nothrow);
  if (!validurl)
    return;
  convert_slashes();
  beautify_path();
  parse_cgi_args();
}

GURL::GURL(void) 
  : validurl(false) 
{
}

GURL::GURL(const char * url_in) 
  : url(url_in ? url_in : ""), validurl(false)
{
}

GURL::GURL(const GUTF8String & url_in)
  : url(url_in), validurl(false)
{
}

GURL::GURL(const GNativeString & url_in)
  : url(url_in.getNative2UTF8()), validurl(false)
{
#if defined(_WIN32) || defined(OS2)
  if(is_valid() && is_local_file_url())
  {
    GURL::Filename::UTF8 xurl(UTF8Filename());
    url=xurl.get_string(true);
    validurl=false;
  }
#endif
}

GURL::GURL(const GURL & url_in)
  : validurl(false)
{
  if(url_in.is_valid())
  {
    url=url_in.get_string();
    init();
  }else
  {
    url=url_in.url;
  }
}

GURL &
GURL::operator=(const GURL & url_in)
{
   GCriticalSectionLock lock(&class_lock);
   if(url_in.is_valid())
   {
     url=url_in.get_string();
     init(true);
   }else
   {
     url=url_in.url;
     validurl=false;
   }
   return *this;
}

GUTF8String
GURL::protocol(const GUTF8String& url)
{
  const char * const url_ptr=url;
  const char * ptr=url_ptr;
  for(char c=*ptr;
      c && isascii(c) && (isalnum(c) || c == '+' || c == '-' || c == '.');
      c=*(++ptr)) EMPTY_LOOP;
  if (ptr[0]==colon && ptr[1]=='/' && ptr[2]=='/')
    return GUTF8String(url_ptr, ptr-url_ptr);
  return GUTF8String();
}

GUTF8String
GURL::hash_argument(void) const
      // Returns the HASH argument (anything after '#' and before '?')
{
   const GUTF8String xurl(get_string());

   bool found=false;
   GUTF8String arg;

         // Break if CGI argument is found
   for(const char * start=xurl;*start&&(*start!='?');start++)
   {
      if (found)
      {
         arg+=*start;
      }else
      {
         found=(*start=='#');
      }
   }
   return decode_reserved(arg);
}

void
GURL::set_hash_argument(const GUTF8String &arg)
{
   const GUTF8String xurl(get_string());

   GUTF8String new_url;
   bool found=false;
   const char * ptr;
   for(ptr=xurl;*ptr;ptr++)
   {
      if (is_argument(ptr))
      {
         if (*ptr!='#')
         {
           break;
         }
         found=true;
      } else if (!found)
      {
         new_url+=*ptr;
      }
   }

   url=new_url+"#"+GURL::encode_reserved(arg)+ptr;
}

namespace {
using Arguments = DArray<GUTF8String>;

void resize_arguments(Arguments &names, Arguments &values, int count)
{
  names.resize(count - 1);
  values.resize(count - 1);
}

void append_argument(Arguments &names, Arguments &values,
                     const GUTF8String &name, const GUTF8String &value)
{
  const int index = names.size();
  resize_arguments(names, values, index + 1);
  names[index] = name;
  values[index] = value;
}

// Locate separators before decoding so escaped '&', ';' and '=' remain data.
void parse_arguments(const GUTF8String &url, Arguments &names, Arguments &values)
{
  names.empty();
  values.empty();
  const char *query = strchr(url, '?');
  if (!query)
    return;
  const char *start = query + 1;
  while (*start)
    {
      GUTF8String argument;
      while (*start && !is_argument_sep(start))
        argument += *start++;
      if (*start)
        ++start;
      if (!argument.length())
        continue;
      const char *text = argument;
      const char *equal = strchr(text, '=');
      const GUTF8String name = equal ? GUTF8String(text, equal - text) : argument;
      const GUTF8String value = equal ? GUTF8String(equal + 1) : GUTF8String();
      append_argument(names, values, GURL::decode_reserved(name), GURL::decode_reserved(value));
    }
}

GUTF8String format_arguments(const GUTF8String &url, const Arguments &names,
                            const Arguments &values)
{
  const char *text = url;
  const char *query = strchr(text, '?');
  GUTF8String result(text, query ? query - text : strlen(text));
  for (int i = 0; i < names.size(); ++i)
    {
      result += (i ? "&" : "?") + GURL::encode_reserved(names[i]);
      const GUTF8String value = GURL::encode_reserved(values[i]);
      if (value.length())
        result += "=" + value;
    }
  return result;
}

// The first marker starts the DjVu suffix. A final marker is distinct
// from a missing one when appending or removing options.
int options_marker(const Arguments &names)
{
  for (int i = 0; i < names.size(); ++i)
    if (names[i].upcase() == djvuopts)
      return i;
  return -1;
}

int argument_count(const Arguments &names)
{
  return names.size();
}

int option_count(const Arguments &names)
{
  const int marker = options_marker(names);
  return marker < 0 ? 0 : argument_count(names) - marker - 1;
}

GUTF8String argument_at(const Arguments &items, int index)
{
  return index < items.size() ? items[index] : GUTF8String();
}

GUTF8String option_at(const Arguments &names, const Arguments &items, int index)
{
  const int count = option_count(names);
  if (index < 0 || index >= count)
    return GUTF8String();
  return items[names.size() - count + index];
}

Arguments options(const Arguments &names, const Arguments &items)
{
  Arguments result;
  const int count = option_count(names);
  if (count)
    {
      result.resize(count - 1);
      const int first = items.size() - count;
      for (int i = 0; i < count; ++i)
        result[i] = items[first + i];
    }
  return result;
}

void clear_query(GUTF8String &url, Arguments &names, Arguments &values)
{
  names.empty();
  values.empty();
  const char *text = url;
  const char *query = strchr(text, '?');
  if (query)
    url.setat(query - text, 0);
}

void clear_options(Arguments &names, Arguments &values)
{
  const int marker = options_marker(names);
  if (marker >= 0)
    resize_arguments(names, values, marker);
}

void add_option(Arguments &names, Arguments &values,
                const GUTF8String &name, const char *value)
{
  if (options_marker(names) < 0)
    append_argument(names, values, djvuopts, GUTF8String());
  append_argument(names, values, name, value);
}
} // namespace

void
GURL::parse_cgi_args(void)
{
  if (!validurl)
    init();
  GCriticalSectionLock lock(&class_lock);
  parse_arguments(url, cgi_name_arr, cgi_value_arr);
}

void
GURL::store_cgi_args(void)
{
  if (!validurl)
    init();
  GCriticalSectionLock lock(&class_lock);
  url = format_arguments(url, cgi_name_arr, cgi_value_arr);
}

int
GURL::cgi_arguments(void) const
{
  if (!validurl)
    const_cast<GURL *>(this)->init();
  return argument_count(cgi_name_arr);
}

int
GURL::djvu_cgi_arguments(void) const
{
  if (!validurl)
    const_cast<GURL *>(this)->init();
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  return option_count(cgi_name_arr);
}

GUTF8String
GURL::cgi_name(int num) const
{
  if (!validurl)
    const_cast<GURL *>(this)->init();
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  return argument_at(cgi_name_arr, num);
}

GUTF8String
GURL::cgi_value(int num) const
{
  if (!validurl)
    const_cast<GURL *>(this)->init();
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  return argument_at(cgi_value_arr, num);
}

GUTF8String
GURL::djvu_cgi_name(int num) const
{
  if (!validurl)
    const_cast<GURL *>(this)->init();
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  return option_at(cgi_name_arr, cgi_name_arr, num);
}

GUTF8String
GURL::djvu_cgi_value(int num) const
{
  if (!validurl)
    const_cast<GURL *>(this)->init();
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  return option_at(cgi_name_arr, cgi_value_arr, num);
}

DArray<GUTF8String>
GURL::cgi_names(void) const
{
  if (!validurl)
    const_cast<GURL *>(this)->init();
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  return cgi_name_arr;
}

DArray<GUTF8String>
GURL::cgi_values(void) const
{
  if (!validurl)
    const_cast<GURL *>(this)->init();
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  return cgi_value_arr;
}

DArray<GUTF8String>
GURL::djvu_cgi_names(void) const
{
  if (!validurl)
    const_cast<GURL *>(this)->init();
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  return options(cgi_name_arr, cgi_name_arr);
}

DArray<GUTF8String>
GURL::djvu_cgi_values(void) const
{
  if (!validurl)
    const_cast<GURL *>(this)->init();
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  return options(cgi_name_arr, cgi_value_arr);
}

void
GURL::clear_all_arguments(void)
{
   clear_hash_argument();
   clear_cgi_arguments();
}

void
GURL::clear_hash_argument(void)
      // Clear anything after first '#' and before the following '?'
{
   if(!validurl) init();
   GCriticalSectionLock lock(&class_lock);
   bool found=false;
   GUTF8String new_url;
   for(const char * start=url;*start;start++)
   {
         // Break on first CGI arg.
      if (*start=='?')
      {
         new_url+=start;
         break;
      }

      if (!found)
      { 
        if (*start=='#')
          found=true;
        else
          new_url+=*start;
      }
   }
   url=new_url;
}

void
GURL::clear_cgi_arguments(void)
{
  if (!validurl)
    init();
  GCriticalSectionLock lock(&class_lock);
  clear_query(url, cgi_name_arr, cgi_value_arr);
}

void
GURL::clear_djvu_cgi_arguments(void)
{
  if (!validurl)
    init();
  GCriticalSectionLock lock(&class_lock);
  clear_options(cgi_name_arr, cgi_value_arr);
  store_cgi_args();
}

void
GURL::add_djvu_cgi_argument(const GUTF8String &name, const char *value)
{
  if (!validurl)
    init();
  GCriticalSectionLock lock(&class_lock);
  add_option(cgi_name_arr, cgi_value_arr, name, value);
  store_cgi_args();
}

bool
GURL::is_local_file_url(void) const
{
   if(!validurl) const_cast<GURL *>(this)->init();
   GCriticalSectionLock lock((GCriticalSection *) &class_lock);
   return (protocol()=="file" && url[5]==slash);
}

static const int
pathname_start(const GUTF8String &url, const int protolength)
{
  const int length=url.length();
  int retval=0;
  if(protolength+1<length)
  {
    retval=url.search(slash,((url[protolength+1] == '/')
      ?((url[protolength+2] == '/')?(protolength+3):(protolength+2))
      :(protolength+1)));
  }
  return (retval>0)?retval:length;
}

GUTF8String
GURL::pathname(void) const
{
  return (is_local_file_url())
    ?GURL::encode_reserved(UTF8Filename()) 
    :url.substr(pathname_start(url,protocol().length()),(unsigned int)(-1));
}

static GURL
parent_url(const GUTF8String &xurl, int protocol_length)
{
   const char * const url_ptr=xurl;
   const char * ptr, * xslash;
   ptr=xslash=url_ptr+protocol_length+1;
   if(xslash[0] == '/')
   {
     xslash++;
     if(xslash[0] == '/')
       xslash++;
     for(ptr=xslash;ptr[0] && !is_argument(ptr);ptr++)
     {
       if ((ptr[0]==slash)&&ptr[1]&&!is_argument(ptr+1))
        xslash=ptr;
     }
     if(xslash[0] != '/')
     {
       xslash=ptr;
     }
   }
   return GURL::UTF8(GUTF8String(xurl,(int)(xslash-url_ptr))+"/"+ptr);
}

GURL
GURL::base(void) const
{
  const GUTF8String xurl(get_string());
  return parent_url(xurl, protocol(xurl).length());
}

bool
GURL::operator==(const GURL & gurl2) const
{
  const GUTF8String g1(get_string());
  const GUTF8String g2(gurl2.get_string());
  const char *s1 = (const char*)g1;
  const char *s2 = (const char*)g2;
  int n1=0;
  int n2=0;
  while (s1[n1] && !is_argument(s1+n1))
    n1 += 1;
  while (s2[n2] && !is_argument(s2+n2))
    n2 += 1;
  if (n1 == n2)
    return !strcmp(s1+n1,s2+n2) && !strncmp(s1,s2,n1);
  if (n1 == n2+1 && s1[n2]=='/')
    return !strcmp(s1+n1,s2+n2) && !strncmp(s1,s2,n2);
  if (n2 == n1+1 && s2[n1]=='/')
    return !strcmp(s1+n1,s2+n2) && !strncmp(s1,s2,n1);    
  return false;
}

GUTF8String
GURL::name(void) const
{
   if(!validurl)
     const_cast<GURL *>(this)->init();
   GUTF8String retval;
   if(!is_empty())
   {
     const GUTF8String xurl(url);
     const int protocol_length=protocol(xurl).length();
     const char * ptr, * xslash=(const char *)xurl+protocol_length-1;
     for(ptr=(const char *)xurl+protocol_length;
       *ptr && !is_argument(ptr);ptr++)
	 {
       if (*ptr==slash)
          xslash=ptr;
	 }
     retval=GUTF8String(xslash+1, ptr-xslash-1);
   }
   return retval;
}

GUTF8String
GURL::fname(void) const
{
   if(!validurl)
     const_cast<GURL *>(this)->init();
   return decode_reserved(name());
}

GUTF8String
GURL::extension(void) const
{
   if(!validurl)
     const_cast<GURL *>(this)->init();
   GUTF8String xfilename=name();
   GUTF8String retval;

   for(int i=xfilename.length()-1;i>=0;i--)
   {
      if (xfilename[i]=='.')
      {
         retval=(const char*)xfilename+i+1;
         break;
      }
   } 
   return retval;
}

static GUTF8String
unescape_octets(const char *url, size_t length)
{
  char *res;
  GPBuffer<char> gres(res, length + 1);
  char *r=res;
  for(const char * ptr=url;*ptr;++ptr,++r)
  {
    if (*ptr!=percent)
    {
      r[0]=*ptr;
    }else
    {
      int c1,c2;
      if ( ((c1=hexval(ptr[1]))>=0)
        && ((c2=hexval(ptr[2]))>=0) )
      {
        r[0]=(c1<<4)|c2;
        ptr+=2;
      } else
      {
        r[0]=*ptr;
      }
    }
  }
  r[0]=0;
  GUTF8String result(res);
  if (!result.is_valid())
    result = GNativeString(res);
  return result;
}

GUTF8String
GURL::decode_reserved(const GUTF8String &gurl)
{
  return unescape_octets(gurl, gurl.length());
}

static bool
is_unreserved_octet(unsigned char c)
{
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') || strchr("$-_.+!*'(),~:=", c);
}

static GUTF8String
escape_octets(const char *s)
{
  // Potentially unsafe characters (cf. RFC1738 and RFC1808)
  static const char hex[] = "0123456789ABCDEF";
  
  unsigned char *retval;
  GPBuffer<unsigned char> gd(retval,strlen(s)*3+1);
  unsigned char *d=retval;
  for (; *s; s++,d++)
  {
    // Convert directory separator to slashes
#if defined(_WIN32) || defined(OS2)
    if (*s == backslash || *s== slash)
#else
#ifdef macintosh
    if (*s == colon )
#else
#ifdef UNIX
    if (*s == slash )
#else
#error "Define something here for your operating system"
#endif  
#endif
#endif
    {
      *d = slash; 
      continue;
    }
    unsigned char const ss=(unsigned char const)(*s);
    // WARNING: Whenever you modify this conversion code,
    // make sure, that the following functions are in sync:
    //   encode_reserved()
    //   decode_reserved()
    //   url_to_filename()
    //   filename_to_url()
    // unreserved characters
    if (is_unreserved_octet(ss))
    {
      *d = ss;
      continue;
    }
    // escape sequence
    d[0] = percent;
    d[1] = hex[ (ss >> 4) & 0xf ];
    d[2] = hex[ (ss) & 0xf ];
    d+=2;
  }
  *d = 0;
  return retval;
}

GUTF8String
GURL::encode_reserved(const GUTF8String &gs)
{
  return escape_octets(gs);
}

// -------------------------------------------
// Functions for converting filenames and urls
// -------------------------------------------

static GUTF8String
url_from_UTF8filename(const GUTF8String &gfilename)
{
  if(GURL::UTF8(gfilename).is_valid())
  {
    DEBUG_MSG("Debug: URL as Filename: " << gfilename << "\n");
  } 
  const char *filename=gfilename;
  if(filename && (unsigned char)filename[0] == (unsigned char)0xEF
     && (unsigned char)filename[1] == (unsigned char)0xBB 
     && (unsigned char)filename[2] == (unsigned char)0xBF)
  {
    filename+=3;
  }

  // Special case for blank pages
  if(!filename || !filename[0])
  {
    return GUTF8String();
  } 

  // Normalize file name to url slash-and-escape syntax
  GUTF8String oname=GURL::expand_name(filename);
  GUTF8String nname=GURL::encode_reserved(oname);

  // Preprend "file://" to file name. If file is on the local
  // machine, include "localhost".
  GUTF8String url=filespecslashes;
  const char *cnname=nname;
  if (cnname[0] == slash)
  {
    if (cnname[1] == slash)
    {
      url += cnname+2;
    }else
    {
      url = localhost + nname;
    }
  }else
  {
    url += (localhostspec1+2) + nname;
  }
  return url;
}

GUTF8String 
GURL::get_string(const bool nothrow) const
{
  if(!validurl)
    const_cast<GURL *>(this)->init(nothrow);
  return url;
}

// -- Returns a url for accessing a given file.
//    If useragent is not provided, standard url will be created,
//    but will not be understood by some versions if IE.
GUTF8String 
GURL::get_string(const GUTF8String &useragent) const
{
  if(!validurl)
    const_cast<GURL *>(this)->init();
  GUTF8String retval(url);
  if(is_local_file_url()&&useragent.length())
  {
    if(useragent.search("MSIE") >= 0 || useragent.search("Microsoft")>=0)
    {
      retval=filespecslashes + expand_name(UTF8Filename());
    }
  }
  return retval;
}

GURL::UTF8::UTF8(const GUTF8String &xurl)
: GURL(xurl) {}

GURL::UTF8::UTF8(const GUTF8String &xurl,const GURL &codebase)
: GURL(xurl,codebase) {}

GURL::GURL(const GUTF8String &xurl,const GURL &codebase)
  : validurl(false)
{
  if(GURL(xurl).is_valid())
    {
      url=xurl;
    }
  else
    {
      // split codebase
      const char *buffer = codebase;
      GUTF8String all(buffer);
      GUTF8String suffix;
      GUTF8String path;
      GUTF8String prefix;
      const int protocol_length=GURL::protocol(all).length();
      const char *start = buffer + pathname_start(all,protocol_length);
      if (start > buffer)
        prefix = GUTF8String(buffer, start-buffer);
      const char *ptr = start;
      while (*ptr && !is_argument(ptr))
        ptr++;
      if (*ptr)
        suffix = GUTF8String(ptr);
      if (ptr > start)
        path = GUTF8String(start, ptr-start);
      // append xurl to path
      const char *c = xurl;
      if(c[0] == slash)
        path = GURL::encode_reserved(xurl);
      else
        path = path + GUTF8String(slash)+GURL::encode_reserved(xurl);
      // construct url
      url = beautify_path(prefix + path + suffix);
    }
}

GURL::Native::Native(const GNativeString &xurl)
: GURL(xurl) {}

GURL::Native::Native(const GNativeString &xurl,const GURL &codebase)
: GURL(xurl,codebase) {}

GURL::GURL(const GNativeString &xurl,const GURL &codebase)
  : validurl(false)
{
  GURL retval(xurl.getNative2UTF8(),codebase);
  if(retval.is_valid())
  {
#if defined(_WIN32)
    // Hack for IE to change \\ to /
    if(retval.is_local_file_url())
    {
      GURL::Filename::UTF8 retval2(retval.UTF8Filename());
      url=retval2.get_string(true);
      validurl=false;
    }else
#endif // WIN32
    {
      url=retval.get_string(true);
      validurl=false;
    }
  }
}

GURL::Filename::Filename(const GNativeString &gfilename)
{
  url=url_from_UTF8filename(gfilename.getNative2UTF8());
}

GURL::Filename::Native::Native(const GNativeString &gfilename)
: GURL::Filename(gfilename) {}

GURL::Filename::Filename(const GUTF8String &gfilename)
{
  url=url_from_UTF8filename(gfilename);
}

GURL::Filename::UTF8::UTF8(const GUTF8String &gfilename)
: GURL::Filename(gfilename) {}

#if !defined(macintosh)
static bool
has_drive_authority(const char *path)
{
  // file://C:/path and the older file://C|/path spelling.
  return strlen(path) > 4 && path[0] == slash && path[1] == slash &&
         isalpha((unsigned char)path[2]) && (path[3] == colon || path[3] == '|') &&
         path[4] == slash;
}
#endif

static const char *
local_file_path(const char *path)
{
#if defined(macintosh)
  while (*path == slash)
    ++path;
  if (!GStringRep::cmp(localhost, path, sizeof(localhost)-1))
    path += sizeof(localhost)-1;
  while (*path == slash)
    ++path;
#else
  if (!GStringRep::cmp(localhostspec1, path, sizeof(localhostspec1)-1))
    return path + sizeof(localhostspec1)-1;
  if (!GStringRep::cmp(localhostspec2, path, sizeof(localhostspec2)-1))
    return path + sizeof(localhostspec2)-1;
  if (has_drive_authority(path))
    return path + 2;
  if (strlen(path) > 2 && path[0] == slash && path[1] != slash)
    return path + 1;
#endif
  return path;
}

// filename --
// -- Applies heuristic rules to convert a url into a valid file name.  
//    Returns a simple basename in case of failure.
static GUTF8String
filename_from_url(const GUTF8String &decoded)
{
  GUTF8String retval;
  const char *url_ptr = decoded;

  // All file urls are expected to start with filespec which is "file:"
  if (GStringRep::cmp(filespec, url_ptr, sizeof(filespec)-1))  //if not
    return GOS::basename(url_ptr);
  url_ptr += sizeof(filespec)-1;

  url_ptr = local_file_path(url_ptr);

  // Check if we are finished
#if defined(macintosh)
  {
    char *l_url;
    GPBuffer<char> gl_url(l_url,strlen(url_ptr)+1);
    const char *s;
    char *r;
    for ( s=url_ptr,r=l_url; *s; s++,r++)
    {
      *r=(*s == slash)?colon:*s;
    }
    *r=0;
    retval = GURL::expand_name(l_url,root);
  }
#else  
  retval = GURL::expand_name(url_ptr,root);
#endif

#if defined(_WIN32) || defined(OS2)
  if (url_ptr[0] && url_ptr[1]=='|' && url_ptr[2]== slash)
  {
    if ((url_ptr[0]>='a' && url_ptr[0]<='z')
        || (url_ptr[0]>='A' && url_ptr[0]<='Z'))
    {
	GUTF8String drive;
	drive.format("%c%c%c", url_ptr[0],colon,backslash);
	retval = GURL::expand_name(url_ptr+3, drive);
    }
  }
#endif
  return retval;
}

GUTF8String
GURL::UTF8Filename(void) const
{
  return is_empty() ? GUTF8String() : filename_from_url(decode_reserved(url));
}

GNativeString 
GURL::NativeFilename(void) const
{
  return UTF8Filename().getUTF82Native();
}

namespace {
enum class PathKind { missing, file, directory };

PathKind local_path_kind(const GURL &url)
{
  if (!url.is_local_file_url())
    return PathKind::missing;
#if defined(UNIX) || defined(macintosh) || defined(OS2)
  struct stat buf;
  if (::stat(url.NativeFilename(), &buf))
    return PathKind::missing;
  return (buf.st_mode & S_IFDIR) ? PathKind::directory : PathKind::file;
#elif defined(_WIN32)
  GUTF8String filename(url.UTF8Filename());
  if(filename.length() >= MAX_PATH)
    {
      if(!filename.cmp("\\\\",2))
        filename="\\\\?\\UNC"+filename.substr(1,-1);
      else
        filename="\\\\?\\"+filename;
    }
  wchar_t *wfilename;
  const size_t wfilename_size=filename.length()+1;
  GPBuffer<wchar_t> gwfilename(wfilename,wfilename_size);
  filename.ncopy(wfilename,wfilename_size);
  DWORD dwAttrib;
  dwAttrib = GetFileAttributesW(wfilename);
  if((dwAttrib|1) == 0xFFFFFFFF)
      dwAttrib = GetFileAttributesA(url.NativeFilename());
  if (dwAttrib == INVALID_FILE_ATTRIBUTES)
    return PathKind::missing;
  return (dwAttrib & FILE_ATTRIBUTE_DIRECTORY) ? PathKind::directory : PathKind::file;
#else
# error "Define something here for your operating system"
#endif
}

#if defined(S_IFLNK) && (defined(UNIX) || defined(macintosh))
void resolve_links(GURL &ret)
{
  int lnklen;
  char lnkbuf[MAXPATHLEN+1];
  struct stat buf;
  while ( (::stat(ret.NativeFilename(), &buf) >= 0) &&
          (buf.st_mode & S_IFLNK) &&
          ((lnklen = readlink(ret.NativeFilename(),lnkbuf,sizeof(lnkbuf))) > 0) )
    {
      lnkbuf[lnklen] = 0;
      GNativeString lnk(lnkbuf);
      ret = GURL(lnk, ret.base());
    }
}
#endif
} // namespace

bool
GURL::is_file(void) const
{
  return local_path_kind(*this) == PathKind::file;
}

bool
GURL::is_local_path(void) const
{
  return local_path_kind(*this) != PathKind::missing;
}

bool
GURL::is_dir(void) const
{
  return local_path_kind(*this) == PathKind::directory;
}

GURL
GURL::follow_symlinks(void) const
{
  GURL result = *this;
#if defined(S_IFLNK) && (defined(UNIX) || defined(macintosh))
  resolve_links(result);
#endif
  return result;
}

int
GURL::mkdir() const
{
  if(! is_local_file_url())
    return -1;
  int retval=0;
  const GURL baseURL=base();
  if (baseURL.get_string() != url && !baseURL.is_dir())
    retval = baseURL.mkdir();
  if(!retval)
    {
#if defined(UNIX)
      if (is_dir())
        retval = 0;
      else 
        retval = ::mkdir(NativeFilename(), 0755);
#elif defined(_WIN32)
      if (is_dir())
        retval = 0;
      else 
        retval = CreateDirectoryA(NativeFilename(), NULL);
#else
# error "Define something here for your operating system"
#endif
    }
  return retval;
}

// deletefile
// -- deletes a file or directory
  
int
GURL::deletefile(void) const
{
  int retval = -1;
  if(is_local_file_url())
    {
#if defined(UNIX)
      if (is_dir())
        retval = ::rmdir(NativeFilename());
      else
        retval = ::unlink(NativeFilename());
#elif defined(_WIN32)
      if (is_dir())
        retval = ::RemoveDirectoryA(NativeFilename());
      else
        retval = ::DeleteFile(NativeFilename());
#else
# error "Define something here for your operating system"
#endif
  }
  return retval;
}

static void
list_directory(const GURL &directory, GList<GURL> &retval)
{
#if defined(UNIX) || defined(OS2)
  DIR * dir=opendir(directory.NativeFilename());//MBCS cvt
  for(dirent *de=readdir(dir);de;de=readdir(dir))
  {
    const int len = NAMLEN(de);
    if (de->d_name[0]== dot  && len==1)
      continue;
    if (de->d_name[0]== dot  && de->d_name[1]== dot  && len==2)
      continue;
    retval.append(GURL::Native(de->d_name,directory));
  }
  closedir(dir);
#elif defined(_WIN32)
  GURL::UTF8 wildcard("*.*",directory);
  WIN32_FIND_DATA finddata;
  HANDLE handle = FindFirstFile(wildcard.NativeFilename(), &finddata);//MBCS cvt
  const GUTF8String gpathname=directory.pathname();
  const GUTF8String gbase=directory.base().pathname();
  if( handle != INVALID_HANDLE_VALUE)
  {
    do
    {
      GURL::UTF8 Entry(finddata.cFileName,directory);
      const GUTF8String gentry=Entry.pathname();
      if((gentry != gpathname) && (gentry != gbase))
        retval.append(Entry);
    } while( FindNextFile(handle, &finddata) );

    FindClose(handle);
  }
#else
# error "Define something here for your operating system"
#endif
}

GList<GURL>
GURL::listdir(void) const
{
  GList<GURL> entries;
  if (is_dir())
    list_directory(*this, entries);
  return entries;
}

static int
remove_entries(const GList<GURL> &entries, int timeout)
{
  int result = 0;
  for (GPosition pos = entries; pos && !result; ++pos)
    {
      const GURL &entry = entries[pos];
      if (entry.is_dir() && (result = entry.cleardir(timeout)) < 0)
        break;
      result = entry.deletefile();
      if (result < 0 && timeout > 0)
        {
          GOS::sleep(timeout);
          result = entry.deletefile();
        }
    }
  return result;
}

int
GURL::cleardir(const int timeout) const
{
  return is_dir() ? remove_entries(listdir(), timeout) : -1;
}

int
GURL::renameto(const GURL &newurl) const
{
  if (is_local_file_url() && newurl.is_local_file_url())
    return rename(NativeFilename(),newurl.NativeFilename());
  return -1;
}

#if defined(UNIX)
// Keep the home directory alive until the caller has resolved the base.
static void
expand_home(const char *&fname, const char *&from, GUTF8String &senv)
{
  if (fname && fname[0]==tilde)
  {
    int n;
    for(n=1;fname[n] && fname[n]!= slash;n++)
      EMPTY_LOOP;
    struct passwd *pw=0;
    if (n!=1)
    {
      GUTF8String user(fname+1, n-1);
      pw=getpwnam(user);
    }else if ((senv=GOS::getenv("HOME")).length())
    {
      from=(const char *)senv;
      fname = fname + n;
    }else if ((senv=GOS::getenv("LOGNAME")).length())
    {
      pw = getpwnam((const char *)senv.getUTF82Native());
    }else
    {
      pw=getpwuid(getuid());
    }
    if (pw)
    {
      senv=GNativeString(pw->pw_dir).getNative2UTF8();
      from = (const char *)senv;
      fname = fname + n;
    }
    for(;fname[0] == slash; fname++)
      EMPTY_LOOP;
  }
}

static char *
unix_parent(char *base, char *end)
{
  while (end > base + 1 && end[-1] == slash)
    --end;
  while (end > base + 1 && end[-1] != slash)
    --end;
  return end;
}

static void
append_unix_path(char *base, size_t maxlen, const char *name)
{
  char *end = base + strlen(base);
  while (name && *name)
    {
      while (*name == slash)
        ++name;
      const size_t size = strcspn(name, "/");
      const char *part = name;
      name += size;
      if (!size || (size == 1 && part[0] == dot))
        continue;
      if (size == 2 && part[0] == dot && part[1] == dot)
        {
          end = unix_parent(base, end);
          continue;
        }
      if (end == base || end[-1] != slash)
        *end++ = slash;
      if (size_t(end - base) + size > maxlen)
        G_THROW( ERR_MSG("GURL.big_name") );
      memcpy(end, part, size);
      end += size;
    }
  while (end > base + 1 && end[-1] == slash)
    --end;
  *end = 0;
}
#elif defined(_WIN32)
static bool
windows_separator(char c)
{
  return c == slash || c == backslash;
}

// Leave the relative suffix for append_windows_path. A single leading
// separator resets the current drive, two introduce a network path.
static const char *
windows_root(char *base, size_t maxlen, const char *name)
{
  if (windows_separator(name[0]))
    {
      if (windows_separator(name[1]))
        {
          base[0] = base[1] = backslash;
          base[2] = 0;
          return name;
        }
      base[3] = 0;
      return name + 1;
    }
  if (!name[0] || name[1] != colon)
    return name;
  if (!windows_separator(name[2]))
    {
      if (toupper((unsigned char)base[0]) != toupper((unsigned char)name[0]) || base[1] != colon)
        {
          char drive[] = {name[0], colon, dot, 0};
          char *leaf;
          GetFullPathName(drive, maxlen, base, &leaf);
          strcpy(base, (const char *)GUTF8String(base).getNative2UTF8());
        }
      return name + 2;
    }
  if (windows_separator(name[3]))
    {
      base[0] = base[1] = backslash;
      base[2] = 0;
      return name + 4;
    }
  base[0] = toupper((unsigned char)name[0]);
  base[1] = colon;
  base[2] = backslash;
  base[3] = 0;
  return name + 3;
}

static void
windows_parent(char *base)
{
  char *back = _tcsrchr(base, backslash);
  char *forward = _tcsrchr(base, slash);
  if (back && (!forward || back > forward))
    *back = 0;
  else if (forward)
    *forward = 0;
}

static void
append_windows_path(char *base, size_t maxlen, const char *name)
{
  char *end = base + strlen(base);
  while (*name)
    {
      while (windows_separator(*name))
        ++name;
      if (name[0] == dot && (!name[1] || windows_separator(name[1])))
        {
          ++name;
          continue;
        }
      if (name[0] == dot && name[1] == dot && (!name[2] || windows_separator(name[2])))
        {
          name += 2;
          windows_parent(base);
          end = base + strlen(base);
          continue;
        }
      if (end > base && !windows_separator(end[-1]))
        *end++ = backslash;
      while (*name && !windows_separator(*name))
        {
          if (end > base + maxlen)
            G_THROW( ERR_MSG("GURL.big_name") );
          *end++ = *name++;
        }
      *end = 0;
    }
}
#endif

// expand_name(filename[, fromdirname])
// -- returns the full path name of filename interpreted
//    relative to fromdirname.  Use current working dir when
//    fromdirname is null.
static void
expand_path(char *string_buffer, size_t maxlen, const char *fname, const char *from)
{
#if defined(UNIX)
  GUTF8String home;
  expand_home(fname, from, home);
  if (fname && fname[0] == slash)
    strcpy(string_buffer, root);
  else
    strcpy(string_buffer, from ? GURL::expand_name(from) : GOS::cwd());
  append_unix_path(string_buffer, maxlen, fname);
#elif defined(_WIN32)
  strcpy(string_buffer, from ? GURL::expand_name(from) : GOS::cwd());
  if (fname)
    append_windows_path(string_buffer, maxlen, windows_root(string_buffer, maxlen, fname));
#else
# error "Define something here for your operating system"
#endif
}

GUTF8String
GURL::expand_name(const GUTF8String &xfname, const char *from)
{
  GUTF8String retval;
  const size_t maxlen = xfname.length()*9 + MAXPATHLEN + 10;
  expand_path(retval.getbuf(maxlen), maxlen, xfname, from);
  return retval;
}

unsigned int
hash(const GURL & gurl)
{
  unsigned int retval;
  const GUTF8String s(gurl.get_string());
  const int len=s.length();
  if(len && (s[len-1] == '/')) // Don't include the trailing slash as part of the hash.
  {
	retval=hash(s.substr(0,len-1));
  }else
  {
    retval=hash(s);
  }
  return retval;
}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

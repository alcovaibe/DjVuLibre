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
// All these XML messages are Lizardtech innovations.

#include "DjVuMessage.h"
#include "GOS.h"
#include "XMLTags.h"
#include "ByteStream.h"
#include "GURL.h"
#include "debug.h"
#include <ctype.h>
#include <string.h>
#include <stddef.h>
#include <stdlib.h>
#ifdef _WIN32
# include <tchar.h>
# include <windows.h>
# include <winreg.h>
#endif
#ifdef UNIX
# include <unistd.h>
# include <pwd.h>
# include <sys/types.h>
#endif
#include <locale.h>
#ifndef LC_MESSAGES
# define LC_MESSAGES LC_ALL
#endif


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif

GUTF8String &
DjVuMessage::programname(void)
{
  static GUTF8String xprogramname;
  use_language();
  return xprogramname;
}

static const char namestring[]="name";
static const char srcstring[]="src";

static const char *failed_to_parse_XML=ERR_MSG("DjVuMessage.failed_to_parse_XML");
static const char bodystring[]="BODY";
static const char languagestring[]="LANGUAGE";
static const char headstring[]="HEAD";
static const char includestring[]="INCLUDE";
static const char messagestring[]="MESSAGE";
static const char localestring[]="locale";


// directory names for searching messages
#ifdef AUTOCONF
static const char DjVuDataDir[] = DIR_DATADIR "/djvu/osi";
#endif /* AUTOCONF */
static const char ModuleDjVuDir[] ="share/djvu/osi";
static const char ProfilesDjVuDir[] ="profiles";
static const char LocalDjVuDir[] =".DjVu";      // relative to ${HOME}
#ifdef LT_DEFAULT_PREFIX
static const char DjVuPrefixDir[] = LT_DEFAULT_PREFIX "/profiles";
#endif
#ifndef NDEBUG
static const char DebugModuleDjVuDir[] ="../TOPDIR/SRCDIR/profiles";
#endif
#ifdef _WIN32
static const char RootDjVuDir[] ="C:/Program Files/LizardTech/Profiles";
static const TCHAR registrypath[]= TEXT("Software\\LizardTech\\DjVu\\Profile Path");
#else
static const char RootDjVuDir[] ="/etc/DjVu/";  // global last resort
#endif

static const char DjVuEnv[] = "DJVU_CONFIG_DIR";

//  The name of the message file
static const char MessageFile[]="messages.xml";
static const char LanguageFile[]="languages.xml";

#ifdef _WIN32
static GURL
RegOpenReadConfig ( HKEY hParentKey )
{
  GURL retval;
  LPCTSTR path = registrypath;
  HKEY hKey = 0;
  if (RegOpenKeyEx(hParentKey, path, 0,
		   KEY_READ, &hKey) == ERROR_SUCCESS )
  {
    CHAR path[1024];
    CHAR *szPathValue = path;
    LPCSTR lpszEntry = "";
    DWORD dwCount = (sizeof(path)/sizeof(CHAR))-1;
    DWORD dwType;
    LONG lResult = RegQueryValueExA(hKey, lpszEntry, NULL,
			&dwType, (LPBYTE)szPathValue, &dwCount);
    RegCloseKey(hKey);
    if ((lResult == ERROR_SUCCESS))
    {
      szPathValue[dwCount] = 0;
      retval=GURL::Filename::Native(path);
    }
  } 
  return retval;
}

static GURL
GetModulePath( void )
{
  const GUTF8String cwd(GOS::cwd());
  CHAR path[1024];
  DWORD dwCount = (sizeof(path)/sizeof(CHAR))-1;
  GetModuleFileNameA(0, path, dwCount);
  GURL retval=GURL::Filename::Native(path).base();
  GOS::cwd(cwd);
  return retval;
}
#elif defined(UNIX)

static GList<GURL>
parsePATH(void)
{
  GList<GURL> retval;
  const char *path=getenv("PATH");
  if(path)
  {
    GNativeString p(path);
    int from=0;
    for(int to;(to=p.search(':',from))>0;from=to+1)
    {
      if(to > from)
      {
        retval.append(GURL::Filename::Native(p.substr(from,to-from)));
      }
    }
    if((from+1)<(int)p.length())
    {
      retval.append(GURL::Filename::Native(p.substr(from,-1)));
    }
  }
  return retval;
}

static GURL
GetModulePath( void )
{
 GURL retval;
 GUTF8String &xprogramname=DjVuMessage::programname();
 if(xprogramname.length())
 {
   if(xprogramname[1]=='/'
     ||!xprogramname.cmp("../",3)
     ||!xprogramname.cmp("./",2))
   {
     retval=GURL::Filename::UTF8(xprogramname);
   }
   if(retval.is_empty() || !retval.is_file())
   {
     GList<GURL> paths(parsePATH());
     GMap<GUTF8String,void *> pathMAP;
     for(GPosition pos=paths;pos;++pos)
     {
       retval=GURL::UTF8(xprogramname,paths[pos]);
       const GUTF8String path(retval.get_string());
       if(!pathMAP.contains(path))
       {
         if(retval.is_file())
           break;
         pathMAP[path]=0;
       }
     }
   }
   if (! retval.is_empty() )
     retval = retval.follow_symlinks();
   if (! retval.is_empty() )
     retval = retval.base();
 }
 return retval;
}
#endif

static void
appendPath(const GURL &url, 
           GMap<GUTF8String,void *> &map,
           GList<GURL> &list)
{
  if( !url.is_empty() && !map.contains(url.get_string()) )
    {
      map[url.get_string()]=0;
      list.append(url);
    }
}

#if defined(_WIN32) || defined(UNIX)
static void
module_paths(GMap<GUTF8String, void *> &seen, GList<GURL> &paths)
{
  GURL module(GetModulePath());
  if (module.is_empty() || !module.is_dir())
    return;
#if defined(UNIX) && !defined(AUTOCONF) && !defined(NDEBUG)
  appendPath(GURL::UTF8(DebugModuleDjVuDir, module), seen, paths);
#endif
  appendPath(module, seen, paths);
  // Search the module directory and three successive parents.
  for (int level = 0; level < 4; ++level)
    {
      if (level)
        module = module.base();
      appendPath(GURL::UTF8(ModuleDjVuDir, module), seen, paths);
      appendPath(GURL::UTF8(ProfilesDjVuDir, module), seen, paths);
    }
}
#endif

static void
profile_roots(GList<GURL> &paths)
{
  GMap<GUTF8String, void *> seen;
  const GUTF8String config = GOS::getenv(DjVuEnv);
  if (config.length())
    appendPath(GURL::Filename::UTF8(config), seen, paths);
#if defined(_WIN32) || defined(UNIX)
  module_paths(seen, paths);
#endif
#ifdef AUTOCONF
  appendPath(GURL::Filename::UTF8(DjVuDataDir), seen, paths);
#endif
#ifdef _WIN32
  appendPath(RegOpenReadConfig(HKEY_CURRENT_USER), seen, paths);
  appendPath(RegOpenReadConfig(HKEY_LOCAL_MACHINE), seen, paths);
#else
  GUTF8String home = GOS::getenv("HOME");
# if HAVE_GETPWUID
  if (!home.length())
    if (struct passwd *pw = getpwuid(getuid()))
      home = GNativeString(pw->pw_dir);
# endif
  if (home.length())
    appendPath(GURL::UTF8(LocalDjVuDir, GURL::Filename::UTF8(home)), seen, paths);
#endif
#ifdef LT_DEFAULT_PREFIX
  appendPath(GURL::Filename::UTF8(DjVuPrefixDir), seen, paths);
#endif
  appendPath(GURL::Filename::UTF8(RootDjVuDir), seen, paths);
}

typedef GMap<GUTF8String, GP<lt_XMLTags> > LocaleMap;

static void
read_locale_maps(const GList<GURL> &paths, GList<LocaleMap> &maps)
{
  for (GPosition pos = paths; pos; ++pos)
    {
      const GURL path = GURL::UTF8(LanguageFile, paths[pos]);
      if (!path.is_file())
        continue;
      const GP<lt_XMLTags> xml(lt_XMLTags::create(ByteStream::create(path, "rb")));
      const GPList<lt_XMLTags> body(xml->get_Tags(bodystring));
      GPosition first = body;
      if (!first || first != body.lastpos())
        G_THROW( ERR_MSG("XMLAnno.extra_body") );
      if (!body[first])
        G_THROW( ERR_MSG("XMLAnno.no_body") );
      LocaleMap map;
      lt_XMLTags::get_Maps(languagestring, localestring, body, map);
      maps.append(map);
    }
}

static GUTF8String
message_locale()
{
  GUTF8String locale = getenv("LANGUAGE");
  if (!locale)
    {
      const GUTF8String old(setlocale(LC_MESSAGES, 0));
      locale = setlocale(LC_MESSAGES, "");
      setlocale(LC_MESSAGES, (const char *)old);
    }
  return locale;
}

static void
locale_directories(const GList<GURL> &paths, const GUTF8String &subdir, GList<GURL> &result)
{
  for (GPosition pos = paths; pos; ++pos)
    {
      const GURL path = GURL::UTF8(subdir, paths[pos]);
      if (path.is_dir())
        result.append(path);
    }
}

static void
find_locale(const GUTF8String &locale, const GList<LocaleMap> &maps,
            const GList<GURL> &paths, GList<GURL> &result)
{
  // Try the complete name first, then strip modifier, encoding, region
  // and trailing description, each relative to the original name.
  static const char separators[] = " _.@";
  for (int i = sizeof(separators) - 1; i >= 0; --i)
    {
      const int length = separators[i] ? locale.search(separators[i]) : locale.length();
      if (length <= 0)
        continue;
      const GUTF8String key(locale, length);
      const GUTF8String lowercase("downcase^" + key.downcase());
      for (GPosition pos = maps; pos; ++pos)
        {
          const LocaleMap &map = maps[pos];
          GPosition entry = map.contains(key);
          if (!entry)
            entry = map.contains(lowercase);
          if (entry)
            {
              const GMap<GUTF8String, GUTF8String> &args = map[entry]->get_args();
              GPosition source = args.contains(srcstring);
              if (source)
                locale_directories(paths, args[source], result);
              return;
            }
        }
      locale_directories(paths, key, result);
    }
}

static void
collect_profile_paths(GList<GURL> &realpaths)
{
  GList<GURL> roots, localized;
  GList<LocaleMap> maps;
  profile_roots(roots);
  read_locale_maps(roots, maps);
  find_locale(message_locale(), maps, roots, localized);
  if (localized.isempty())
    find_locale("C", maps, roots, localized);

  GMap<GUTF8String, void *> seen;
  for (GPosition pos = localized; pos; ++pos)
    appendPath(localized[pos], seen, realpaths);
  for (GPosition pos = roots; pos; ++pos)
    appendPath(roots[pos], seen, realpaths);
}

GList<GURL>
DjVuMessage::GetProfilePaths(void)
{
  static bool first = true;
  static GList<GURL> realpaths;
  if (first)
    {
      // Loading a locale map can itself trigger a message lookup.
      first = false;
      collect_profile_paths(realpaths);
    }
  return realpaths;
}

static GUTF8String
getbodies(
  GList<GURL> &paths,
  const GUTF8String &MessageFileName,
  GPList<lt_XMLTags> &body, 
  GMap<GUTF8String, void *> & map )
{
  GUTF8String errors;
  bool isdone=false;
  GPosition firstpathpos=paths;
  for(GPosition pathpos=firstpathpos;!isdone && pathpos;++pathpos)
  {
    const GURL::UTF8 url(MessageFileName,paths[pathpos]);
    if(url.is_file())
    {
      map[MessageFileName]=0;
      GP<lt_XMLTags> gtags;
      {
        GP<ByteStream> bs=ByteStream::create(url,"rb");
        G_TRY
        {
          gtags=lt_XMLTags::create(bs);
        }
        G_CATCH(ex)
        {
          GUTF8String mesg(failed_to_parse_XML+("\t"+url.get_string()));
          if(errors.length())
          {
            errors+="\n"+mesg;
          }else
          {
            errors=mesg;
          }
          errors+="\n"+GUTF8String(ex.get_cause());
        }
        G_ENDCATCH;
      }
      if(gtags)
      {
        lt_XMLTags &tags=*gtags;
        GPList<lt_XMLTags> Bodies=tags.get_Tags(bodystring);
        if(! Bodies.isempty())
        {
          isdone=true;
          for(GPosition pos=Bodies;pos;++pos)
          {
            body.append(Bodies[pos]);
          }
        }
        GPList<lt_XMLTags> Head=tags.get_Tags(headstring);
        if(! Head.isempty())
        {
          isdone=true;
          GMap<GUTF8String, GP<lt_XMLTags> > includes;
          lt_XMLTags::get_Maps(includestring,namestring,Head,includes);
          for(GPosition pos=includes;pos;++pos)
          {
            const GUTF8String file=includes.key(pos);
            if(! map.contains(file))
            {
              GList<GURL> xpaths;
              xpaths.append(url.base());
              const GUTF8String err2(getbodies(xpaths,file,body,map));
              if(err2.length())
              {
                if(errors.length())
                {
                  errors+="\n"+err2;
                }else
                {
                  errors=err2;
                }
              }
            }
          }
        }
      }
    }
  }
  return errors;
}

static GUTF8String
parse(GMap<GUTF8String,GP<lt_XMLTags> > &retval)
{
  GUTF8String errors;
  GPList<lt_XMLTags> body;
  {
    GList<GURL> paths=DjVuMessage::GetProfilePaths();
    GMap<GUTF8String, void *> map;
    GUTF8String m(MessageFile);
    errors=getbodies(paths,m,body,map);
  }
  if(! body.isempty())
  {
    lt_XMLTags::get_Maps(messagestring,namestring,body,retval);
  }
  return errors;
}


// A lookup while parsing the catalog must see the same object. Publish it
// before init() and let only the caller that installed it start parsing.
static DjVuMessage *
install_catalog(GP<DjVuMessageLite> &slot, DjVuMessage *(*factory)())
{
  if (slot)
    return nullptr;
  DjVuMessage *catalog = factory();
  slot = catalog;
  return catalog;
}

const DjVuMessageLite &
DjVuMessage::create_full(void)
{
  DjVuMessage *catalog = install_catalog(getDjVuMessageLite(), [] { return new DjVuMessage; });
  if (catalog)
    catalog->init();
  return DjVuMessageLite::create_lite();
}

void
DjVuMessage::set_programname(const GUTF8String &xprogramname)
{
  programname()=xprogramname;
  DjVuMessageLite::create=create_full; 
}

void
DjVuMessage::use_language(void)
{ 
  DjVuMessageLite::create=create_full; 
}


// Constructor
DjVuMessage::DjVuMessage( void ) {}

void
DjVuMessage::init(void)
{
  errors=parse(Map);
}

// Destructor
DjVuMessage::~DjVuMessage( )
{
}


//  A C function to perform a message lookup. Arguments are a buffer to receiv
//  translated message, a buffer size (bytes), and a message_list. The transla
//  result is returned in msg_buffer encoded in Native MBS encoding. In case
// of error, msg_b empty (i.e., msg_buffer[0] == '\0').
void
DjVuMessageLookUpNative( 
  char *msg_buffer, const unsigned int buffer_size, const char *message)
{
  const GNativeString converted(DjVuMessage::LookUpNative( message ));
  if( converted.length() >= buffer_size )
    msg_buffer[0] = '\0';
  else
    strcpy( msg_buffer, converted );
}

//  A C function to perform a message lookup. Arguments are a buffer to receiv
//  translated message, a buffer size (bytes), and a message_list. The transla
//  result is returned in msg_buffer encoded in UTF8 encoding. In case
// of error, msg_b empty (i.e., msg_buffer[0] == '\0').
void
DjVuMessageLookUpUTF8( 
  char *msg_buffer, const unsigned int buffer_size, const char *message)
{
  const GUTF8String converted(DjVuMessage::LookUpUTF8( message ));
  if( converted.length() >= buffer_size )
    msg_buffer[0] = '\0';
  else
    strcpy( msg_buffer, converted );
}



#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

void
DjVuFormatErrorUTF8( const char *fmt, ... )
{
  va_list args;
  va_start(args, fmt); 
  const GUTF8String message(fmt,args);
  DjVuWriteError( message );
}

void
DjVuFormatErrorNative( const char *fmt, ... )
{
  va_list args;
  va_start(args, fmt); 
  const GNativeString message(fmt,args);
  DjVuWriteError( message );
}

const char *
djvu_programname(const char *xprogramname)
{
  if(xprogramname)
    DjVuMessage::programname()=GNativeString(xprogramname);
  return DjVuMessage::programname();
}

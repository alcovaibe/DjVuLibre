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
// This is purely Lizardtech stuff.

#include "XMLParser.h"
#include "XMLTags.h"
#include "ByteStream.h"
#include "GOS.h"
#include "DjVuDocument.h"
#include "DjVmDir.h"
#include "DjVuText.h"
#include "DjVuAnno.h"
#include "DjVuFile.h"
#include "DjVuImage.h"
#include "debug.h"
#include <stdio.h>
#include <ctype.h>
#include <stddef.h>
#include <stdlib.h>


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif

static const char mimetype[]="image/x.djvu";
static const char bodytag[]="BODY";
static const char areatag[]="AREA";
static const char maptag[]="MAP";
static const char objecttag[]="OBJECT";
static const char paramtag[]="PARAM";
static const char charactertag[]="CHARACTER";
static const char wordtag[]="WORD";
static const char linetag[]="LINE";
static const char paragraphtag[]="PARAGRAPH";
static const char regiontag[]="REGION";
static const char pagecolumntag[]="PAGECOLUMN";
static const char hiddentexttag[]="HIDDENTEXT";
static const char metadatatag[]="METADATA";

namespace {
// Keep the two URL indexes together. A document can supply many files,
// and several OBJECT elements can update the same file before save().
struct XMLDocumentCache
{
  GMap<GUTF8String,GP<DjVuFile> > files;
  GMap<GUTF8String,GP<DjVuDocument> > docs;
};

struct XMLImportSession
{
  XMLDocumentCache cache;
  GURL codebase;
  GCriticalSection lock;
};
}

class lt_XMLParser::Impl : public lt_XMLParser
{
public:
  Impl(void);
  ~Impl() override;
  /// Parse the specified bytestream.
  void parse(const GP<ByteStream> &bs, GURL *pdjvufile) override;
  /// Parse the specified tags - this one does all the work
  void parse(const lt_XMLTags &tags, GURL *pdjvufile) override;
  /// write to disk.
  void save(void) override;
  /// erase.
  void empty(void) override;
private:
  XMLImportSession session;
};

namespace {
// Registration is shared across all XML sessions. Copy the pair together,
// then release the lock before creating the image or calling client code.
struct OCRHandler
{
  void *arg;
  lt_XMLParser::mapOCRcallback *callback;
};

struct OCRRegistry
{
  GCriticalSection lock;
  OCRHandler handler={nullptr,nullptr};
};

OCRRegistry &ocr_registry()
{
  static OCRRegistry registry;
  return registry;
}

void set_ocr_handler(void *arg, lt_XMLParser::mapOCRcallback *callback)
{
  OCRRegistry &registry=ocr_registry();
  GCriticalSectionLock lock(&registry.lock);
  registry.handler={arg,callback};
}

OCRHandler current_ocr_handler()
{
  OCRRegistry &registry=ocr_registry();
  GCriticalSectionLock lock(&registry.lock);
  return registry.handler;
}
}

lt_XMLParser::lt_XMLParser() {}
lt_XMLParser::~lt_XMLParser() {}
lt_XMLParser::Impl::Impl() {}
lt_XMLParser::Impl::~Impl() {}

GP<lt_XMLParser>
lt_XMLParser::create(void)
{
  return new lt_XMLParser::Impl;
}

// helper function for args
static void 
intList(GUTF8String coords, GList<int> &retval)
{
  int pos=0;
  while(coords.length())
  {
    int epos;
    unsigned long i=coords.toLong(pos,epos,10);
    if(epos>=0)
    {
      retval.append(i);
      const int n=coords.nextNonSpace(epos);
      if(coords[n] != ',')
        break;
      pos=n+1;
    }
  }
}

// The caller holds the session lock across each complete cache operation.
static void
clear_documents(XMLDocumentCache &cache)
{
  cache.files.empty();
  cache.docs.empty();
}

static void
save_documents(XMLDocumentCache &cache)
{
  for(GPosition pos=cache.docs;pos;++pos)
  {
    const GP<DjVuDocument> doc(cache.docs[pos]);
    const GURL url=doc->get_init_url();
    
    DEBUG_MSG("Saving "<<(const char *)url<<" with new text and annotations\n");
    const bool bundle=doc->is_bundled()||(doc->get_doc_type()==DjVuDocument::SINGLE_PAGE);
    doc->save_as(url,bundle);
  }
}

void
lt_XMLParser::Impl::empty(void)
{
  GCriticalSectionLock lock(&session.lock);
  clear_documents(session.cache);
}

void
lt_XMLParser::Impl::save(void)
{
  GCriticalSectionLock lock(&session.lock);
  save_documents(session.cache);
  // Keep the cache available for retry if a write throws.
  empty();
}

void
lt_XMLParser::Impl::parse(const GP<ByteStream> &bs, GURL *pdjvufile)
{
  const GP<lt_XMLTags> tags(lt_XMLTags::create(bs));
  parse(*tags, pdjvufile);
}
  
static const GMap<GUTF8String,GMapArea::BorderType> &
BorderTypeMap(void)
{
  static GMap<GUTF8String,GMapArea::BorderType> typeMap;
  if (! typeMap.size()) 
    {
      typeMap["none"]=GMapArea::NO_BORDER;
      typeMap["xor"]=GMapArea::XOR_BORDER;
      typeMap["solid"]=GMapArea::SOLID_BORDER;
      typeMap["default"]=GMapArea::SOLID_BORDER;
      typeMap["shadowout"]=GMapArea::SHADOW_OUT_BORDER;
      typeMap["shadowin"]=GMapArea::SHADOW_IN_BORDER;
      typeMap["etchedin"]=GMapArea::SHADOW_EIN_BORDER;
      typeMap["etchedout"]=GMapArea::SHADOW_EOUT_BORDER;
    }
  return typeMap;
}

static unsigned long
convertToColor(const GUTF8String &s)
{
  unsigned long retval=0;
  if(s.length())
  {
    int endpos = -1;
    if(s[0] == '#')
    {
      retval=s.substr(1,-1).toULong(0,endpos,16);
    }
    if(endpos < 0)
    {
      G_THROW( (ERR_MSG("XMLAnno.bad_color") "\t")+s );
    }
  }
  return retval;
}

static void
update_info(DjVuFile &dfile, int dpi, double gamma)
{
  GP<DjVuInfo> info;
  if(dpi >= 5 && dpi <= 4800)
  {
    dfile.resume_decode(true);
    if(dfile.info && (dpi != dfile.info->dpi) )
    {
      info=new DjVuInfo(*dfile.info);
      info->dpi=dpi;
    }
  }
  if(gamma >= 0.1 && gamma <= 5.0)
  {
    dfile.resume_decode(true);
    if(dfile.info && (gamma != dfile.info->gamma) )
    {
      if(!info)
        info=new DjVuInfo(*dfile.info);
      info->gamma=gamma;
    }
  }
  if(info)
  {
    dfile.change_info(info);
  }
}

typedef GMap<GUTF8String,GUTF8String> XMLAttributes;

// AREA coordinates start in the upper left. A circle ends with a single
// radius, which is scaled separately on the two axes.
static void
area_coordinates(const XMLAttributes &args, GList<int> &coords,
                 int height, double ws, double hs)
{
  GPosition pos=args.contains("coords");
  if (!pos)
    return;
  GList<int> raw;
  intList(args[pos],raw);
  for (GPosition p=raw; p; ++p)
  {
    const int x=raw[p];
    const int y=(++p) ? raw[p] : x;
    coords.append((int)(ws*(double)x+0.5));
    coords.append(height-1-(int)(hs*(double)y+0.5));
    if (!p)
      break;
  }
}

static GP<GMapArea>
area_polygon(const GList<int> &coords)
{
  GP<GMapPoly> polygon = GMapPoly::create();
  for (GPosition pos=coords; pos; ++pos)
    {
      const int x = coords[pos];
      if (!++pos)
        break;
      polygon->add_vertex(x, coords[pos]);
    }
  polygon->close_poly();
  return GP<GMapArea>(polygon);
}

static GRect
area_bounds(const int (&xx)[4])
{
  const int xmin=xx[0]>xx[2] ? xx[2] : xx[0];
  const int xmax=xx[0]>xx[2] ? xx[0] : xx[2];
  const int ymin=xx[1]>xx[3] ? xx[3] : xx[1];
  const int ymax=xx[1]>xx[3] ? xx[1] : xx[3];
  return GRect(xmin,ymin,xmax-xmin,ymax-ymin);
}

static GP<GMapArea>
area_shape(const XMLAttributes &args, const GList<int> &coords, int w, int h)
{
  GPosition pos=args.contains("shape");
  GUTF8String shape;
  if (pos)
    shape=args[pos];
  if (shape == "default")
    return GP<GMapArea>(GMapRect::create(GRect(0,0,w,h)));
  if (shape == "poly")
    return area_polygon(coords);
  int xx[4], i=0;
  for (GPosition p=coords; p && i<4; ++p)
    xx[i++]=coords[p];
  if (shape == "circle")
  {
    if (i!=4)
      G_THROW(ERR_MSG("XMLAnno.bad_circle"));
    const int rx=xx[2], ry=h-xx[3]-1;
    return GP<GMapArea>(GMapOval::create(GRect(xx[0]-rx,xx[1]-ry,2*rx,2*ry)));
  }
  const bool oval=(shape == "oval");
  if (!oval && shape.length() && shape != "rect")
    G_THROW((ERR_MSG("XMLAnno.unknown_shape") "\t")+shape);
  if (i!=4)
  {
    if (oval)
      G_THROW(ERR_MSG("XMLAnno.bad_oval"));
    G_THROW(ERR_MSG("XMLAnno.bad_rect"));
  }
  const GRect rect = area_bounds(xx);
  if (oval)
    return GP<GMapArea>(GMapOval::create(rect));
  return GP<GMapArea>(GMapRect::create(rect));
}

static void
set_area_attributes(GMapArea &area, const XMLAttributes &args)
{
  GPosition pos;
  if((pos=args.contains("href")))
  {
    area.url=args[pos];
  }
  if((pos=args.contains("target")))
  {
    area.target=args[pos];
  }
  if((pos=args.contains("alt")))
  {
    area.comment=args[pos];
  }
  if((pos=args.contains("bordertype")))
  {
    GUTF8String b=args[pos];
    static const GMap<GUTF8String,GMapArea::BorderType> typeMap=BorderTypeMap();
    if((pos=typeMap.contains(b)))
    {
      area.border_type=typeMap[pos];
    }else
    {
      G_THROW( (ERR_MSG("XMLAnno.unknown_border") "\t")+b );
    }
  }
  area.border_always_visible=!!args.contains("visible");
  if((pos=args.contains("bordercolor")))
  {
    area.border_color=convertToColor(args[pos]);
  }
  if((pos=args.contains("highlight")))
  {
    area.hilite_color=convertToColor(args[pos]);
  }
  if((pos=args.contains("border")))
  {
    area.border_width=args[pos].toInt();
  }
}

static void
replace_map_areas(DjVuANT &ant, const GPList<lt_XMLTags> &areas,
                  const DjVuInfo &info, int width, int height)
{
  const int h=info.height, w=info.width;
  const double ws=width ? (double)w/width : 1.0;
  const double hs=height ? (double)h/height : 1.0;
  for (GPosition pos=areas; pos; ++pos)
  {
    if (!areas[pos])
      continue;
    const XMLAttributes &args=areas[pos]->get_args();
    GList<int> coords;
    area_coordinates(args,coords,h,ws,hs);
    GP<GMapArea> a=area_shape(args,coords,w,h);
    if (a)
    {
      set_area_attributes(*a,args);
      ant.map_areas.append(a);
    }
  }
}

// Keep non-map annotations from the original page when replacing its links.
static void
merge_annotation_map(DjVuFile &dfile, const lt_XMLTags &map, int width, int height)
{
  dfile.resume_decode(true);
  const GP<DjVuInfo> info(dfile.info);
  const GP<DjVuAnno> ganno(DjVuAnno::create());
  DjVuAnno &anno=*ganno;
  GPosition map_pos=map.contains(areatag);
  if (dfile.contains_anno())
  {
    GP<ByteStream> annobs=dfile.get_merged_anno();
    if (annobs)
    {
      anno.decode(annobs);
      if (anno.ant && info)
        anno.ant->map_areas.empty();
    }
  }
  if (info && map_pos)
  {
    if (!anno.ant)
      anno.ant=DjVuANT::create();
    replace_map_areas(*anno.ant,map[map_pos],*info,width,height);
  }
  dfile.set_modified(true);
  dfile.anno=ByteStream::create();
  anno.encode(dfile.anno);
}

static void
resolve_page_id(DjVuDocument &doc, GUTF8String &id)
{
  // PAGE is the component ID emitted by djvutoxml. A decimal ID
  // can also be a valid position, so try exact page IDs first.
  GP<DjVmDir> dir;
  if(doc.get_doc_type()==DjVuDocument::BUNDLED ||
     doc.get_doc_type()==DjVuDocument::INDIRECT)
    dir=doc.get_djvm_dir();
  GP<DjVmDir::File> entry;
  if(dir && id.length())
    entry=dir->id_to_file(id);
  if(entry)
  {
    if(!entry->is_page())
      G_THROW( ERR_MSG("XMLAnno.bad_page") );
  }
  else if(!id.length())
    id=doc.page_to_id(0);
  else if(dir || !doc.get_id_list().contains(id))
  {
    if(!id.is_int())
      G_THROW( ERR_MSG("XMLAnno.bad_page") );
    int end=0;
    const long number=id.toLong(0,end,10);
    if(number<1 || number>doc.get_pages_num())
      G_THROW( ERR_MSG("XMLAnno.bad_page") );
    id=doc.page_to_id((int)number-1);
  }
}

static GP<DjVuFile>
get_file(XMLImportSession &session, const GURL &url, GUTF8String id)
{
  GP<DjVuFile> dfile;
  GP<DjVuDocument> doc;
  GCriticalSectionLock lock(&session.lock);
  XMLDocumentCache &cache=session.cache;
  {
    GPosition pos=cache.docs.contains(url.get_string());
    if(pos)
    {
      doc=cache.docs[pos];
    }else
    {
      doc=DjVuDocument::create_wait(url);
      if(! doc->wait_for_complete_init())
      {
        G_THROW(( ERR_MSG("XMLAnno.fail_init") "\t")+url.get_string() );
      }
      cache.docs[url.get_string()]=doc;
    }
    resolve_page_id(*doc,id);
  }
  const GURL fileurl(doc->id_to_url(id));
  GPosition dpos(cache.files.contains(fileurl.get_string()));
  if(!dpos)
  {
    dfile=doc->get_djvu_file(id,false);
    if(!dfile)
    {
      G_THROW( ERR_MSG("XMLAnno.bad_page") );
    }
    cache.files[fileurl.get_string()]=dfile;
  }else
  {
    dfile=cache.files[dpos];
  }
  return dfile;
}
  
namespace {
struct ObjectParams
{
  GURL url;
  int width, height;
  GUTF8String gamma, dpi, page, do_ocr;
};
}

// PARAM elements override earlier values, whether supplied by name or
// together in a flags attribute.
static void
read_params(const lt_XMLTags &object, ObjectParams &params)
{
  GPosition pos=object.contains(paramtag);
  if (!pos)
    return;
  const GPList<lt_XMLTags> &tags=object[pos];
  for (GPosition loc=tags; loc; ++loc)
  {
    const XMLAttributes &args=tags[loc]->get_args();
    GPosition key=args.contains("name");
    GPosition val=args.contains("value");
    if (!key || !val)
      continue;
    const GUTF8String name=args[key].downcase();
    const GUTF8String &value=args[val];
    if (name == "flags")
    {
      XMLAttributes flags;
      lt_XMLTags::ParseValues(value,flags,true);
      if (flags.contains("page")) params.page=flags["page"];
      if (flags.contains("dpi")) params.dpi=flags["dpi"];
      if (flags.contains("gamma")) params.gamma=flags["gamma"];
      if (flags.contains("ocr")) params.do_ocr=flags["ocr"];
    }
    else if (name == "page") params.page=value;
    else if (name == "dpi") params.dpi=value;
    else if (name == "gamma") params.gamma=value;
    else if (name == "ocr") params.do_ocr=value;
  }
}

static bool
read_object_params(const lt_XMLTags &object, const GURL &base,
                   const GURL *override_url, ObjectParams &params)
{
  const XMLAttributes &args=object.get_args();
  GURL codebase;
  GPosition pos=args.contains("codebase");
  if (pos)
    codebase=GURL::UTF8(args[pos]);
  else if (base.is_dir())
    codebase=base;
  else
    codebase=GURL::Filename::UTF8(GOS::cwd());
  GPosition data=args.contains("data");
  if (!data)
    return false;
  GPosition type=args.contains("type");
  if (type && args[type] != mimetype)
    return false;
  params.url=override_url ? *override_url
    : GURL::UTF8(args[data],args[data][0] == '/' ? codebase.base() : codebase);
  pos=args.contains("width");
  params.width=pos ? args[pos].toInt() : 0;
  pos=args.contains("height");
  params.height=pos ? args[pos].toInt() : 0;
  read_params(object,params);
  return true;
}

static GP<lt_XMLTags>
lookup_map(const lt_XMLTags &object, GMap<GUTF8String,GP<lt_XMLTags> > &maps)
{
  const XMLAttributes &args=object.get_args();
  GPosition pos=args.contains("usemap");
  if (!pos)
    return 0;
  const GUTF8String &name=args[pos];
  GPosition entry=maps.contains(name);
  if (!entry)
    G_THROW((ERR_MSG("XMLAnno.map_find") "\t")+name);
  return maps[entry];
}

#ifdef max
#undef max
#endif
template<class TYPE>
static inline TYPE max(TYPE a,TYPE b) { return (a>b)?a:b; }
#ifdef min
#undef min
#endif
template<class TYPE>
static inline TYPE min(TYPE a,TYPE b) { return (a<b)?a:b; }

// A page uses the existing root. All smaller units own a zone and
// contribute their separator to its byte length.
static DjVuTXT::Zone &
text_zone(DjVuTXT::Zone &parent, const GUTF8String &name, char &separator)
{
  static const struct {
    const char *tag;
    DjVuTXT::ZoneType type;
    char separator;
  } kinds[] = {
    {charactertag, DjVuTXT::CHARACTER, 0},
    {wordtag, DjVuTXT::WORD, ' '},
    {linetag, DjVuTXT::LINE, DjVuTXT::end_of_line},
    {paragraphtag, DjVuTXT::PARAGRAPH, DjVuTXT::end_of_paragraph},
    {regiontag, DjVuTXT::REGION, DjVuTXT::end_of_region},
    {pagecolumntag, DjVuTXT::COLUMN, DjVuTXT::end_of_column}
  };
  for (const auto &kind : kinds)
    if (name == kind.tag)
      {
        DjVuTXT::Zone &child = *parent.append_child();
        child.ztype = kind.type;
        separator = kind.separator;
        return child;
      }
  parent.ztype = DjVuTXT::PAGE;
  separator = 0;
  return parent;
}

static void
order_zone_edges(GRect &rect)
{
  if (rect.xmin > rect.xmax)
    {
      const int x = rect.xmin;
      rect.xmin = rect.xmax;
      rect.xmax = x;
    }
  if (rect.ymin > rect.ymax)
    {
      const int y = rect.ymin;
      rect.ymin = rect.ymax;
      rect.ymax = y;
    }
}

// Hidden-text coordinates truncate after scaling, unlike AREA coordinates.
static bool
zone_coordinates(const XMLAttributes &args, GRect &rect,
                 int height, double ws, double hs)
{
  GPosition pos = args.contains("coords");
  if (!pos)
    return false;
  GList<int> coords;
  intList(args[pos], coords);
  if (coords.size() < 4)
    return false;
  pos = coords;
  rect.xmin = (int)(ws * coords[pos]);
  rect.ymin = height - 1 - (int)(hs * coords[++pos]);
  rect.xmax = (int)(ws * coords[++pos]);
  rect.ymax = height - 1 - (int)(hs * coords[++pos]);
  order_zone_edges(rect);
  return true;
}

static void
expand_zone(GRect &bounds, const GRect &rect)
{
  bounds.xmin = min(bounds.xmin, rect.xmin);
  bounds.ymin = min(bounds.ymin, rect.ymin);
  bounds.xmax = max(bounds.xmax, rect.xmax);
  bounds.ymax = max(bounds.ymax, rect.ymax);
}

// Return false when a character has no coordinates and its parent must
// fall back to the full inherited rectangle.
static bool
make_child_layer(DjVuTXT::Zone &parent, const lt_XMLTags &tag, ByteStream &bs,
                 int height, double ws, double hs)
{
  char separator;
  DjVuTXT::Zone &self = text_zone(parent, tag.get_name(), separator);
  self.text_start = bs.tell();

  // Inverted bounds let the first positioned child establish each edge.
  GRect initial;
  initial.xmin = max(parent.rect.xmax, parent.rect.xmin);
  initial.xmax = min(parent.rect.xmax, parent.rect.xmin);
  initial.ymin = max(parent.rect.ymax, parent.rect.ymin);
  initial.ymax = min(parent.rect.ymax, parent.rect.ymin);
  const bool positioned = zone_coordinates(tag.get_args(), self.rect, height, ws, hs);
  if (!positioned)
    self.rect = initial;

  const GList<lt_XMLContents> &content = tag.get_content();
  GPosition pos = content;
  bool known = true;
  if (self.ztype == DjVuTXT::CHARACTER || !pos)
    {
      known = positioned || self.ztype != DjVuTXT::CHARACTER;
      const GUTF8String raw(tag.get_raw().fromEscaped());
      const int i = raw.nextNonSpace(0);
      bs.writestring(raw.substr(i, raw.firstEndSpace(i)-i));
    }
  else
    {
      if (!positioned)
        for (; pos; ++pos)
          {
            const GRect saved = self.rect;
            self.rect = initial;
            known = make_child_layer(self, *content[pos].tag, bs, height, ws, hs);
            if (!known)
              {
                // Preserve the original retry of this child with the
                // inherited bounds before advancing to subsequent siblings.
                self.rect = initial;
                order_zone_edges(self.rect);
                expand_zone(self.rect, saved);
                break;
              }
            expand_zone(self.rect, saved);
          }
      for (; pos; ++pos)
        make_child_layer(self, *content[pos].tag, bs, height, ws, hs);
    }
  if (separator)
    bs.write8(separator);
  self.text_length = bs.tell() - self.text_start;
  expand_zone(parent.rect, self.rect);
  order_zone_edges(self.rect);
  return known;
}

static GP<lt_XMLTags>
ocr_text_tags(const GUTF8String &value, const GP<DjVuFile> &file)
{
  if (!value.length() || value.downcase() == "false")
    return 0;
  const OCRHandler handler=current_ocr_handler();
  if (!handler.callback)
    return 0;
  const GP<ByteStream> bs=handler.callback(handler.arg,value,DjVuImage::create(file));
  if (bs && bs->size())
    return lt_XMLTags::create(bs);
  return 0;
}

static void
replace_metadata(DjVuFile &dfile, const lt_XMLTags &tags)
{
  dfile.resume_decode(true);
  GP<ByteStream> gbs(ByteStream::create());
  tags.write(*gbs,false);
  gbs->seek(0L);
  GUTF8String raw(gbs->getAsUTF8());
  if(raw.length())
  {
     //GUTF8String gs="<"+(metadatatag+(">"+raw))+"</"+metadatatag+">\n");
    dfile.change_meta(raw+"\n");
  }else
  {
    dfile.change_meta(GUTF8String());
  }
}

static void
replace_hidden_text(DjVuFile &dfile, const lt_XMLTags &tags, int width, int height)
{
  dfile.resume_decode(true);
  GP<DjVuText> text = DjVuText::create();
  GP<DjVuTXT> txt = text->txt = DjVuTXT::create();

  GP<ByteStream> textbs = ByteStream::create();

  GP<DjVuInfo> info=(dfile.info);
  if(info)
  {
    const int h=info->height;
    const int w=info->width;
    txt->page_zone.text_start = 0;
    DjVuTXT::Zone &parent=txt->page_zone;
    parent.rect.xmin=0;
    parent.rect.ymin=0;
    parent.rect.ymax=h;
    parent.rect.xmax=w;
    double ws=1.0;
    if(width && width != w)
    {
      ws=((double)w)/((double)width);
    }
    double hs=1.0;
    if(height && height != h)
    {
      hs=((double)h)/((double)height);
    }
    make_child_layer(parent, tags, *textbs, h, ws,hs);
    textbs->write8(0);
    long len = textbs->tell();
    txt->page_zone.text_length = len;
    textbs->seek(0,SEEK_SET);
    textbs->read(txt->textUTF8.getbuf(len), len);

    dfile.change_text(txt,false);
  }
}

// METADATA and HIDDENTEXT use the first matching child, even if the
// input contains several. Missing children leave existing layers intact.
static GP<lt_XMLTags>
first_child(const lt_XMLTags &object, const char *name)
{
  GPosition entry=object.contains(name);
  if (!entry)
    return 0;
  const GPList<lt_XMLTags> &children=object[entry];
  GPosition first=children;
  return children[first];
}

static void
apply_object(const lt_XMLTags &object, const ObjectParams &params,
             GMap<GUTF8String,GP<lt_XMLTags> > &maps, const GP<DjVuFile> &file)
{
  if (params.dpi.is_int() || params.gamma.is_float())
  {
    int pos=0;
    update_info(*file,params.dpi.toInt(),params.gamma.toDouble(pos,pos));
  }
  const int width=params.width, height=params.height;
  if (GP<lt_XMLTags> map=lookup_map(object,maps))
    merge_annotation_map(*file,*map,width,height);
  if (GP<lt_XMLTags> meta=first_child(object,metadatatag))
    replace_metadata(*file,*meta);
  if (GP<lt_XMLTags> text=first_child(object,hiddentexttag))
    replace_hidden_text(*file,*text,width,height);
  // A successful OCR callback replaces any explicit hidden text.
  if (GP<lt_XMLTags> text=ocr_text_tags(params.do_ocr,file))
    replace_hidden_text(*file,*text,width,height);
}

static void
import_objects(XMLImportSession &session, const lt_XMLTags &tags, const GURL *url)
{
  const GPList<lt_XMLTags> bodies(tags.get_Tags(bodytag));
  GPosition pos=bodies;
  if (!pos || pos != bodies.lastpos())
    G_THROW(ERR_MSG("XMLAnno.extra_body"));
  const GP<lt_XMLTags> body(bodies[pos]);
  if (!body)
    G_THROW(ERR_MSG("XMLAnno.no_body"));

  GMap<GUTF8String,GP<lt_XMLTags> > maps;
  lt_XMLTags::get_Maps(maptag,"name",bodies,maps);
  const GPList<lt_XMLTags> objects(body->get_Tags(objecttag));
  lt_XMLTags::get_Maps(maptag,"name",objects,maps);

  for (GPosition p=objects; p; ++p)
  {
    const lt_XMLTags &object=*objects[p];
    ObjectParams params;
    if (read_object_params(object,session.codebase,url,params))
    {
      const GP<DjVuFile> file=get_file(session,params.url,params.page);
      apply_object(object,params,maps,file);
    }
  }
}

void
lt_XMLParser::Impl::parse(const lt_XMLTags &tags, GURL *pdjvufile)
{
  import_objects(session,tags,pdjvufile);
}

void
lt_XMLParser::setOCRcallback(
  void * const arg,
  mapOCRcallback * const callback)
{
  set_ocr_handler(arg,callback);
}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

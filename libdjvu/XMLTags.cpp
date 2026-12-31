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

#include "XMLTags.h"
#include "UnicodeByteStream.h"
#include <ctype.h>
#if HAS_WCTYPE
#include <wctype.h>
#endif


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif

lt_XMLContents::lt_XMLContents(void) {}

lt_XMLContents::lt_XMLContents(GP<lt_XMLTags> t)
{
  tag=t;
}

static GUTF8String
getargn(char const tag[], char const *&t)
{
  char const *s;
  for(s=tag;isspace((unsigned char)(*s));s++);
  for(t=s;(*t)&&((*t)!='/')&&((*t)!='>')&&((*t)!='=')&&!isspace((unsigned char)(*t));++t);
  return GUTF8String(s,t-s);
}

static const char *
skip_spaces(const char *p)
{
  while (isspace((unsigned char)*p)) ++p;
  return p;
}

static GUTF8String
getargv(char const tag[], char const *&t)
{
  t = skip_spaces(tag);
  if (*t != '=') return GUTF8String();
  t = skip_spaces(t+1);
  const char quote = (*t == '"' || *t == '\'') ? *t++ : 0;
  const char *start = t;
  if (quote)
    while (*t && *t != quote && *t != '>') ++t;
  else
    while (*t && *t != '/' && *t != '>' && !isspace((unsigned char)*t)) ++t;
  const GUTF8String value(start, t-start);
  if (quote && *t == quote) ++t;
  return value;
}

static GUTF8String
tagtoname(char const tag[],char const *&t)
{
  char const *s;
  for(s=tag;isspace((unsigned char)(*s));s++);
  for(t=s;(*t)&&((*t)!='>')&&((*t)!='/')&&!isspace((unsigned char)(*t));++t);
  return GUTF8String(s,t-s);
}

static inline GUTF8String
tagtoname(char const tag[])
{
  char const *t;
  return tagtoname(tag,t);
}

static inline bool
isspaces(const GUTF8String &raw)
{
  return (raw.nextNonSpace() == (int)raw.length());
}

// Tag constructors and processing instructions share attribute decoding.
static void
parse_attributes(const char *text, GMap<GUTF8String,GUTF8String> &args, bool downcase)
{
  const char *value;
  GUTF8String key;
  while ((key = getargn(text, value)).length())
    {
      if (downcase)
        key = key.downcase();
      args[key] = getargv(value, text).fromEscaped();
    }
}

void
lt_XMLTags::ParseValues(const char *text, GMap<GUTF8String,GUTF8String> &args, bool downcase)
{
  parse_attributes(text, args, downcase);
}

lt_XMLTags::~lt_XMLTags() {}

lt_XMLTags::lt_XMLTags(void) : startline(0) {}

lt_XMLTags::lt_XMLTags(const char n[]) : startline(0)
{
  char const *t;
  name=tagtoname(n,t);
  parse_attributes(t, args, true);
}

void
lt_XMLTags::init(const GURL &url)
{
  const GP<ByteStream> bs=ByteStream::create(url,"rb");
  init(bs);
}

// '>' may occur inside a processing instruction or comment. Continue
// through the complete terminator before treating text as element content.
static void
read_instruction(XMLByteStream &xmlbs, GUTF8String &tag,
                 GMap<GUTF8String,GUTF8String> &args)
{
  int len = tag.length();
  while (len < 4 || tag.substr(len-2, len) != "?>")
    {
      const GUTF8String cont(xmlbs.gets(0, '>', true));
      if (!cont.length())
        G_THROW((ERR_MSG("XMLTags.bad_PI") "\t") + tag);
      len = (tag += cont).length();
    }
  const char *attributes;
  if (tagtoname(static_cast<const char *>(tag) + 2, attributes).downcase() != "xml")
    return;
  parse_attributes(attributes, args, true);
  // XMLByteStream selected the input encoding before any body bytes
  // were interpreted. The declaration must not trigger a second read.
}

static void
skip_comment(XMLByteStream &xmlbs, GUTF8String &tag)
{
  if (tag[2] != '-' || tag[3] != '-')
    return;
  int len = tag.length();
  while (len < 7 || tag.substr(len-3, -1) != "-->")
    {
      const GUTF8String cont(xmlbs.gets(0, '>', true));
      if (!cont.length())
        {
          GUTF8String mesg;
          mesg.format(ERR_MSG("XMLTags.bad_comment") "\t%s", (const char *)tag);
          G_THROW(mesg);
        }
      len = (tag += cont).length();
    }
}

static void
close_element(GPList<lt_XMLTags> &level, const GUTF8String &tag, int line)
{
  const GUTF8String name = tagtoname(static_cast<const char *>(tag) + 2);
  GPosition last = level.lastpos();
  if (!last)
    G_THROW(ERR_MSG("XMLTags.bad_form"));
  if (level[last]->get_name() != name)
    G_THROW((ERR_MSG("XMLTags.unmatched_end") "\t")
            + level[last]->get_name() + ("\t" + GUTF8String(level[last]->get_Line()))
            + ("\t" + name) + ("\t" + GUTF8String(line)));
  level.del(last);
}

// Parse one XML stream into an existing root. Child elements use the
// same factory as callers constructing a tag from an attribute string.
static void
read_elements(XMLByteStream &xmlbs, lt_XMLTags &root, GUTF8String &name,
              GMap<GUTF8String,GUTF8String> &args)
{
  if (!root.get_count()) G_THROW(ERR_MSG("XMLTags.no_GP"));
  GPList<lt_XMLTags> level;
  GUTF8String tag,raw(xmlbs.gets(0,'<',false));
  int linesread=xmlbs.get_lines_read();
  if(!isspaces(raw))
  {
    G_THROW( (ERR_MSG("XMLTags.raw_string") "\t")+raw);
  }
  for(int len;(len=(tag=xmlbs.gets(0,'>',true)).length());)
  {
    if(tag[len-1] != '>')
    {
      G_THROW((ERR_MSG("XMLTags.bad_tag") "\t")+tag);
    }
    switch(tag[1])
    {
      case '?':
        read_instruction(xmlbs, tag, args);
        break;
      case '!':
        skip_comment(xmlbs, tag);
        break;
      case '/':
        close_element(level, tag, linesread+1);
        break;
      default:
      {
        GPosition last=level.lastpos();
        // The token owns its final '>' and stays alive throughout parsing.
        const char *element = static_cast<const char *>(tag) + 1;
        GP<lt_XMLTags> t;
        if(last)
        {
          t=lt_XMLTags::create(element);
          level[last]->addtag(t);
          if(tag[len-2] != '/')
          {
            level.append(t);
          }
        }else if(tag[len-2] != '/')
        {
          char const *n;
          name=tagtoname(element, n);
          parse_attributes(n, args, true);
          t=&root;
          level.append(t);
        }else
        {
          G_THROW( ERR_MSG("XMLTags.no_body") );
        }
        t->set_Line(linesread+1);
        break;
      }
    }
    if((raw=xmlbs.gets(0,'<',false))[0])
    { 
      linesread=xmlbs.get_lines_read();
      GPosition last=level.lastpos();
      if(last)
      {
        level[last]->addraw(raw);
      }else if(!isspaces(raw))
      {
        G_THROW(( ERR_MSG("XMLTags.raw_string") "\t")+raw);
      }
    }
  }
}

static void
read_elements(const GP<ByteStream> &source, lt_XMLTags &root, GUTF8String &name,
              GMap<GUTF8String,GUTF8String> &args)
{
  const GP<XMLByteStream> xml = XMLByteStream::create(source);
  read_elements(*xml, root, name, args);
}

void
lt_XMLTags::init(const GP<ByteStream> &bs)
{
  read_elements(bs, *this, name, args);
}

void
lt_XMLTags::init(XMLByteStream &xmlbs)
{
  read_elements(xmlbs, *this, name, args);
}

// A lookup never creates an index entry. Internal traversals borrow the
// existing list, whereas get_Tags returns an independent snapshot.
static const GPList<lt_XMLTags> *
find_children(const lt_XMLTags &parent, const GUTF8String &name)
{
  const auto &index = parent.get_allTags();
  const GPosition pos = index.contains(name);
  return pos ? &index[pos] : nullptr;
}

GPList<lt_XMLTags>
lt_XMLTags::get_Tags(char const tagname[]) const
{
  if (const auto *children = find_children(*this, tagname))
    return *children;
  return GPList<lt_XMLTags>();
}

// Only direct children participate. Traversal order makes the last
// occurrence of a key win, including duplicates in a later parent.
static void
index_children(const GPList<lt_XMLTags> &children, const GUTF8String &attribute,
               GMap<GUTF8String, GP<lt_XMLTags> > &index)
{
  for (GPosition pos=children; pos; ++pos)
    {
      const GP<lt_XMLTags> &child = children[pos];
      if (!child)
        continue;
      const auto &args = child->get_args();
      GPosition key = args.contains(attribute);
      if (key)
        index[args[key]] = child;
    }
}

static void
index_parents(const GPList<lt_XMLTags> &list, const GUTF8String &tagname,
              const GUTF8String &attribute,
              GMap<GUTF8String, GP<lt_XMLTags> > &index)
{
  for (GPosition pos = list; pos; ++pos)
    {
      const GP<lt_XMLTags> &parent = list[pos];
      if (!parent)
        continue;
      if (const auto *children = find_children(*parent, tagname))
        index_children(*children, attribute, index);
    }
}

void
lt_XMLTags::get_Maps(char const tagname[], char const argn[],
                     GPList<lt_XMLTags> list,
                     GMap<GUTF8String, GP<lt_XMLTags> > &map)
{
  index_parents(list, tagname, argn, map);
}

static GUTF8String
opening_tag(const GUTF8String &name, const GMap<GUTF8String,GUTF8String> &args)
{
  GUTF8String tag = "<" + name;
  for (GPosition pos=args; pos; ++pos)
    tag += GUTF8String(' ') + args.key(pos) + GUTF8String("=\42")
           + args[pos].toEscaped() + GUTF8String("\42");
  return tag;
}

static void
write_element(const lt_XMLTags &element, ByteStream &out)
{
  const GUTF8String &name = element.get_name();
  if (!name.length())
    return;
  const auto &content = element.get_content();
  const GUTF8String &text = element.get_raw();
  GUTF8String tag = opening_tag(name, element.get_args());
  if (content.isempty() && !text.length())
    tag += "/>";
  else
    {
      tag += ">";
      out.writall((const char *)tag, tag.length());
      if (text.length())
        out.writestring(text);
      for (GPosition pos = content; pos; ++pos)
        content[pos].write(out);
      tag = "</" + name + ">";
    }
  out.writall((const char *)tag, tag.length());
}

void
lt_XMLTags::write(ByteStream &bs, bool const top) const
{
  write_element(*this, bs);
  if (top)
    bs.writall("\n", 1);
}

void
lt_XMLContents::write(ByteStream &bs) const
{
  if(tag)
  {
    tag->write(bs,false);
  }
  if(raw.length())
  {
    bs.writestring(raw);
  } 
}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

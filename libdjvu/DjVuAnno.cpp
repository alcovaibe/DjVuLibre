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

#include "DjVuAnno.h"
#include "TextCodec.h"
#include "GContainer.h"
#include "GException.h"
#include "DjVuPageChunks.h"
#include "GMapAreas.h"

#include "debug.h"

#include <ctype.h>


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif



// GLParser.h and GLParser.cpp used to be separate files capable to decode
// that weird ANTa chunk format into C++ structures and lists. But since
// its implementation is temporary and is used only in this file (DjVuAnno.cpp)
// it appears reasonable to build it in here.

//***************************************************************************
//****************************** GLParser.h *********************************
//***************************************************************************


class GLObject : public GPEnabled
{
public:
   enum GLObjectType { INVALID=0, NUMBER=1, STRING=2, SYMBOL=3, LIST=4 };
   static const char * const GLObjectString[LIST+1];

   GLObject(int _number=0);
   GLObject(GLObjectType type, const char * str);
   GLObject(const char * name, const GPList<GLObject> & list);
   ~GLObject(void) override;
   
   int		get_number(void) const;
   GUTF8String	get_string(void) const;
   GUTF8String	get_symbol(void) const;
   GPList<GLObject>	& get_list(void);
   GP<GLObject>	operator[](int n) const;
   
   GLObjectType	get_type(void) const;
   GUTF8String	get_name(void) const;
   void		print(ByteStream & str, int compact=1, int indent=0, int * cur_pos=0) const;
private:
   GLObjectType	type;
   GUTF8String	name;
   
   int		number;
   GUTF8String	string;
   GUTF8String	symbol;
   GPList<GLObject>	list;
   void throw_can_not_convert_to(const GLObjectType to) const;
};

const char * const GLObject::GLObjectString[]=
  {"invalid", "number", "string", "symbol", "list"};

inline GLObject::GLObjectType
GLObject::get_type(void) const { return type; }

inline
GLObject::~GLObject(void) {}

class GLToken
{
public:
   enum GLTokenType { OPEN_PAR, CLOSE_PAR, OBJECT };
   GLTokenType	type;
   GP<GLObject>	object;
   
   GLToken(GLTokenType type, const GP<GLObject> & object);
};

inline
GLToken::GLToken(GLTokenType xtype, const GP<GLObject> & xobject) :
      type(xtype), object(xobject) {}

class GLParser
{
public:
   void		parse(const char * str);
   GPList<GLObject>	& get_list(void);
   GP<GLObject>		get_object(const char * name, bool last=true);
   void		print(ByteStream & str, int compact=1);

   GLParser(void);
   GLParser(const char * str);
   ~GLParser(void);
private:
   GPList<GLObject>	list;

   bool   	compat;
   void		skip_white_space(const char * & start);
   void 	check_compat(const char *str);
   GLToken	get_token(const char * & start);
   void		parse(const char * cur_name, GPList<GLObject> & list,
		      const char * & start);
};

GLParser::GLParser(void) 
  : compat(false)
{
}

GLParser::~GLParser(void) 
{
}

GPList<GLObject> &
GLParser::get_list(void) 
{ 
  return list; 
}

GLParser::GLParser(const char * str) 
  : compat(false)
{
  parse(str); 
}


//***************************************************************************
//***************************** GLParser.cpp ********************************
//***************************************************************************


GLObject::GLObject(int xnumber) : type(NUMBER), number(xnumber) {}

GLObject::GLObject(GLObjectType xtype, const char * str) : type(xtype)
{
   if (type!=STRING && type!=SYMBOL)
      G_THROW( ERR_MSG("DjVuAnno.bad_type") );
   if (type==STRING) 
      string=str;
   else symbol=str;
}

GLObject::GLObject(const char * xname, const GPList<GLObject> & xlist) :
      type(LIST), name(xname), list(xlist) {}


static GUTF8String make_c_string(GUTF8String string)
{
  GUTF8String buffer;
  const char *data = (const char*)string;
  int length = string.length();
  buffer = GUTF8String("\"");
  while (*data && length>0) 
    {
      int span = 0;
      while (span<length && (unsigned char)(data[span])>=0x20 && 
             data[span]!=0x7f && data[span]!='"' && data[span]!='\\' )
        span++;
      if (span > 0) 
        {  
          buffer = buffer + GUTF8String(data, span);
          data += span;
          length -= span;
        }  
      else 
        {
          char buf[8];
          static const char *tr1 = "\"\\tnrbf";
          static const char *tr2 = "\"\\\t\n\r\b\f";
#if HAVE_SNPRINTF
          snprintf(buf, sizeof(buf), "\\%03o", (int)(((unsigned char*)data)[span]));
#else
          sprintf(buf,"\\%03o", (int)(((unsigned char*)data)[span]));
#endif
          for (int i=0; tr2[i]; i++)
            if (data[span] == tr2[i])
              buf[1] = tr1[i];
          if (buf[1]<'0' || buf[1]>'3')
            buf[2] = 0;
          buffer = buffer + GUTF8String(buf);
          data += 1;
          length -= 1;
        }
    }
  buffer = buffer + GUTF8String("\"");
  return buffer;
}


// A nested list shares the parent's column counter. Top-level objects
// start a fresh line-width calculation when column is null.
static void
print_annotation_list(const GPList<GLObject> &items, ByteStream &out,
                      int compact, int indent = 0, int *column = nullptr)
{
  for (GPosition pos = items; pos; ++pos)
    items[pos]->print(out, compact, indent, column);
}

void
GLObject::print(ByteStream & str, int compact, int indent, int * cur_pos) const
{
  int local_cur_pos = 0;
  if (!cur_pos) { cur_pos = &local_cur_pos; }
  
  GUTF8String buffer;
  switch(type)
  {
  case NUMBER:
    buffer.format("%d",number);
    break;
  case STRING:
    buffer = make_c_string(string);
    break;
  case SYMBOL:
    buffer.format("%s",(const char *)symbol);
    break;
  case LIST:
    buffer.format("(%s",(const char *)name);
    break;
  case INVALID:
    break;
  }
  const char * to_print = (const char*)buffer;
  if (!compact && *cur_pos+strlen(to_print)>70)
  {
    char ch='\n';
    str.write(&ch, 1);
    ch=' ';
    for(int i=0;i<indent;i++) str.write(&ch, 1);
    *cur_pos=indent;
  }
  str.write(to_print, strlen(to_print));
  char ch=' ';
  str.write(&ch, 1);
  *cur_pos+=strlen(to_print)+1;
  if (type==LIST)
  {
    print_annotation_list(list, str, compact, *cur_pos-strlen(to_print), cur_pos);
    str.write(") ", 2);
    *cur_pos+=2;
  }
}

//  This function constructs message names for external lookup.
//  The message names are constructed to avoid the problems of concatenating
//  phrases (which does not translate well into other languages). The
//  message names that can be generated are (listed here to appease the
//  auditing program which reads comments):
//    ERR_MSG("DjVuAnno.invalid2number"), ERR_MSG("DjVuAnno.string2number"),
//    ERR_MSG("DjVuAnno.symbol2number"), ERR_MSG("DjVuAnno.list2number")
//    ERR_MSG("DjVuAnno.invalid2string"), ERR_MSG("DjVuAnno.number2string"),
//    ERR_MSG("DjVuAnno.symbol2string"), ERR_MSG("DjVuAnno.list2string")
//    ERR_MSG("DjVuAnno.invalid2symbol"), ERR_MSG("DjVuAnno.number2symbol"),
//    ERR_MSG("DjVuAnno.string2symbol"), ERR_MSG("DjVuAnno.list2symbol")
//    ERR_MSG("DjVuAnno.invalid2list"), ERR_MSG("DjVuAnno.number2list"),
//    ERR_MSG("DjVuAnno.string2list"), ERR_MSG("DjVuAnno.symbol2list")
void
GLObject::throw_can_not_convert_to(const GLObjectType to) const
{
  static const GUTF8String two('2');
  static const GUTF8String tab('\t');
  GUTF8String mesg("DjVuAnno.");
  switch(type)
  {
    case NUMBER:
      mesg+=GLObjectString[NUMBER]+two+GLObjectString[to]+tab+GUTF8String(number);
      break;
    case STRING:
      mesg+=GLObjectString[STRING]+two+GLObjectString[to]+tab+string;
      break;
    case SYMBOL:
      mesg+=GLObjectString[SYMBOL]+two+GLObjectString[to]+tab+symbol;
      break;
    case LIST:
      mesg+=GLObjectString[LIST]+two+GLObjectString[to]+tab+name;
      break;
    default:
      mesg+=GLObjectString[INVALID]+two+GLObjectString[to];
      break;
  }
  G_THROW(mesg);
}

GUTF8String
GLObject::get_string(void) const
{
   if (type!=STRING)
   {
      throw_can_not_convert_to(STRING);
   }
   return string;
}

GUTF8String
GLObject::get_symbol(void) const
{
   if (type!=SYMBOL)
   {
      throw_can_not_convert_to(SYMBOL);
   }
   return symbol;
}

int
GLObject::get_number(void) const
{
   if (type!=NUMBER)
   {
      throw_can_not_convert_to(NUMBER);
   }
   return number;
}

GUTF8String
GLObject::get_name(void) const
{
   if (type!=LIST)
   {
      throw_can_not_convert_to(LIST);
   }
   return name;
}

static GP<GLObject>
annotation_argument(const GPList<GLObject> &items, int index, const GUTF8String &name)
{
  if (index >= items.size())
    G_THROW( ERR_MSG("DjVuAnno.too_few") "\t"+name);
  GPosition pos = items;
  for (int i = 0; i < index && pos; ++i)
    ++pos;
  return items[pos];
}

GP<GLObject>
GLObject::operator[](int n) const
{
  if (type != LIST)
    throw_can_not_convert_to(LIST);
  return annotation_argument(list, n, name);
}

GPList<GLObject> &
GLObject::get_list(void)
{
   if (type!=LIST)
   {
      throw_can_not_convert_to(LIST);
   }
   return list;
}

//********************************** GLParser *********************************

void
GLParser::skip_white_space(const char * & start)
{
  while(*start && isspace((unsigned char)(*start))) start++;
   if (!*start) 
       G_THROW( ByteStream::EndOfFile );
}

// The compatibility syntax only escapes double quotes. In particular,
// a backslash before a digit must leave the digit for the next span.
static char
annotation_escape(const char *&start, bool compat)
{
  ++start;
  if (compat)
    {
      if (*start != '"')
        return '\\';
      return *start++;
    }
  if (!*start)
    G_THROW(ByteStream::EndOfFile);
  if (*start >= '0' && *start <= '7')
    {
      int value = 0;
      for (int i=0; i<3 && *start>='0' && *start<='7'; ++i)
        value = value * 8 + *start++ - '0';
      return (char)(value & 0xff);
    }
  static const char *names = "tnrbfva";
  static const char *codes = "\t\n\r\b\f\013\007";
  char c = *start++;
  for (int i=0; names[i]; ++i)
    if (c == names[i])
      return codes[i];
  return c;
}


static GUTF8String
annotation_string(const char *&start, bool compat)
{
  GUTF8String str;
  ++start; // opening quote
  while (*start != '"')
    {
      if (!*start)
        G_THROW(ByteStream::EndOfFile);
      if (*start == '\\')
        TextCodec::append_byte(str, annotation_escape(start, compat));
      else
        {
          int span = 1;
          while (start[span] && start[span]!='\\' && start[span]!='"')
            ++span;
          str = str + GUTF8String(start, span);
          start += span;
        }
    }
  ++start;
  return TextCodec::unescaped(str);
}


static GLToken
annotation_token(const char *&start, bool compat)
{
   char c = *start;
   if (c == '(' || c == ')')
     {
       start++;
       return GLToken(c == '(' ? GLToken::OPEN_PAR : GLToken::CLOSE_PAR, 0);
     }
   else if (c == '"')
     {
       GUTF8String str = annotation_string(start, compat);
       return GLToken(GLToken::OBJECT, new GLObject(GLObject::STRING, str));
     }
   else if (c=='-' || (c>='0' && c<='9'))
     {
       const char *here = start;
       long val = strtol(start, (char**) &start, 10);
       if (start > here)
         return GLToken(GLToken::OBJECT, new GLObject(val));
     }
   
   GUTF8String str;
   while(c != 0 && c != ')' && c != '(' && c != '"' && !isspace((unsigned char)c))
     {
       str += c;
       c = *++start;
     }
   if (c == 0)
     G_THROW(ByteStream::EndOfFile);
   else
     return GLToken(GLToken::OBJECT, new GLObject(GLObject::SYMBOL, str));
}

GLToken
GLParser::get_token(const char *&start)
{
  skip_white_space(start);
  return annotation_token(start, compat);
}

static GUTF8String
annotation_list_name(const GLToken &token, const char *parent)
{
  if (token.type != GLToken::OBJECT)
    G_THROW(GUTF8String(ERR_MSG("DjVuAnno.no_paren") "\t") + parent);
  if (token.object->get_type() == GLObject::NUMBER)
    G_THROW(GUTF8String(ERR_MSG("DjVuAnno.no_number") "\t") + parent);
  if (token.object->get_type() == GLObject::STRING)
    G_THROW(GUTF8String(ERR_MSG("DjVuAnno.no_string") "\t") + parent);
  return token.object->get_symbol();
}

// Build a list from the token source selected for this input. Legacy
// annotations can end without closing parentheses. Finish each pending
// list on EOF, but propagate all other parsing errors.
template<class NextToken>
static void
read_annotation_list(const char *parent, GPList<GLObject> &items,
                     const char *&start, NextToken next)
{
  DEBUG_MSG("GLParse::parse(): Parsing contents of object '" << parent << "'\n");
  DEBUG_MAKE_INDENT(3);
  for (;;)
    {
      const GLToken token = next(start);
      if (token.type == GLToken::CLOSE_PAR)
        return;
      if (token.type == GLToken::OBJECT)
        {
          items.append(token.object);
          continue;
        }
      if (isspace((unsigned char)*start))
        G_THROW(GUTF8String(ERR_MSG("DjVuAnno.paren") "\t") + parent);
      const GUTF8String name = annotation_list_name(next(start), parent);
      GPList<GLObject> children;
      G_TRY
        {
          read_annotation_list(name, children, start, next);
        }
      G_CATCH(exc)
        {
          if (exc.cmp_cause(ByteStream::EndOfFile))
            G_RETHROW;
        }
      G_ENDCATCH;
      items.append(new GLObject(name, children));
    }
}

void
GLParser::parse(const char *cur_name, GPList<GLObject> &items, const char *&start)
{
  read_annotation_list(cur_name, items, start,
                       [this](const char *&cursor) { return get_token(cursor); });
}

void 
GLParser::check_compat(const char *s)
{
  int state = 0;
  while (s && *s && !compat)
    {
      switch(state)
        {
        case 0:
          if (*s == '\"')
            state = '\"';
          break;
        case '\"':
          if (*s == '\"')
            state = 0;
          else if (*s == '\\')
            state = '\\';
          else if ((unsigned char)(*s)<0x20 || *s==0x7f)
            compat = true;
          break;
        case '\\':
          if (!strchr("01234567tnrbfva\"\\",*s))
            compat = true;
          state = '\"';
          break;
        }
      s += 1;
    }
}

void
GLParser::parse(const char * str)
{
   DEBUG_MSG("GLParser::parse(): parsing string contents\n");
   DEBUG_MAKE_INDENT(3);
   
   G_TRY
   {
      check_compat(str);
      parse("toplevel", list, str);
   } G_CATCH(exc)
   {
      if (exc.cmp_cause(ByteStream::EndOfFile))
        G_RETHROW;
   } G_ENDCATCH;
}

void
GLParser::print(ByteStream &str, int compact)
{
  print_annotation_list(list, str, compact);
}

static bool
named_annotation(const GLObject &item, const char *name)
{
  return item.get_type() == GLObject::LIST && item.get_name() == name;
}

static GP<GLObject>
find_annotation(const GPList<GLObject> &items, const char *name, bool last)
{
  GP<GLObject> result;
  for (GPosition pos = items; pos; ++pos)
    {
      const GP<GLObject> &item = items[pos];
      if (named_annotation(*item, name))
        {
          result = item;
          if (!last)
            break;
        }
    }
  return result;
}

GP<GLObject>
GLParser::get_object(const char *name, bool last)
{
  return find_annotation(list, name, last);
}

//***************************************************************************
//********************************** ANT ************************************
//***************************************************************************

static const char *zoom_strings[]={
  "default","page","width","one2one","stretch"};
static const int zoom_strings_size=sizeof(zoom_strings)/sizeof(const char *);

static const char *mode_strings[]={
  "default","color","fore","back","bw"};
static const int mode_strings_size=sizeof(mode_strings)/sizeof(const char *);

static const char *align_strings[]={
  "default","left","center","right","top","bottom"};
static const int align_strings_size=sizeof(align_strings)/sizeof(const char *);

#define PNOTE_TAG	"pnote"
#define BACKGROUND_TAG	"background"
#define ZOOM_TAG	"zoom"
#define MODE_TAG	"mode"
#define ALIGN_TAG	"align"
#define HALIGN_TAG	"halign"
#define VALIGN_TAG	"valign"
#define METADATA_TAG    "metadata"
#define XMP_TAG         "xmp"

static const unsigned long default_bg_color=0xffffffff;

DjVuANT::DjVuANT(void)
{
   bg_color=default_bg_color;
   zoom=0;
   mode=MODE_UNSPEC;
   hor_align=ver_align=ALIGN_UNSPEC;
}

DjVuANT::~DjVuANT()
{
}

// Both XML parameters and ANTa records use the same named presets.
// Bound the signed value before negation, including for INT_MIN.
static const char *
zoom_preset(int value)
{
  return value < 0 && value > -zoom_strings_size ? zoom_strings[-value] : nullptr;
}

static void
append_parameter(GUTF8String &out, const char *name, const GUTF8String &value)
{
  out += "<PARAM name=\"";
  out += name;
  out += "\" value=\"";
  out += value;
  out += "\" />\n";
}

GUTF8String
DjVuANT::get_paramtags(void) const
{
  GUTF8String out;
  if (zoom > 0)
    append_parameter(out, ZOOM_TAG, GUTF8String(zoom));
  else if (const char *preset = zoom_preset(zoom))
    append_parameter(out, ZOOM_TAG, preset);
  if (mode > MODE_UNSPEC && mode < mode_strings_size)
    append_parameter(out, MODE_TAG, mode_strings[mode]);
  if (hor_align > ALIGN_UNSPEC && hor_align < align_strings_size)
    append_parameter(out, HALIGN_TAG, align_strings[hor_align]);
  if (ver_align > ALIGN_UNSPEC && ver_align < align_strings_size)
    append_parameter(out, VALIGN_TAG, align_strings[ver_align]);
  if ((bg_color & 0xffffff) == bg_color)
    append_parameter(out, BACKGROUND_TAG, GUTF8String().format("#%06lX", bg_color));
  return out;
}

void
DjVuANT::writeParam(ByteStream &str_out) const
{
  str_out.writestring(get_paramtags());
}

// Keep the stream writer incremental, using the same fragments as the
// in-memory version, including the escaped name and trailing newline.
template<class Emit>
static void
emit_annotation_map(const GPList<GMapArea> &areas, const GUTF8String &name,
                    int height, Emit emit)
{
  emit("<MAP name=\""+name.toEscaped()+"\" >\n");
  for (GPosition pos = areas; pos; ++pos)
    emit(areas[pos]->get_xmltag(height));
  emit(GUTF8String("</MAP>\n"));
}

GUTF8String
DjVuANT::get_xmlmap(const GUTF8String &name, const int height) const
{
  GUTF8String result;
  emit_annotation_map(map_areas, name, height, [&](const GUTF8String &part) {
    result += part;
  });
  return result;
}

void
DjVuANT::writeMap(ByteStream &out, const GUTF8String &name, const int height) const
{
  emit_annotation_map(map_areas, name, height, [&](const GUTF8String &part) {
    out.writestring(part);
  });
}

GUTF8String
DjVuANT::read_raw(ByteStream & str)
{
  return str.getAsUTF8();
}

unsigned int 
DjVuANT::get_memory_usage() const
{
  return sizeof(DjVuANT);
}

unsigned char
DjVuANT::decode_comp(char ch1, char ch2)
{
   unsigned char dig1=0;
   if (ch1)
   {
      ch1=toupper(ch1);
      if (ch1>='0' && ch1<='9') dig1=ch1-'0';
      if (ch1>='A' && ch1<='F') dig1=10+ch1-'A';
      
      unsigned char dig2=0;
      if (ch2)
      {
	 ch2=toupper(ch2);
	 if (ch2>='0' && ch2<='9') dig2=ch2-'0';
	 if (ch2>='A' && ch2<='F') dig2=10+ch2-'A';
	 return (dig1 << 4) | dig2;
      }
      return dig1;
   }
   return 0;
}

unsigned long int
DjVuANT::cvt_color(const char * color, unsigned long int def)
{
   if (color[0]!='#') return def;

   unsigned long int color_rgb=0;
   color++;
   const char * start, * end;
   
      // Do blue
   end=color+strlen(color); start=end-2;
   if (start<color) start=color;
   if (end>start)
      color_rgb|=decode_comp(start[0], start+1<end ? start[1] : 0);
   
      // Do green
   end=color+strlen(color)-2; start=end-2;
   if (start<color) start=color;
   if (end>start)
      color_rgb|=decode_comp(start[0], start+1<end ? start[1] : 0) << 8;
   
      // Do red
   end=color+strlen(color)-4; start=end-2;
   if (start<color) start=color;
   if (end>start)
      color_rgb|=decode_comp(start[0], start+1<end ? start[1] : 0) << 16;

      // Do the fourth byte
   end=color+strlen(color)-6; start=end-2;
   if (start<color) start=color;
   if (end>start)
      color_rgb|=decode_comp(start[0], start+1<end ? start[1] : 0) << 24;
   
   return color_rgb;
}

// A scalar option uses the last matching list. A malformed value only
// resets that option, including a single axis of an alignment pair.
template<class Value, class Convert>
static Value
read_option(GLObject *obj, const char *tag, int arity, int index,
            Value fallback, Convert convert)
{
  (void)tag; // Only used in debug builds.
  G_TRY {
    if (obj && obj->get_list().size() == arity)
      {
        const GUTF8String value = (*obj)[index]->get_symbol();
        DEBUG_MSG(tag << "='" << value << "'\n");
        return convert(value);
      }
  } G_CATCH_ALL {} G_ENDCATCH;
  return fallback;
}

static int
option_index(const GUTF8String &value, const char *const *names, int count)
{
  for (int i = 0; i < count; ++i)
    if (value == names[i])
      return i;
  return 0;
}

static int
parse_zoom(const GUTF8String &zoom)
{
  const int preset = option_index(zoom, zoom_strings, zoom_strings_size);
  if (preset)
    return -preset;
  if (zoom[0] != 'd')
    G_THROW(ERR_MSG("DjVuAnno.bad_zoom"));
  return zoom.substr(1, zoom.length()).toInt();
}

static unsigned long int
read_bg_color(GLObject *obj)
{
  return read_option(obj, BACKGROUND_TAG, 1, 0, default_bg_color,
                     [](const GUTF8String &color) { return DjVuANT::cvt_color(color, 0xffffff); });
}

static int
read_zoom(GLObject *obj)
{
  return read_option(obj, ZOOM_TAG, 1, 0, int(DjVuANT::ZOOM_UNSPEC), parse_zoom);
}

static int
read_mode(GLObject *obj)
{
  return read_option(obj, MODE_TAG, 1, 0, int(DjVuANT::MODE_UNSPEC), [](const GUTF8String &mode) {
    return option_index(mode, mode_strings, mode_strings_size);
  });
}

static inline DjVuANT::alignment
legal_halign(const int i)
{
  DjVuANT::alignment retval;
  switch((DjVuANT::alignment)i)
  {
  case DjVuANT::ALIGN_LEFT:
  case DjVuANT::ALIGN_CENTER:
  case DjVuANT::ALIGN_RIGHT:
    retval=(DjVuANT::alignment)i;
    break;
  default:
    retval=DjVuANT::ALIGN_UNSPEC;
    break;
  }
  return retval;
}

static inline DjVuANT::alignment
legal_valign(const int i)
{
  DjVuANT::alignment retval;
  switch((DjVuANT::alignment)i)
  {
  case DjVuANT::ALIGN_CENTER:
  case DjVuANT::ALIGN_TOP:
  case DjVuANT::ALIGN_BOTTOM:
    retval=(DjVuANT::alignment)i;
    break;
  default:
    retval=DjVuANT::ALIGN_UNSPEC;
    break;
  }
  return retval;
}

static DjVuANT::alignment
read_hor_align(GLObject *obj)
{
  return read_option(obj, ALIGN_TAG, 2, 0, DjVuANT::ALIGN_UNSPEC, [](const GUTF8String &align) {
    return legal_halign(option_index(align, align_strings, align_strings_size));
  });
}

static DjVuANT::alignment
read_ver_align(GLObject *obj)
{
  return read_option(obj, ALIGN_TAG, 2, 1, DjVuANT::ALIGN_UNSPEC, [](const GUTF8String &align) {
    return legal_valign(option_index(align, align_strings, align_strings_size));
  });
}

typedef GMap<GUTF8String, GUTF8String> AnnotationMetadata;

static void
read_metadata_record(GLObject &record, AnnotationMetadata &result)
{
  const auto &items = record.get_list();
  for (GPosition pos = items; pos; ++pos)
    {
      GLObject &item = *items[pos];
      if (item.get_type() == GLObject::LIST)
        {
          const GUTF8String name = item.get_name();
          result[name] = item[0]->get_string();
        }
    }
}

static GP<GMapArea>
annotation_shape(GLObject &shape)
{
  if (shape.get_type() != GLObject::LIST)
    return 0;
  const GUTF8String name = shape.get_name();
  if (name == GMapArea::POLY_TAG)
    {
      DEBUG_MSG("it's a polygon.\n");
      const int points = shape.get_list().size()/2;
      GTArray<int> xx(points-1), yy(points-1);
      for (int i=0; i<points; ++i)
        {
          xx[i] = shape[2*i]->get_number();
          yy[i] = shape[2*i+1]->get_number();
        }
      return GP<GMapArea>(GMapPoly::create(xx, yy, points));
    }
  if (name != GMapArea::RECT_TAG && name != GMapArea::OVAL_TAG)
    return 0;
  const GRect bounds(shape[0]->get_number(), shape[1]->get_number(),
                     shape[2]->get_number(), shape[3]->get_number());
  if (name == GMapArea::RECT_TAG)
    {
      DEBUG_MSG("it's a rectangle.\n");
      return GP<GMapArea>(GMapRect::create(bounds));
    }
  DEBUG_MSG("it's an ellipse.\n");
  return GP<GMapArea>(GMapOval::create(bounds));
}

static void
annotation_border(GMapArea &area, GLObject &option)
{
  static const struct {
    const char *tag;
    GMapArea::BorderType type;
  } borders[] = {
    {GMapArea::NO_BORDER_TAG, GMapArea::NO_BORDER},
    {GMapArea::XOR_BORDER_TAG, GMapArea::XOR_BORDER},
    {GMapArea::SOLID_BORDER_TAG, GMapArea::SOLID_BORDER},
    {GMapArea::SHADOW_IN_BORDER_TAG, GMapArea::SHADOW_IN_BORDER},
    {GMapArea::SHADOW_OUT_BORDER_TAG, GMapArea::SHADOW_OUT_BORDER},
    {GMapArea::SHADOW_EIN_BORDER_TAG, GMapArea::SHADOW_EIN_BORDER},
    {GMapArea::SHADOW_EOUT_BORDER_TAG, GMapArea::SHADOW_EOUT_BORDER}
  };
  const GUTF8String name = option.get_name();
  for (const auto &border : borders)
    if (name == border.tag)
      {
        area.border_type = border.type;
        const GPList<GLObject> &args = option.get_list();
        for (GPosition pos=args; pos; ++pos)
          {
            GLObject &arg = *args[pos];
            if (arg.get_type() == GLObject::SYMBOL)
              area.border_color = DjVuANT::cvt_color(arg.get_symbol(), 0xff);
            else if (arg.get_type() == GLObject::NUMBER)
              area.border_width = arg.get_number();
          }
        return;
      }
}

static GP<GMapArea>
annotation_link(GLObject &obj)
{
  GUTF8String url;
  GUTF8String target = GMapArea::TARGET_SELF;
  GLObject &link = *obj[0];
  if (link.get_type() == GLObject::LIST)
    {
      if (link.get_name() != GMapArea::URL_TAG)
        G_THROW(ERR_MSG("DjVuAnno.bad_url"));
      url = link[0]->get_string();
      target = link[1]->get_string();
    }
  else
    url = link.get_string();
  const GUTF8String comment = obj[1]->get_string();
  DEBUG_MSG("found maparea '" << comment << "' (" << url << ":" << target << ")\n");
  GP<GMapArea> area = annotation_shape(*obj[2]);
  if (!area)
    return 0;
  area->url = url;
  area->target = target;
  area->comment = comment;
  for (int i=3; i<obj.get_list().size(); ++i)
    {
      GLObject &option = *obj[i];
      if (option.get_type() != GLObject::LIST)
        continue;
      const GUTF8String name = option.get_name();
      if (name == GMapArea::BORDER_AVIS_TAG)
        area->border_always_visible = true;
      else if (name == GMapArea::HILITE_TAG)
        {
          const GPList<GLObject> &args = option.get_list();
          GLObject &color = *args[args.firstpos()];
          if (color.get_type() == GLObject::SYMBOL)
            area->hilite_color = DjVuANT::cvt_color(color.get_symbol(), 0xff);
        }
      else
        annotation_border(*area, option);
    }
  return area;
}

static void
append_link(GLObject &record, GPList<GMapArea> &areas)
{
  GP<GMapArea> area = annotation_link(record);
  if (area)
    areas.append(area);
}

// The parser owns all nodes until the conversion finishes. Retain the last
// scalar record even if it is malformed. Earlier values must not resurface.
namespace {
struct ViewRecords
{
  GLObject *background = nullptr;
  GLObject *zoom = nullptr;
  GLObject *mode = nullptr;
  GLObject *align = nullptr;
};
}

static void
remember_option(ViewRecords &view, const GUTF8String &name, GLObject &record)
{
  if (name == BACKGROUND_TAG)
    view.background = &record;
  else if (name == ZOOM_TAG)
    view.zoom = &record;
  else if (name == MODE_TAG)
    view.mode = &record;
  else if (name == ALIGN_TAG)
    view.align = &record;
}

// Scan the outer list once. Collections accumulate in file order. A bad
// item ends only its own record. An empty XMP string is a successful read.
// Legacy single-field callers can request just one collection.
static void
scan_annotations(GLParser &parser, ViewRecords *view, GPList<GMapArea> *areas,
                 AnnotationMetadata *metadata, GUTF8String *xmp)
{
  const auto &list = parser.get_list();
  for (GPosition pos = list; pos; ++pos)
    {
      GLObject &record = *list[pos];
      if (record.get_type() != GLObject::LIST)
        continue;
      const GUTF8String name = record.get_name();
      G_TRY {
        if (areas && name == GMapArea::MAPAREA_TAG)
          append_link(record, *areas);
        else if (metadata && name == METADATA_TAG)
          read_metadata_record(record, *metadata);
        else if (xmp && name == XMP_TAG && record.get_list().size())
          {
            *xmp = record[0]->get_string();
            xmp = nullptr;
          }
        else if (view)
          remember_option(*view, name, record);
      } G_CATCH_ALL {} G_ENDCATCH;
    }
}

static void
decode_annotations(DjVuANT &dest, GLParser &parser)
{
  ViewRecords view;
  GPList<GMapArea> areas;
  AnnotationMetadata metadata;
  GUTF8String xmp;
  scan_annotations(parser, &view, &areas, &metadata, &xmp);
  dest.bg_color = read_bg_color(view.background);
  dest.zoom = read_zoom(view.zoom);
  dest.mode = read_mode(view.mode);
  dest.hor_align = read_hor_align(view.align);
  dest.ver_align = read_ver_align(view.align);
  dest.map_areas = areas;
  dest.metadata = metadata;
  dest.xmpmetadata = xmp;
}

// Parse the current records first for merge, before consuming input.
// The parser checks compatibility separately for each byte sequence.
template<class Read>
static void
read_annotations(DjVuANT &dest, Read read, bool merge)
{
  GLParser parser;
  if (merge)
    parser.parse(dest.encode_raw());
  parser.parse(read());
  decode_annotations(dest, parser);
}

void
DjVuANT::decode(ByteStream &str)
{
  read_annotations(*this, [&]() { return read_raw(str); }, false);
}

void
DjVuANT::merge(ByteStream &str)
{
  read_annotations(*this, [&]() { return read_raw(str); }, true);
}

static void
erase_annotations(GPList<GLObject> &items, const char *name)
{
  GPosition next = items;
  while (next)
    {
      GPosition current = next;
      ++next;
      if (named_annotation(*items[current], name))
        items.del(current);
    }
}

// Private parser methods were exported by older libraries. Static methods
// keep their exact parameter and return types (including indirect returns).
// Only decode takes an implicit object pointer. Keep compiler-generated
// member linkage on all other ABIs.
#if DJVU_LEGACY_ITANIUM_X64
namespace legacy_ant {
unsigned long get_bg_color(GLParser &) __asm__("_ZN4DJVU7DjVuANT12get_bg_colorERNS_8GLParserE");
int get_zoom(GLParser &) __asm__("_ZN4DJVU7DjVuANT8get_zoomERNS_8GLParserE");
int get_mode(GLParser &) __asm__("_ZN4DJVU7DjVuANT8get_modeERNS_8GLParserE");
DjVuANT::alignment get_hor_align(GLParser &) __asm__("_ZN4DJVU7DjVuANT13get_hor_alignERNS_8GLParserE");
DjVuANT::alignment get_ver_align(GLParser &) __asm__("_ZN4DJVU7DjVuANT13get_ver_alignERNS_8GLParserE");
GPList<GMapArea> get_map_areas(GLParser &) __asm__("_ZN4DJVU7DjVuANT13get_map_areasERNS_8GLParserE");
AnnotationMetadata get_metadata(GLParser &) __asm__("_ZN4DJVU7DjVuANT12get_metadataERNS_8GLParserE");
GUTF8String get_xmpmetadata(GLParser &) __asm__("_ZN4DJVU7DjVuANT15get_xmpmetadataERNS_8GLParserE");
void del_all_items(const char *, GLParser &) __asm__("_ZN4DJVU7DjVuANT13del_all_itemsEPKcRNS_8GLParserE");
void decode(DjVuANT *, GLParser &) __asm__("_ZN4DJVU7DjVuANT6decodeERNS_8GLParserE");
void decode(DjVuANT *dest, GLParser &parser)
{
  decode_annotations(*dest, parser);
}
}
#else
using legacy_ant = DjVuANT;
void DjVuANT::decode(GLParser &parser)
{
  decode_annotations(*this, parser);
}
#endif

unsigned long legacy_ant::get_bg_color(GLParser &parser)
{
  return read_bg_color(parser.get_object(BACKGROUND_TAG));
}

int legacy_ant::get_zoom(GLParser &parser)
{
  return read_zoom(parser.get_object(ZOOM_TAG));
}

int legacy_ant::get_mode(GLParser &parser)
{
  return read_mode(parser.get_object(MODE_TAG));
}

DjVuANT::alignment legacy_ant::get_hor_align(GLParser &parser)
{
  return read_hor_align(parser.get_object(ALIGN_TAG));
}

DjVuANT::alignment legacy_ant::get_ver_align(GLParser &parser)
{
  return read_ver_align(parser.get_object(ALIGN_TAG));
}

GPList<GMapArea> legacy_ant::get_map_areas(GLParser &parser)
{
  GPList<GMapArea> areas;
  scan_annotations(parser, nullptr, &areas, nullptr, nullptr);
  return areas;
}

AnnotationMetadata legacy_ant::get_metadata(GLParser &parser)
{
  AnnotationMetadata metadata;
  scan_annotations(parser, nullptr, nullptr, &metadata, nullptr);
  return metadata;
}

GUTF8String legacy_ant::get_xmpmetadata(GLParser &parser)
{
  GUTF8String xmp;
  scan_annotations(parser, nullptr, nullptr, nullptr, &xmp);
  return xmp;
}

void legacy_ant::del_all_items(const char *name, GLParser &parser)
{
  erase_annotations(parser.get_list(), name);
}

static const char *
alignment_name(DjVuANT::alignment value)
{
  if (value < DjVuANT::ALIGN_UNSPEC || value >= align_strings_size)
    return align_strings[DjVuANT::ALIGN_UNSPEC];
  return align_strings[value];
}

static void
write_view_options(GLParser &parser, const DjVuANT &ant)
{
  GUTF8String buffer;
  if (ant.bg_color != default_bg_color)
    {
      buffer.format("(" BACKGROUND_TAG " #%06lX)", ant.bg_color & 0xffffffUL);
      parser.parse(buffer);
    }
  const char *preset = zoom_preset(ant.zoom);
  if (ant.zoom > 0 || preset)
    {
      GUTF8String zoom = preset ? GUTF8String(preset) : "d" + GUTF8String(ant.zoom);
      parser.parse("(" ZOOM_TAG " " + zoom + ")");
    }
  if (ant.mode > DjVuANT::MODE_UNSPEC && ant.mode < mode_strings_size)
    parser.parse("(" MODE_TAG " " + GUTF8String(mode_strings[ant.mode]) + ")");
  if (ant.hor_align != DjVuANT::ALIGN_UNSPEC || ant.ver_align != DjVuANT::ALIGN_UNSPEC)
    parser.parse(GUTF8String("(" ALIGN_TAG " ") + alignment_name(ant.hor_align)
                 + " " + alignment_name(ant.ver_align) + ")");
}

static void
write_metadata(GLParser &parser, const AnnotationMetadata &metadata,
               const GUTF8String &xmp)
{
  if (!metadata.isempty())
    {
      GUTF8String text("(" METADATA_TAG);
      for (GPosition pos = metadata; pos; ++pos)
        text += " (" + metadata.key(pos) + " " + make_c_string(metadata[pos]) + ")";
      parser.parse(text + " )");
    }
  if (!!xmp)
    parser.parse("(" XMP_TAG " " + make_c_string(xmp) + ")");
}

static void
write_links(GLParser &parser, const GPList<GMapArea> &areas)
{
  for (GPosition pos = areas; pos; ++pos)
    parser.parse(areas[pos]->print());
}

// Use the records actually emitted by the encoder, including its rules
// for omitted defaults and unsupported options. Every record has a tag.
static bool
collect_annotations(const DjVuANT &ant, ByteStream *output)
{
  GLParser parser;
  write_view_options(parser, ant);
  write_metadata(parser, ant.metadata, ant.xmpmetadata);
  write_links(parser, ant.map_areas);
  if (output)
    parser.print(*output, 1);
  return !parser.get_list().isempty();
}

// Keep the temporary stream private to the printer. Both destinations
// receive the same complete record sequence at position zero.
template<class Emit>
static void
print_annotations(const DjVuANT &ant, Emit emit)
{
  const auto stream = ByteStream::create();
  collect_annotations(ant, stream);
  stream->seek(0);
  emit(*stream, stream->size());
}

void
DjVuANT::encode(ByteStream &bs)
{
  print_annotations(*this, [&](ByteStream &stream, int size) {
    if (size)
      bs.copy(stream, size);
  });
}

GUTF8String
DjVuANT::encode_raw(void) const
{
  GUTF8String text;
  print_annotations(*this, [&](ByteStream &stream, int size) {
    stream.read(text.getbuf(size), size);
  });
  return text;
}

bool
DjVuANT::is_empty(void) const
{
  return !collect_annotations(*this, nullptr);
}

static void
clone_links(const GPList<GMapArea> &areas, GPList<GMapArea> &result)
{
  result.empty();
  for (GPosition pos = areas; pos; ++pos)
    result.append(areas[pos]->get_copy());
}

GP<DjVuANT>
DjVuANT::copy(void) const
{
  GP<DjVuANT> ant = new DjVuANT(*this);
  clone_links(map_areas, ant->map_areas);
  return ant;
}

//***************************************************************************
//******************************** DjVuAnno *********************************
//***************************************************************************

GUTF8String
DjVuAnno::get_xmlmap(const GUTF8String &name,const int height) const
{
  return ant
    ?(ant->get_xmlmap(name,height))
    :("<MAP name=\""+name.toEscaped()+"\"/>\n");
}

void
DjVuAnno::writeMap(ByteStream &str_out,const GUTF8String &name,const int height) const
{
  if(ant)
  {
    ant->writeMap(str_out,name,height);
  }else
  {
    str_out.writestring(get_xmlmap(name,height));
  }
}

GUTF8String
DjVuAnno::get_paramtags(void) const
{
  return ant
    ?(ant->get_paramtags())
    :GUTF8String();
}

void
DjVuAnno::writeParam(ByteStream &str_out) const
{
  str_out.writestring(get_paramtags());
}


static void
read_annotation(GP<DjVuANT> &ant, const PagePayload &payload)
{
  const GP<ByteStream> input = payload.open();
  if (ant)
    ant->merge(*input);
  else
    {
      ant = DjVuANT::create();
      ant->decode(*input);
    }
}

void
DjVuAnno::decode(const GP<ByteStream> &gbs)
{
  read_page_chunks(gbs, "ANTa", "ANTz", ant, read_annotation);
}

void
DjVuAnno::encode(const GP<ByteStream> &gbs)
{
  write_page_chunk(gbs, "ANTz", ant, [](DjVuANT &value, const GP<ByteStream> &output) {
    value.encode(*output);
  });
}

GP<DjVuAnno>
DjVuAnno::copy(void) const
{
   GP<DjVuAnno> anno= new DjVuAnno;
      // Copy any primitives (if any)
   *anno=*this;
      // Copy each substructure
   if (ant) anno->ant = ant->copy();
   return anno;
}

void
DjVuAnno::merge(const GP<DjVuAnno> & anno)
{
   if (anno)
   {
      GP<ByteStream> gstr=ByteStream::create();
      encode(gstr);
      anno->encode(gstr);
      gstr->seek(0);
      decode(gstr);
   }
}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

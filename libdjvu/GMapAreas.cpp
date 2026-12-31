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

#include "GMapAreas.h"
#include "GException.h"
#include "debug.h"

#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif


/****************************************************************************
***************************** GMapArea definition ***************************
****************************************************************************/

const char GMapArea::MAPAREA_TAG[] = 		"maparea";
const char GMapArea::RECT_TAG[] = 		"rect";
const char GMapArea::POLY_TAG[] = 		"poly";
const char GMapArea::OVAL_TAG[] = 		"oval";
const char GMapArea::NO_BORDER_TAG[] = 		"none";
const char GMapArea::XOR_BORDER_TAG[] = 	"xor";
const char GMapArea::SOLID_BORDER_TAG[] = 	"border";
const char GMapArea::SHADOW_IN_BORDER_TAG[] = 	"shadow_in";
const char GMapArea::SHADOW_OUT_BORDER_TAG[] = 	"shadow_out";
const char GMapArea::SHADOW_EIN_BORDER_TAG[] = 	"shadow_ein";
const char GMapArea::SHADOW_EOUT_BORDER_TAG[] = "shadow_eout";
const char GMapArea::BORDER_AVIS_TAG[] = 	"border_avis";
const char GMapArea::HILITE_TAG[] = 		"hilite";
const char GMapArea::URL_TAG[] = 		"url";
const char GMapArea::TARGET_SELF[] = 		"_self";
static const char zero_width[] = ERR_MSG("GMapAreas.zero_width");
static const char zero_height[] = ERR_MSG("GMapAreas.zero_height");
static const char width_1[] = ERR_MSG("GMapAreas.width_1");
static const char width_3_32 [] = ERR_MSG("GMapAreas.width_3-32");
static const char error_poly_border [] = ERR_MSG("GMapAreas.poly_border");
static const char error_poly_hilite [] = ERR_MSG("GMapAreas.poly_hilite");
static const char error_oval_border [] = ERR_MSG("GMapAreas.oval_border");
static const char error_oval_hilite [] = ERR_MSG("GMapAreas.oval_hilite");
static const char error_too_few_points [] = ERR_MSG("GMapAreas.too_few_points");
static const char error_intersect [] = ERR_MSG("GMapAreas.intersect");

GMapArea::~GMapArea() {}

GMapRect::~GMapRect() {}

GMapPoly::~GMapPoly() {}

GMapOval::~GMapOval() {}

void
GMapArea::initialize_bounds(void)
{
   xmin=gma_get_xmin();
   xmax=gma_get_xmax();
   ymin=gma_get_ymin();
   ymax=gma_get_ymax();
   bounds_initialized=true;
}

int
GMapArea::get_xmin(void) const
{
   if (!bounds_initialized)
     const_cast<GMapArea *>(this)->initialize_bounds();
   return xmin;
}

int
GMapArea::get_ymin(void) const
{
   if (!bounds_initialized)
     const_cast<GMapArea *>(this)->initialize_bounds();
   return ymin;
}

int
GMapArea::get_xmax(void) const
{
   if (!bounds_initialized)
     const_cast<GMapArea *>(this)->initialize_bounds();
   return xmax;
}

int
GMapArea::get_ymax(void) const
{
   if (!bounds_initialized)
     const_cast<GMapArea *>(this)->initialize_bounds();
   return ymax;
}

GRect
GMapArea::get_bound_rect(void) const
{
   return GRect(get_xmin(), get_ymin(), get_xmax()-get_xmin(),
		get_ymax()-get_ymin());
}

void
GMapArea::move(int dx, int dy)
{
   if (dx || dy)
   {
     if (bounds_initialized)
     {
        xmin+=dx;
        ymin+=dy;
        xmax+=dx;
        ymax+=dy;
     }
     gma_move(dx, dy);
   }
}

void
GMapArea::resize(int new_width, int new_height)
{
   if (get_xmax()-get_xmin()!=new_width ||
       get_ymax()-get_ymin()!=new_height)
   {
     gma_resize(new_width, new_height);
     bounds_initialized=false;
   }
}

void
GMapArea::transform(const GRect & grect)
{
   if (grect.xmin!=get_xmin() || grect.ymin!=get_ymin() ||
       grect.xmax!=get_xmax() || grect.ymax!=get_ymax())
   {
     gma_transform(grect);
     bounds_initialized=false;
   }
}

char const * const
GMapArea::check_object(void)
{
   char const *retval;
   if (get_xmax()==get_xmin())
   {
     retval=zero_width;
   }
   else if (get_ymax()==get_ymin())
   {
     retval=zero_height;
   }
   else if ((border_type==XOR_BORDER ||
       border_type==SOLID_BORDER) && border_width!=1)
   {
     retval=width_1;
   }
   else if ((border_type==SHADOW_IN_BORDER ||
       border_type==SHADOW_OUT_BORDER ||
       border_type==SHADOW_EIN_BORDER ||
       border_type==SHADOW_EOUT_BORDER)&&
       (border_width<3 || border_width>32))
   {
     retval=width_3_32;
   }else
   {
     retval=gma_check_object();
   }
   return retval;
}

bool
GMapArea::is_point_inside(int x, int y) const
{
   if (!bounds_initialized)
     const_cast<GMapArea *>(this)->initialize_bounds();
   return (x>=xmin && x<xmax && y>=ymin && y<ymax) ?
	      gma_is_point_inside(x, y) : false;
}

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
          sprintf(buf, "\\%03o", (int)(((unsigned char*)data)[span]));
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

static void require_valid_area(const char *error)
{
  if (error[0])
    G_THROW(error);
}

static GUTF8String print_link(const GUTF8String &url, const GUTF8String &target)
{
  const GUTF8String quoted_url = make_c_string(url);
  const GUTF8String quoted_target = make_c_string(target);
  // Compare the encoded target to preserve the existing wire format.
  if (quoted_target == GMapArea::TARGET_SELF)
    return quoted_url;
  return GUTF8String('(') + GMapArea::URL_TAG + " " + quoted_url + " " + quoted_target + ")";
}

GUTF8String
GMapArea::print(void)
{
   require_valid_area(check_object());
   const GUTF8String URL = print_link(url, target);
   GUTF8String comment1 = make_c_string(comment);
   
   GUTF8String border_color_str;
   border_color_str.format("#%02X%02X%02X",
	   (border_color & 0xff0000) >> 16,
	   (border_color & 0xff00) >> 8,
	   (border_color & 0xff));

   static const GUTF8String left('(');
   static const GUTF8String right(')');
   static const GUTF8String space(' ');
   GUTF8String border_type_str;
   switch(border_type)
   {
      case NO_BORDER:
        border_type_str=left+NO_BORDER_TAG+right;
        break;
      case XOR_BORDER:
        border_type_str=left+XOR_BORDER_TAG+right;
        break;
      case SOLID_BORDER:
        border_type_str=left+SOLID_BORDER_TAG+space+border_color_str+right;
        break;
      case SHADOW_IN_BORDER:
        border_type_str=left+SHADOW_IN_BORDER_TAG+space+GUTF8String(border_width)+right;
        break;
      case SHADOW_OUT_BORDER:
        border_type_str=left+SHADOW_OUT_BORDER_TAG+space+GUTF8String(border_width)+right;
        break;
      case SHADOW_EIN_BORDER:
        border_type_str=left+SHADOW_EIN_BORDER_TAG+space+GUTF8String(border_width)+right;
        break;
      case SHADOW_EOUT_BORDER:
        border_type_str=left+SHADOW_EOUT_BORDER_TAG+space+GUTF8String(border_width)+right;
        break;
      default:
        border_type_str=left+XOR_BORDER_TAG+right;
        break;
   }

   GUTF8String hilite_str;
   if (hilite_color!=0xffffffff)
   {
      hilite_str.format("(%s #%02X%02X%02X)",
	      HILITE_TAG, (hilite_color & 0xff0000) >> 16,
	      (hilite_color & 0xff00) >> 8,
	      (hilite_color & 0xff));
   }
   
   GUTF8String total=left+MAPAREA_TAG+space+URL+space+comment1+space+gma_print()+border_type_str;
   if (border_always_visible)
     total+=space+left+BORDER_AVIS_TAG+right;
   if ( hilite_str.length() > 0 )
     total+=space+hilite_str;
   total+=right;
   return total;
}

/*
void 
GMapArea::map(GRectMapper &mapper)
{
    get_bound_rect();
    GRect rect = GRect(xmin, ymin, xmax, ymax);
    mapper.map(rect);
    xmin = rect.xmin;
    ymin = rect.ymin;
    xmax = rect.xmax;
    ymax = rect.ymax;
    clear_bounds();
}
void 
GMapArea::unmap(GRectMapper &mapper)
{
    get_bound_rect();
    GRect rect = GRect(xmin, ymin, xmax, ymax);
    mapper.unmap(rect);
    xmin = rect.xmin;
    ymin = rect.ymin;
    xmax = rect.xmax;
    ymax = rect.ymax;
    clear_bounds();
}
*/


static void append_point(GList<int> &coords, int x, int y)
{
  coords.append(x);
  coords.append(y);
}

/// Virtual function generating a list of defining coordinates
/// (default are the opposite corners of the enclosing rectangle)
void GMapArea::get_coords( GList<int> & CoordList ) const
{
  append_point(CoordList, get_xmin(), get_ymin());
  append_point(CoordList, get_xmax(), get_ymax());
}


/****************************************************************************
**************************** GMapRect definition ****************************
****************************************************************************/

void
GMapRect::gma_resize(int new_width, int new_height)
{
   xmax=xmin+new_width;
   ymax=ymin+new_height;
}

void
GMapRect::gma_transform(const GRect & grect)
{
   xmin=grect.xmin; ymin=grect.ymin;
   xmax=grect.xmax; ymax=grect.ymax;
}

GUTF8String
GMapRect::gma_print(void)
{
   GUTF8String buffer;
   return buffer.format("(%s %d %d %d %d) ",
	   RECT_TAG, xmin, ymin, xmax-xmin, ymax-ymin);
}

void 
GMapRect::map(GRectMapper &mapper)
{
    get_bound_rect();
    GRect rect;
    rect.xmin = xmin;
    rect.xmax = xmax;
    rect.ymin = ymin;
    rect.ymax = ymax;
    mapper.map(rect);
    xmin = rect.xmin;
    ymin = rect.ymin;
    xmax = rect.xmax;
    ymax = rect.ymax;
    clear_bounds();
}
void 
GMapRect::unmap(GRectMapper &mapper)
{
    get_bound_rect();
    GRect rect;
    rect.xmin = xmin;
    rect.xmax = xmax;
    rect.ymin = ymin;
    rect.ymax = ymax;
    mapper.unmap(rect);
    xmin = rect.xmin;
    ymin = rect.ymin;
    xmax = rect.xmax;
    ymax = rect.ymax;
    clear_bounds();
}

/****************************************************************************
**************************** GMapPoly definition ****************************
****************************************************************************/

inline int
GMapPoly::sign(int x) { return x<0 ? -1 : x>0 ? 1 : 0; }

// The polygon edge test includes the right and top edges, unlike
// the half-open pixel bounds used by GRect::contains.
static bool
inside_closed_rect(const GRect &rect, int x, int y)
{
  return x >= rect.xmin && x <= rect.xmax && y >= rect.ymin && y <= rect.ymax;
}

bool
GMapPoly::does_side_cross_rect(const GRect & grect, int side)
{
   int x1=xx[side], x2=xx[(side+1)%points];
   int y1=yy[side], y2=yy[(side+1)%points];
   int xmin=x1<x2 ? x1 : x2;
   int ymin=y1<y2 ? y1 : y2;
   int xmax=x1<x2 ? x2 : x1;
   int ymax=y1<y2 ? y2 : y1;

   if (xmax<grect.xmin || xmin>grect.xmax ||
       ymax<grect.ymin || ymin>grect.ymax)
     return false;

   return
     inside_closed_rect(grect, x1, y1) || inside_closed_rect(grect, x2, y2) ||
     do_segments_intersect(grect.xmin, grect.ymin, grect.xmax, grect.ymax,
			   x1, y1, x2, y2) ||
     do_segments_intersect(grect.xmax, grect.ymin, grect.xmin, grect.ymax,
			   x1, y1, x2, y2);
}

// Return the sign of a*b - c*d. Each factor is the difference of two
// int coordinates. Products of magnitudes fit uint64_t, but their signed
// difference need not fit int64_t.
static int
compare_products(int64_t a, int64_t b, int64_t c, int64_t d)
{
  const auto magnitude = [](int64_t n) -> uint64_t { return n < 0 ? -n : n; };
  const uint64_t left = magnitude(a) * magnitude(b);
  const uint64_t right = magnitude(c) * magnitude(d);
  const bool left_negative = left && ((a < 0) != (b < 0));
  const bool right_negative = right && ((c < 0) != (d < 0));
  if (left_negative != right_negative)
    return left_negative ? -1 : 1;
  const int order = (left > right) - (left < right);
  return left_negative ? -order : order;
}

static int
side_of_edge(int x, int y, int x1, int y1, int x2, int y2)
{
  return compare_products(int64_t(x)-x1, int64_t(y2)-y1,
                          int64_t(y)-y1, int64_t(x2)-x1);
}

bool
GMapPoly::is_projection_on_segment(int x, int y, int x1, int y1, int x2, int y2)
{
  const int64_t dx = int64_t(x2)-x1, dy = int64_t(y2)-y1;
  const int first = compare_products(int64_t(x)-x1, dx, int64_t(y1)-y, dy);
  const int last = compare_products(int64_t(x)-x2, dx, int64_t(y2)-y, dy);
  return first * last <= 0;
}

bool
GMapPoly::do_segments_intersect(int x11, int y11, int x12, int y12,
                                int x21, int y21, int x22, int y22)
{
  const int first = side_of_edge(x11, y11, x21, y21, x22, y22);
  const int last = side_of_edge(x12, y12, x21, y21, x22, y22);
  if (!first && !last)
    return is_projection_on_segment(x11, y11, x21, y21, x22, y22) ||
           is_projection_on_segment(x12, y12, x21, y21, x22, y22) ||
           is_projection_on_segment(x21, y21, x11, y11, x12, y12) ||
           is_projection_on_segment(x22, y22, x11, y11, x12, y12);
  return first * last <= 0 && side_of_edge(x21, y21, x11, y11, x12, y12) *
                              side_of_edge(x22, y22, x11, y11, x12, y12) <= 0;
}

bool
GMapPoly::are_segments_parallel(int x11, int y11, int x12, int y12,
                               int x21, int y21, int x22, int y22)
{
  return compare_products(int64_t(x12)-x11, int64_t(y22)-y21,
                          int64_t(y12)-y11, int64_t(x22)-x21) == 0;
}

char const * const
GMapPoly::check_data(void)
{
  if ((open && points<2) || (!open && points<3))
    return error_too_few_points;
  for(int i=0;i<sides;i++)
    {
      for(int j=i+2;j<sides;j++)
	{
	  if (i != (j+1)%points )
	    if (do_segments_intersect(xx[i], yy[i], xx[i+1], yy[i+1],
				      xx[j], yy[j], xx[(j+1)%points], yy[(j+1)%points]))
	      return error_intersect;
	}
    }
  return "";
}

// Skip redundant vertices by writing each retained prefix in place.
// A span of one compares two points. A span of two compares two edges.
// The final vertex is handled separately because a repeated closing
// point removes the *first* vertex, rotating the serialized polygon.
template<class Copy, class Redundant>
static int
compact_vertices(int count, bool open, int span, Copy copy, Redundant redundant)
{
  int start = 0;
  if (count > span + 1)
    {
      int next = span;
      for (int read = span; read < count - 1; ++read)
        {
          if (redundant(next - span, next - 1, read))
            --next;
          if (next != read)
            copy(next, read);
          ++next;
        }
      if (next != count - 1)
        copy(next, count - 1);
      start = next - span;
      count = next + 1;
    }

  // Keep the original wraparound rule at the seam. An open path can
  // drop a repeated endpoint but never joins its last edge to its first.
  for (int i = start; i < count - open; ++i)
    while ((!open || span == 1 || i + span < count) &&
           redundant(i, (i+1) % count, (i+span) % count))
      {
        for (int k = (i+1) % count; k < count - 1; ++k)
          copy(k, k+1);
        if (!--count)
          return 0;
      }
  return count;
}

void
GMapPoly::optimize_data(void)
{
  const auto copy = [this](int dest, int source) {
    xx[dest] = xx[source];
    yy[dest] = yy[source];
  };
  const int distinct = compact_vertices(points, open, 1, copy, [this](int a, int, int b) {
    return xx[a] == xx[b] && yy[a] == yy[b];
  });
  const int kept = compact_vertices(distinct, open, 2, copy, [this](int a, int b, int c) {
    return are_segments_parallel(xx[a], yy[a], xx[b], yy[b], xx[b], yy[b], xx[c], yy[c]);
  });
  if (kept != points)
    {
      points = kept;
      sides = points - (open && points > 0);
      clear_bounds();
    }
}

bool
GMapPoly::gma_is_point_inside(const int xin, const int yin) const
{
  if (open)
    return false;
  int intersections = 0;
  for (int i = 0; i < points; ++i)
    {
      const int before = yy[i];
      if (before == yin)
        continue;
      const int start = i;
      while (yy[(i+1)%points] == yin)
        ++i;
      if (start != i)
        {
          // A run of vertices lies on the horizontal ray.
          const int a = xx[(start+1)%points], b = xx[i%points];
          if ((a <= xin && xin <= b) || (b <= xin && xin <= a))
            return true;
        }
      const int after = yy[(i+1)%points];
      if ((before < yin) == (after < yin))
        continue;

      // For a crossing edge a point strictly to its right has the sign
      // of the vertical step. No far endpoint needs to be constructed.
      const int side = side_of_edge(xin, yin, xx[i%points], yy[i%points],
                                    xx[(i+1)%points], after);
      if (!side)
        return true;
      if ((side < 0) != (after < yy[i%points]))
        ++intersections;
    }
  return (intersections % 2) != 0;
}

// Keep private operations out of LLVM-MinGW's automatic DLL exports.
#if defined(__MINGW32__) && defined(__clang__)
__attribute__((always_inline))
#endif
inline int
GMapPoly::Axis::minimum(int count) const
{
  if (!count)
    return 0;
  int low = values[0];
  for (int i = 1; i < count; ++i)
    if (values[i] < low)
      low = values[i];
  return low;
}

#if defined(__MINGW32__) && defined(__clang__)
__attribute__((always_inline))
#endif
inline int
GMapPoly::Axis::upper_bound(int count) const
{
  if (!count)
    return 0;
  int high = values[0];
  for (int i = 1; i < count; ++i)
    if (values[i] > high)
      high = values[i];
  return high == INT_MAX ? INT_MAX : high + 1;
}

inline void
GMapPoly::Axis::scale(int count, int from, int span, int to, int new_span)
{
  for (int i = 0; i < count; ++i)
    values[i] = to + (values[i] - from) * new_span / span;
}

int
GMapPoly::gma_get_xmin(void) const
{
  return xx.minimum(points);
}

int
GMapPoly::gma_get_xmax(void) const
{
  return xx.upper_bound(points);
}

int
GMapPoly::gma_get_ymin(void) const
{
  return yy.minimum(points);
}

int
GMapPoly::gma_get_ymax(void) const
{
  return yy.upper_bound(points);
}

void
GMapPoly::gma_move(int dx, int dy)
{
   for(int i=0;i<points;i++)
   {
      xx[i]+=dx; yy[i]+=dy;
   }
}

void
GMapPoly::gma_resize(int new_width, int new_height)
{
  const GRect bounds = get_bound_rect();
  xx.scale(points, bounds.xmin, bounds.width(), bounds.xmin, new_width);
  yy.scale(points, bounds.ymin, bounds.height(), bounds.ymin, new_height);
}

void
GMapPoly::gma_transform(const GRect &grect)
{
  const GRect bounds = get_bound_rect();
  xx.scale(points, bounds.xmin, bounds.width(), grect.xmin, grect.width());
  yy.scale(points, bounds.ymin, bounds.height(), grect.ymin, grect.height());
}

char const * const
GMapPoly::gma_check_object(void) const
{
   const char * str;
   str=(border_type!=NO_BORDER &&
        border_type!=SOLID_BORDER &&
        border_type!=XOR_BORDER) ? error_poly_border:
       ((hilite_color!=0xffffffff) ? error_poly_hilite:"");
   return str;
}

GMapPoly::GMapPoly(const int * _xx, const int * _yy, int _points, bool _open) :
   open(_open), points(_points)
{
   sides=points-(open!=0);
   
   xx.resize(points-1); yy.resize(points-1);
   for(int i=0;i<points;i++)
   {
      xx[i]=_xx[i]; yy[i]=_yy[i];
   }
   optimize_data();
   require_valid_area(check_data());
}

int
GMapPoly::add_vertex(int x, int y)
{
  // Commit the count only when both coordinate arrays have grown.
  xx.resize(points);
  yy.resize(points);
  xx[points] = x;
  yy[points] = y;
  ++points;
  sides = points - open;
  clear_bounds();
  return points;
}

void
GMapPoly::close_poly()
{
    open = false;
    sides=points;
}

namespace {
// ANTa and XML both contain signed decimal coordinates. Grow the output
// geometrically instead of copying the entire prefix for every vertex.
class PolygonCoordinates
{
  char *data;
  GPBuffer<char> buffer;
  int used = 0;
public:
  PolygonCoordinates() : buffer(data) {}
  PolygonCoordinates(const PolygonCoordinates &) = delete;
  PolygonCoordinates &operator=(const PolygonCoordinates &) = delete;

  void append(char separator, int value)
  {
    // Unsigned subtraction also works for INT_MIN.
    unsigned magnitude = value < 0 ? 0u - unsigned(value) : unsigned(value);
    char digits[sizeof(int) * CHAR_BIT + 2];
    char *const end = digits + sizeof(digits);
    char *p = end;
    do
      {
        *--p = char('0' + magnitude % 10);
        magnitude /= 10;
      }
    while (magnitude);
    if (value < 0) *--p = '-';
    if (separator) *--p = separator;
    const int count = int(end - p);
    if (used > INT_MAX - count)
      G_THROW("Polygon coordinates too large");
    const int capacity = buffer;
    if (used + count > capacity)
      {
        const int next = capacity > INT_MAX / 2 ? INT_MAX : 2 * capacity;
        buffer.resize(capacity ? next : 2 * sizeof(digits));
      }
    memcpy(data + used, p, count);
    used += count;
  }

  GUTF8String finish() const
  {
    return GUTF8String(data, used);
  }
};
}

static GUTF8String
print_polygon(const GMapPoly &polygon)
{
  PolygonCoordinates coords;
  for (int i = 0; i < polygon.get_points_num(); ++i)
    {
      coords.append(' ', polygon.get_x(i));
      coords.append(' ', polygon.get_y(i));
    }
  return GUTF8String('(') + GMapArea::POLY_TAG + coords.finish() + ") ";
}

GUTF8String
GMapPoly::gma_print(void)
{
  return print_polygon(*this);
}

/// Virtual function generating a list of defining coordinates
void GMapPoly::get_coords( GList<int> & CoordList ) const
{
  for(int i = 0 ; i < points ; i++)
    append_point(CoordList, xx[i], yy[i]);
}

void 
GMapPoly::map(GRectMapper &mapper)
{
    get_bound_rect();
    for(int i=0; i<points; i++)
    {
        mapper.map(xx[i], yy[i]);
    }
    clear_bounds();
}

void 
GMapPoly::unmap(GRectMapper &mapper)
{
    get_bound_rect();
    for(int i=0; i<points; i++)
    {
        mapper.unmap(xx[i], yy[i]);
    }
    clear_bounds();
}



/****************************************************************************
**************************** GMapOval definition ****************************
****************************************************************************/

void
GMapOval::gma_resize(int new_width, int new_height)
{
   xmax=xmin+new_width;
   ymax=ymin+new_height;
   initialize();
}

void
GMapOval::gma_transform(const GRect & grect)
{
   xmin=grect.xmin; ymin=grect.ymin;
   xmax=grect.xmax; ymax=grect.ymax;
   initialize();
}

bool
GMapOval::gma_is_point_inside(const int x, const int y) const
{
   return
      sqrt((double)((x-xf1)*(x-xf1)+(y-yf1)*(y-yf1))) +
      sqrt((double)((x-xf2)*(x-xf2)+(y-yf2)*(y-yf2))) <= 2*rmax;
}

char const * const
GMapOval::gma_check_object(void) const
{
   return (border_type!=NO_BORDER &&
       border_type!=SOLID_BORDER &&
       border_type!=XOR_BORDER)?error_oval_border:
      ((hilite_color!=0xffffffff) ? error_oval_hilite:"");
}

void
GMapOval::initialize(void)
{
   int xc=(xmax+xmin)/2;
   int yc=(ymax+ymin)/2;
   int f;
   
   a=(xmax-xmin)/2;
   b=(ymax-ymin)/2;
   if (a>b)
   {
      rmin=b; rmax=a;
      f=(int) sqrt((double)(rmax*rmax-rmin*rmin));
      xf1=xc+f; xf2=xc-f; yf1=yf2=yc;
   } else
   {
      rmin=a; rmax=b;
      f=(int) sqrt((double)(rmax*rmax-rmin*rmin));
      yf1=yc+f; yf2=yc-f; xf1=xf2=xc;
   }
}

GMapOval::GMapOval(const GRect & rect) : xmin(rect.xmin), ymin(rect.ymin),
   xmax(rect.xmax), ymax(rect.ymax)
{
   initialize();
}

GUTF8String
GMapOval::gma_print(void)
{
   GUTF8String buffer;
   return buffer.format("(%s %d %d %d %d) ",
	   OVAL_TAG, xmin, ymin, xmax-xmin, ymax-ymin);
}

void 
GMapOval::map(GRectMapper &mapper)
{
    get_bound_rect();
    GRect rect;
    rect.xmin = xmin;
    rect.xmax = xmax;
    rect.ymin = ymin;
    rect.ymax = ymax;
    mapper.map(rect);
    xmin = rect.xmin;
    ymin = rect.ymin;
    xmax = rect.xmax;
    ymax = rect.ymax;
    clear_bounds();
    initialize();
}

void 
GMapOval::unmap(GRectMapper &mapper)
{
    get_bound_rect();
    GRect rect;
    rect.xmin = xmin;
    rect.xmax = xmax;
    rect.ymin = ymin;
    rect.ymax = ymax;
    mapper.unmap(rect);
    xmin = rect.xmin;
    ymin = rect.ymin;
    xmax = rect.xmax;
    ymax = rect.ymax;
    clear_bounds();
    initialize();
}

GMapArea::GMapArea(void) : target("_self"), border_type(NO_BORDER),
   border_always_visible(false), border_color(0xff), border_width(1),
   hilite_color(0xffffffff), bounds_initialized(0) {}

GMapRect::GMapRect(void) : xmin(0), ymin(0), xmax(0), ymax(0) {}

GMapRect::GMapRect(const GRect & rect) : xmin(rect.xmin), ymin(rect.ymin),
   xmax(rect.xmax), ymax(rect.ymax) {}

GMapRect &
GMapRect::operator=(const GRect & rect)
{
   xmin=rect.xmin;
   xmax=rect.xmax;
   ymin=rect.ymin;
   ymax=rect.ymax;
   return *this;
}

void
GMapRect::gma_move(int dx, int dy)
{
   xmin+=dx;
   xmax+=dx;
   ymin+=dy;
   ymax+=dy;
}

bool
GMapRect::gma_is_point_inside(const int x, const int y) const
{
   return (x>=xmin)&&(x<xmax)&&(y>=ymin)&&(y<ymax);
}

GP<GMapArea>
GMapRect::get_copy(void) const { return new GMapRect(*this); }

// Incremental construction leaves the path open until close_poly().
GMapPoly::GMapPoly(void) : open(true), points(0), sides(0) {}

void
GMapPoly::move_vertex(int i, int x, int y)
{
   xx[i]=x; yy[i]=y;
   clear_bounds();
}

GP<GMapArea>
GMapPoly::get_copy(void) const { return new GMapPoly(*this); }

GMapOval::GMapOval(void) : xmin(0), ymin(0), xmax(0), ymax(0) {}

void
GMapOval::gma_move(int dx, int dy)
{
   xmin+=dx; xmax+=dx; ymin+=dy; ymax+=dy;
   xf1+=dx; yf1+=dy; xf2+=dx; yf2+=dy;
}

GP<GMapArea>
GMapOval::get_copy(void) const
{
  return new GMapOval(*this);
}

static GUTF8String
GMapArea2xmltag(const GMapArea &area,const GUTF8String &coords)
{
  GUTF8String retval("<AREA coords=\""
    +coords+"\" shape=\""+area.get_shape_name()+"\" "
    +"alt=\""+area.comment.toEscaped()+"\" ");
  if(area.url.length())
  {
    retval+="href=\""+area.url+"\" ";
  }else
  {
    retval+="nohref=\"nohref\" ";
  }
  if(area.target.length())
  {
    retval+="target=\""+area.target.toEscaped()+"\" ";
  }
  //  highlight
  if( area.hilite_color != GMapArea::NO_HILITE &&
      area.hilite_color != GMapArea::XOR_HILITE )
  {
    retval+=GUTF8String().format( "highlight=\"#%06X\" ", area.hilite_color );
  }
  const char *b_type="none";
  switch( area.border_type )
  {
  case GMapArea::NO_BORDER:
    b_type = "none";
    break;
  case GMapArea::XOR_BORDER:
    b_type = "xor";
    break;
  case GMapArea::SOLID_BORDER:
    b_type = "solid";
    break;
  case GMapArea::SHADOW_IN_BORDER:
    b_type = "shadowin";
    break;
  case GMapArea::SHADOW_OUT_BORDER:
    b_type = "shadowout";
    break;
  case GMapArea::SHADOW_EIN_BORDER:
    b_type = "etchedin";
    break;
  case GMapArea::SHADOW_EOUT_BORDER:
    b_type = "etchedout";
    break;
  }
  retval=retval+"bordertype=\""+b_type+"\" ";
  if( area.border_type != GMapArea::NO_BORDER)
  {
    retval+="bordercolor=\""+GUTF8String().format("#%06X",area.border_color)
      +"\" border=\""+GUTF8String(area.border_width)+"\" ";
  }
  if(area.border_always_visible )
    retval=retval+"visible=\"visible\" ";
  return retval+"/>\n";
}

GUTF8String
GMapRect::get_xmltag(const int height) const
{
  return GMapArea2xmltag( *this, GUTF8String(get_xmin())
    +","+GUTF8String(height-1-get_ymax())
    +","+GUTF8String(get_xmax())
    +","+GUTF8String(height-1-get_ymin()));
#if 0
  GUTF8String retval;
  return retval;
#endif
}

GUTF8String
GMapOval::get_xmltag(const int height) const
{ 
  return GMapArea2xmltag( *this, GUTF8String(get_xmin())
    +","+GUTF8String(height-1-get_ymax())
    +","+GUTF8String(get_xmax())
    +","+GUTF8String(height-1-get_ymin()));
#if 0
  GUTF8String retval;
  return retval;
#endif
}

// Use the virtual coordinate list so a derived polygon can supply its
// own vertices. XML uses the top left origin, with x and y alternating.
static GUTF8String
polygon_xml(const GMapArea &area, int height)
{
  GList<int> vertices;
  area.get_coords(vertices);
  GPosition pos = vertices;
  if (!pos)
    return GUTF8String();
  PolygonCoordinates coords;
  coords.append(0, vertices[pos]);
  bool vertical = true;
  while (++pos)
    {
      const int value = vertices[pos];
      coords.append(',', vertical ? height - 1 - value : value);
      vertical = !vertical;
    }
  return GMapArea2xmltag(area, coords.finish());
}

GUTF8String
GMapPoly::get_xmltag(const int height) const
{
  return polygon_xml(*this, height);
}

#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif


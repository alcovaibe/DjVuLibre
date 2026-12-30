// SPDX-License-Identifier: GPL-2.0-or-later
// Check map geometry and wrapped IFF chunks through the base interfaces.
#include "config.h"
#include "GMapAreas.h"
#include "IFFByteStream.h"
#include <stdio.h>
#include <string.h>

static void check(bool ok, const char *why)
{
  if (!ok)
    G_THROW(why);
}

static void area(GMapArea &shape, GMapArea::MapAreaType type,
                 const char *annotation, const char *xml)
{
  const GRect box(10, 20, 20, 20);
  check(shape.get_shape_type() == type && shape.get_bound_rect() == box, "Area bounds");
  // The three shapes have identical bounds but differ at these two points.
  check(shape.is_point_inside(11, 21) == (type != GMapArea::OVAL) &&
        shape.is_point_inside(25, 35) == (type != GMapArea::POLY), "Area hit testing");
  check(shape.print().search(annotation) >= 0 && shape.get_xmltag(100).search(xml) >= 0,
        "Annotation and XML coordinates");
  GList<int> coords;
  shape.get_coords(coords);
  check(coords.size() == (type == GMapArea::POLY ? 6 : 4), "Vertices or box corners");

  GP<GMapArea> copy = shape.get_copy();
  GRectMapper mapper;
  mapper.set_input(box);
  mapper.set_output(GRect(20, 40, 40, 40));
  copy->map(mapper);
  // Polygon maxima are inclusive vertices, one pixel below the upper bound.
  const int span = type == GMapArea::POLY ? 39 : 40;
  check(copy->get_bound_rect() == GRect(20, 40, span, span), "Mapped bounds");
  copy->unmap(mapper);
  check(copy->print() == shape.print(), "Inverse map");
  copy->move(6, -2);
  copy->resize(10, 10);
  check(copy->get_bound_rect() == GRect(16, 18, 10, 10), "Move and resize");
  copy->transform(GRect(7, 11, 5, 5));
  check(copy->get_bound_rect() == GRect(7, 11, 5, 5) && copy->is_point_inside(8, 12),
        "Transformed geometry");
  copy->hilite_color = 0xff00;
  check((copy->check_object()[0] == 0) == (type == GMapArea::RECT), "Highlight rules");
  check(shape.print().search(annotation) >= 0, "Copy modified the original");
}

static void link_annotation()
{
  GP<GMapRect> link = GMapRect::create(GRect(10, 20, 20, 20));
  link->url = "#2";
  link->target = "page";
  link->comment = "a\n\"b\"";
  link->border_type = GMapArea::SOLID_BORDER;
  link->border_color = 0x1234ab;
  link->border_always_visible = true;
  link->hilite_color = 0x00ff01;
  check(link->print() ==
        "(maparea (url \"#2\" \"page\") \"a\\n\\\"b\\\"\" (rect 10 20 20 20) "
        "(border #1234AB) (border_avis) (hilite #00FF01))", "Exact link encoding");
  GList<int> coords;
  coords.append(-1);
  link->get_coords(coords);
  const int expected[] = {-1, 10, 20, 30, 40};
  check(coords.size() == 5, "Append without clearing coordinates");
  int i = 0;
  for (GPosition pos = coords; pos; ++pos)
    check(coords[pos] == expected[i++], "Ordered corner coordinates");
  GP<GMapOval> oval = GMapOval::create(GRect(0, 0, 20, 20));
  oval->hilite_color = 1;
  bool rejected = false;
  G_TRY { oval->print(); }
  G_CATCH(ex) { rejected = true; }
  G_ENDCATCH;
  check(rejected, "Invalid area cannot be printed");
}

struct Wrapped : public ByteStream::Wrapper
{
  explicit Wrapped(const GP<ByteStream> &stream) : Wrapper(stream) {}
};

static void chunks()
{
  GP<ByteStream> stream = new Wrapped(ByteStream::create());
  GP<IFFByteStream> iff = IFFByteStream::create(stream);
  GP<ByteStream> data = iff->get_bytestream();
  iff->put_chunk("ANTa");
  data->writall("abc", 3);
  iff->close_chunk();
  iff->put_chunk("METa");
  data->write16(0x1234);
  iff->close_chunk();
  data->flush();
  check(stream->tell() == 22 && !stream->seek(0), "Padded chunk sizes");
  iff = IFFByteStream::create(stream);
  data = iff->get_bytestream();
  GUTF8String id;
  char bytes[8];
  check(iff->get_chunk(id) == 3 && id == "ANTa" && data->readall(bytes, sizeof(bytes)) == 3 &&
        !memcmp(bytes, "abc", 3) && data->tell() == 11, "Read crossed the chunk boundary");
  iff->close_chunk();
  check(iff->get_chunk(id) == 2 && id == "METa" && data->read16() == 0x1234,
        "Alignment after an odd-sized chunk");
  iff->close_chunk();
}

int main()
{
  G_TRY
    {
      const GRect box(10, 20, 20, 20);
      const int x[] = {10, 29, 10}, y[] = {20, 20, 39};
      area(*GMapRect::create(box), GMapArea::RECT,
           "(rect 10 20 20 20)", "coords=\"10,59,30,79\" shape=\"rect\"");
      area(*GMapOval::create(box), GMapArea::OVAL,
           "(oval 10 20 20 20)", "coords=\"10,59,30,79\" shape=\"oval\"");
      area(*GMapPoly::create(x, y, 3), GMapArea::POLY,
           "(poly 10 20 29 20 10 39)", "coords=\"10,79,29,79,10,60\" shape=\"poly\"");
      link_annotation();
      chunks();
    }
  G_CATCH(ex) { ex.perror(); return 1; }
  G_ENDCATCH;
  puts("PASS map area geometry, annotation coordinates and wrapped IFF boundaries");
  return 0;
}

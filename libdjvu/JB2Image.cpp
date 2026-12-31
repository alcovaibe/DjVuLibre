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
// Lizardtech has split the corresponding cpp file into a decoder and an encoder.
// Only superficial changes.  The meat is mine.

#include "JB2Image.h"
#include "GThreads.h"
#include "GRect.h"
#include "GBitmap.h"
#include <functional>
#include <string.h>
#include <type_traits>


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif

////////////////////////////////////////
//// CLASS JB2DICT: IMPLEMENTATION
////////////////////////////////////////


JB2Dict::JB2Dict()
  : inherited_shapes(0)
{
}

namespace {
// A cached box is meaningful only for the decoded shape at the same
// index. Retire both arrays together before reusing a dictionary.
template<class Storage>
void clear_local_shapes(Storage &local)
{
  local.shapes.empty();
  local.boxes.empty();
}

// An inherited prefix can itself contain another dictionary. Keep the
// local array's const qualification when resolving either accessor.
template<class Shapes>
auto resolve_shape(Shapes &local, const GP<JB2Dict> &parent, int inherited, int index)
  -> decltype(local[index])
{
  if (index >= inherited)
    return local[index - inherited];
  if (!parent)
    G_THROW(ERR_MSG("JB2Image.bad_number"));
  return parent->get_shape(index);
}

// Sharing includes the complete inherited chain. Compression and memory
// accounting cover only the suffix owned by the current dictionary.
template<class Visit>
void visit_bitmaps(const JB2Dict &dict, int first, Visit visit)
{
  const int count = dict.get_shape_count();
  for (int i = first; i < count; ++i)
    visit(dict.get_shape(i).bits);
}
} // namespace

void
JB2Dict::init()
{
  inherited_shapes = 0;
  inherited_dict = 0;
  clear_local_shapes(local);
}

JB2Shape &
JB2Dict::get_shape(const int shapeno)
{
  return resolve_shape(local.shapes, inherited_dict, inherited_shapes, shapeno);
}

const JB2Shape &
JB2Dict::get_shape(const int shapeno) const
{
  return resolve_shape(local.shapes, inherited_dict, inherited_shapes, shapeno);
}

namespace {
void check_inheritance(int local_count, bool inherited)
{
  if (local_count > 0)
    G_THROW(ERR_MSG("JB2Image.cant_set"));
  if (inherited)
    G_THROW(ERR_MSG("JB2Image.cant_change"));
}

// Validate the reference before growing either array. A negative parent
// denotes a root shape, while blits always refer to an existing shape.
template<class Array, class Entry>
int append_entry(Array &entries, const Entry &entry, bool valid, const char *why)
{
  if (!valid)
    G_THROW(why);
  const int index = entries.size();
  const auto store = [&](const Entry &value) {
    entries.touch(index);
    entries[index] = value;
  };
  // touch can relocate an entry supplied by get_blit or get_shape.
  // Copy a small blit unconditionally. Only retain an extra bitmap
  // reference for a shape in this array. std::less also orders pointers
  // to unrelated objects, such as a caller's local shape.
  const std::less<const Entry *> before;
  if (std::is_trivially_copyable<Entry>::value ||
      (index && !before(&entry, &entries[0]) && !before(&entries[index-1], &entry)))
    store(Entry(entry));
  else
    store(entry);
  return index;
}
} // namespace

void
JB2Dict::set_inherited_dict(const GP<JB2Dict> &dict)
{
  check_inheritance(local.size(), inherited_dict != 0);
  inherited_dict = dict; 
  inherited_shapes = dict->get_shape_count();
  visit_bitmaps(*dict, 0, [](const GP<GBitmap> &bits) {
    if (bits)
      bits->share();
  });
}

void
JB2Dict::compress()
{
  visit_bitmaps(*this, inherited_shapes, [](const GP<GBitmap> &bits) {
    bits->compress();
  });
}

unsigned int
JB2Dict::get_memory_usage() const
{
  unsigned int usage = sizeof(JB2Dict) + sizeof(JB2Shape) * local.size();
  visit_bitmaps(*this, inherited_shapes, [&](const GP<GBitmap> &bits) {
    if (bits)
      usage += bits->get_memory_usage();
  });
  return usage;
}

// Keep private operations out of LLVM-MinGW's automatic DLL exports.
#if defined(__MINGW32__) && defined(__clang__)
__attribute__((always_inline))
#endif
inline int
JB2Dict::LocalShapes::append(const JB2Shape &shape, int inherited)
{
  return inherited + append_entry(shapes, shape, shape.parent < size() + inherited,
                                  ERR_MSG("JB2Image.bad_parent_shape"));
}

int
JB2Dict::add_shape(const JB2Shape &shape)
{
  return local.append(shape, inherited_shapes);
}

namespace {
// Both dictionaries and pages use the same stream and callback setup.
// The static type selects the matching JB2Codec::code overload.
template<class Image>
void encode_jb2(const Image &image, const GP<ByteStream> &stream)
{
  JB2Dict::JB2Codec codec(true);
  codec.init(stream);
  codec.code(const_cast<Image *>(&image));
}

template<class Image>
void decode_jb2(Image &image, const GP<ByteStream> &stream,
                JB2DecoderCallback *callback, void *arg)
{
  image.init();
  JB2Dict::JB2Codec codec(false);
  codec.init(stream);
  codec.set_dict_callback(callback, arg);
  codec.code(&image);
}
} // namespace

void
JB2Dict::encode(const GP<ByteStream> &gbs) const
{
  encode_jb2(*this, gbs);
}

void
JB2Dict::decode(const GP<ByteStream> &gbs, JB2DecoderCallback *cb, void *arg)
{
  decode_jb2(*this, gbs, cb, arg);
}

////////////////////////////////////////
//// CLASS JB2IMAGE: IMPLEMENTATION
////////////////////////////////////////


JB2Image::JB2Image(void)
  : width(0), height(0), reproduce_old_bug(false)
{
}

void
JB2Image::init(void)
{
  width = height = 0;
  blits.reset();
  JB2Dict::init();
}

unsigned int
JB2Image::get_memory_usage() const
{
  unsigned int usage = JB2Dict::get_memory_usage();
  usage += sizeof(JB2Image) - sizeof(JB2Dict);
  usage += sizeof(JB2Blit) * blits.size();
  return usage;
}

void 
JB2Image::set_dimension(int awidth, int aheight)
{
  width = awidth;
  height = aheight;
}

#if defined(__MINGW32__) && defined(__clang__)
__attribute__((always_inline))
#endif
inline int
JB2Image::BlitList::append(const JB2Blit &blit, int shape_count)
{
  return append_entry(entries, blit, blit.shapeno < (unsigned int)shape_count,
                      ERR_MSG("JB2Image.bad_shape"));
}

int
JB2Image::add_blit(const JB2Blit &blit)
{
  return blits.append(blit, get_shape_count());
}

// Rectangle coordinates are in output pixels. Displacement and blit
// coordinates remain in source pixels until the bitmap applies subsampling.
static GP<GBitmap>
render_blits(const JB2Image &image, const GRect *rect, int subsample, int align, int dispy)
{
  if (image.get_width() == 0 || image.get_height() == 0)
    G_THROW(ERR_MSG("JB2Image.cant_create"));
  const int width = rect ? rect->width() : (image.get_width() + subsample - 1) / subsample;
  const int height = rect ? rect->height() : (image.get_height() + subsample - 1) / subsample;
  const int x = rect ? rect->xmin * subsample : 0;
  const int y = rect ? rect->ymin * subsample : 0;
  const int border = ((width + align - 1) & ~(align - 1)) - width;
  GP<GBitmap> bitmap = GBitmap::create(height, width, border);
  bitmap->set_grays(1 + subsample * subsample);
  for (int i = 0; i < image.get_blit_count(); ++i)
    {
      const JB2Blit &mark = *image.get_blit(i);
      const JB2Shape &shape = image.get_shape(mark.shapeno);
      if (shape.bits)
        bitmap->blit(shape.bits, mark.left - x, mark.bottom - y + dispy, subsample);
    }
  return bitmap;
}

GP<GBitmap>
JB2Image::get_bitmap(int subsample, int align) const
{
  return render_blits(*this, nullptr, subsample, align, 0);
}

GP<GBitmap>
JB2Image::get_bitmap(const GRect &rect, int subsample, int align, int dispy) const
{
  return render_blits(*this, &rect, subsample, align, dispy);
}

void
JB2Image::encode(const GP<ByteStream> &gbs) const
{
  encode_jb2(*this, gbs);
}

void
JB2Image::decode(const GP<ByteStream> &gbs, JB2DecoderCallback *cb, void *arg)
{
  decode_jb2(*this, gbs, cb, arg);
}

////////////////////////////////////////
//// CLASS JB2CODEC : IMPLEMENTATION
////////////////////////////////////////



#define START_OF_DATA                   (0)
#define NEW_MARK                        (1)
#define NEW_MARK_LIBRARY_ONLY           (2)
#define NEW_MARK_IMAGE_ONLY             (3)
#define MATCHED_REFINE                  (4)
#define MATCHED_REFINE_LIBRARY_ONLY     (5)
#define MATCHED_REFINE_IMAGE_ONLY       (6)
#define MATCHED_COPY                    (7)
#define NON_MARK_DATA                   (8)
#define REQUIRED_DICT_OR_RESET          (9)
#define PRESERVED_COMMENT               (10)
#define END_OF_DATA                     (11)



// STATIC DATA MEMBERS

static const int BIGPOSITIVE = 262142;
static const int BIGNEGATIVE = -262143;
static const int CELLCHUNK = 20000;
static const int CELLEXTRA =   500;


// CONSTRUCTOR

JB2Dict::JB2Codec::JB2Codec(const bool xencoding)
  : cbfunc(0),
    cbarg(0),
    encoding(xencoding),
    cur_ncell(0),
    cells(CELLCHUNK+CELLEXTRA),
    record(),
    absolute(),
    offset_type_dist(0),
    relative(),
    placement(),
    bitmap()
{
  // Initialize numcoder
  cells.bitcells[0] = 0; // dummy cell
  cells.leftcell[0] = cells.rightcell[0] = 0;
  cur_ncell = 1;
}

JB2Dict::JB2Codec::~JB2Codec() {}

void
JB2Dict::JB2Codec::init(const GP<ByteStream> &gbs)
{
  gzp = ZPCodec::create(gbs, encoding, true);
}

void 
JB2Dict::JB2Codec::reset_numcoder()
{
  record.dist_comment_byte = 0;
  record.dist_comment_length = 0;
  record.dist_record_type = 0;
  record.dist_match_index = 0;
  absolute = AbsoluteContexts();
  relative = RelativeContexts();
  cells.clear();
  cur_ncell = 1;
}


void 
JB2Dict::JB2Codec::set_dict_callback(JB2DecoderCallback *cb, void *arg)
{
  cbfunc = cb;
  cbarg = arg;
}


// CODE NUMBERS

inline void
JB2Dict::JB2Codec::CodeBit(int &bit, BitContext &ctx)
{
  if (encoding)
    gzp->encoder(bit, ctx);
  else
    bit = gzp->decoder(ctx);
}

namespace {
// An uninitialized context can be either an external root or one of the
// two child slots of a numbered cell. Keep the parent index across resize.
template<class Cells>
static inline void
allocate_number_cell(Cells &cells, int &next, unsigned int *&slot,
                     unsigned int parent, bool right)
{
  const int capacity = cells.gbitcells;
  if (next >= capacity)
    {
      cells.resize(capacity + CELLCHUNK);
      if (parent)
        slot = (right ? cells.rightcell : cells.leftcell) + parent;
    }
  *slot = next++;
  cells.bitcells[*slot] = 0;
  cells.leftcell[*slot] = cells.rightcell[*slot] = 0;
}

// A JB2 integer starts with its sign, followed by a unary magnitude
// prefix and a binary search inside the selected range.
struct NumberSearch
{
  enum Phase { sign, prefix, suffix };
  Phase phase;
  bool negative;
  int cutoff, range;

  NumberSearch() : phase(sign), negative(false), cutoff(0), range(0) {}

  void advance(bool decision, int &value, int &low, int &high)
  {
    switch (phase)
      {
      case sign:
        negative = !decision;
        if (negative)
          {
            value = -value - 1;
            const int old_low = low;
            low = -high - 1;
            high = -old_low - 1;
          }
        phase = prefix;
        cutoff = 1;
        break;
      case prefix:
        if (decision)
          cutoff += cutoff + 1;
        else
          {
            phase = suffix;
            range = (cutoff + 1) / 2;
            cutoff = range == 1 ? 0 : cutoff - range / 2;
          }
        break;
      case suffix:
        range /= 2;
        if (range != 1)
          cutoff += decision ? range / 2 : -range / 2;
        else if (!decision)
          --cutoff;
        break;
      }
  }
};

// Tree traversal is independent of the bit stream. The branch callback
// selects the encoded or decoded bit only when both branches are legal.
template<class Cells, class Branch>
int traverse_number_tree(Cells &cells, int &next, unsigned int &root,
                         const int *target, int low, int high, Branch branch)
{
  int value = target ? *target : 0;
  NumberSearch search;
  unsigned int *slot = &root;
  unsigned int parent = 0;
  bool right = false;
  while (search.range != 1)
    {
      if (!*slot)
        allocate_number_cell(cells, next, slot, parent, right);
      // Forced choices still traverse the context tree.
      int decision = value >= search.cutoff;
      if (low < search.cutoff && high >= search.cutoff)
        branch(decision, cells.bitcells[*slot]);
      else if (!target)
        decision = low >= search.cutoff;
      parent = *slot;
      right = decision;
      slot = right ? &cells.rightcell[parent] : &cells.leftcell[parent];
      search.advance(decision, value, low, high);
    }
  return search.negative ? -search.cutoff - 1 : search.cutoff;
}
} // namespace

void
JB2Dict::JB2Codec::CodeNum(int &num, int low, int high, NumContext &ctx)
{
  // Check
  if ((int)ctx >= cur_ncell)
    G_THROW( ERR_MSG("JB2Image.bad_numcontext") );
  if (encoding)
    if (num < low || num > high)
      G_THROW( ERR_MSG("JB2Image.bad_number") );
  const int result = traverse_number_tree(cells, cur_ncell, ctx,
    encoding ? &num : nullptr, low, high, [this](int &bit, BitContext &context) {
      CodeBit(bit, context);
    });
  if (!encoding)
    num = result;
}

// A JB2 comment is a length-prefixed sequence of bytes. Keep the UTF-8
// string's buffer management separate from the adaptive number contexts.
template<class TransferLength, class TransferByte>
static void
transfer_comment(GUTF8String &comment, bool encoding,
                 TransferLength length, TransferByte byte)
{
  int size = encoding ? comment.length() : 0;
  length(size);
  if (encoding)
    {
      for (int i = 0; i < size; ++i)
        {
          int value = static_cast<unsigned char>(comment[i]);
          byte(value);
        }
      return;
    }
  comment.empty();
  char *data = comment.getbuf(size);
  for (int i = 0; i < size; ++i)
    {
      int value = 0;
      byte(value);
      data[i] = static_cast<char>(value);
    }
  comment.getbuf();
}

void
JB2Dict::JB2Codec::code_comment(GUTF8String &comment)
{
  transfer_comment(comment, encoding,
    [this](int &size) { CodeNum(size, 0, BIGPOSITIVE, record.dist_comment_length); },
    [this](int &value) { CodeNum(value, 0, 255, record.dist_comment_byte); });
}


// A non-owning view keeps the two index directions and the bounding boxes
// in sync without changing the three protected arrays available to codecs.
struct JB2Dict::JB2Codec::ShapeLibrary
{
  GTArray<int> &by_shape;
  GTArray<int> &by_index;
  GTArray<LibRect> &boxes;

  template<class FillBounds>
  void inherit(int count, FillBounds fill)
  {
    by_shape.resize(0, count-1);
    by_index.resize(0, count-1);
    boxes.resize(0, count-1);
    for (int i = 0; i < count; ++i)
      {
        by_shape[i] = by_index[i] = i;
        fill(i, boxes[i]);
      }
  }

  // Local shapes do not have a library index until their first record.
#if defined(__MINGW32__) && defined(__clang__)
  __attribute__((always_inline))
#endif
  void prepare_local(int first, int count)
  {
    by_shape.resize(0, count-1);
    for (int i = first; i < count; ++i)
      by_shape[i] = -1;
  }

#if defined(__MINGW32__) && defined(__clang__)
  __attribute__((always_inline))
#endif
  void mark_local(int shapeno)
  {
    by_shape.touch(shapeno);
    by_shape[shapeno] = -1;
  }

#if defined(__MINGW32__) && defined(__clang__)
  __attribute__((always_inline))
#endif
  int add(int shapeno, const GBitmap &bits)
  {
    const int next = by_index.hbound() + 1;
    by_index.touch(next);
    by_shape.touch(shapeno);
    boxes.touch(next);
    by_index[next] = shapeno;
    by_shape[shapeno] = next;
    boxes[next].compute_bounding_box(bits);
    return next;
  }

  bool contains(int shapeno) const { return by_shape[shapeno] >= 0; }
  const LibRect &bounds(int index) const { return boxes[index]; }

  template<class Transfer>
  int match(int &shapeno, bool encoding, Transfer transfer)
  {
    int index = encoding ? by_shape[shapeno] : 0;
    transfer(index, by_index.hbound());
    if (!encoding)
      shapeno = by_index[index];
    return index;
  }
};

inline JB2Dict::JB2Codec::ShapeLibrary
JB2Dict::JB2Codec::library()
{
  return {shape2lib, lib2shape, libinfo};
}

void
JB2Dict::JB2Codec::init_library(JB2Dict &jim)
{
  library().inherit(jim.get_inherited_shape_count(), [&jim](int i, LibRect &box) {
    jim.get_bounding_box(i, box);
  });
}

int
JB2Dict::JB2Codec::add_library(const int shapeno, JB2Shape &jshp)
{
  return library().add(shapeno, *jshp.bits);
}


// CODE SIMPLE VALUES

inline void 
JB2Dict::JB2Codec::code_record_type(int &rectype)
{
  CodeNum(rectype, START_OF_DATA, END_OF_DATA, record.dist_record_type);
}

int 
JB2Dict::JB2Codec::code_match_index(int &index, JB2Dict &)
{
  return library().match(index, encoding, [this](int &match, int last) {
    CodeNum(match, 0, last, record.dist_match_index);
  });
}


// HANDLE SHORT LIST

int 
JB2Dict::JB2Codec::update_short_list(const int v)
{
  if (++ placement.short_list_pos == 3)
    placement.short_list_pos = 0;
  int * const s = placement.short_list;
  s[placement.short_list_pos] = v;

  return (s[0] >= s[1])
    ?((s[0] > s[2])?((s[1] >= s[2])?s[1]:s[2]):s[0])
    :((s[0] < s[2])?((s[1] >= s[2])?s[2]:s[1]):s[0]);
}



// CODE PAIRS


void
JB2Dict::JB2Codec::code_inherited_shape_count(JB2Dict &jim)
{
  int size;
  if (encoding)
    size = jim.get_inherited_shape_count();
  CodeNum(size, 0, BIGPOSITIVE, absolute.inherited_shape_count_dist);
  if (! encoding)
    {
      GP<JB2Dict> dict = jim.get_inherited_dict();
      if (!dict && size>0)
        {
          // Call callback function to obtain dictionary
          if (cbfunc)
            dict = (*cbfunc)(cbarg);
          if (dict)
            jim.set_inherited_dict(dict);
        }
      if (!dict && size>0)
        G_THROW( ERR_MSG("JB2Image.need_dict") );
      if (dict && size!=dict->get_shape_count())
        G_THROW( ERR_MSG("JB2Image.bad_dict") );
    }
}

void 
JB2Dict::JB2Codec::code_image_size(JB2Dict &jim)
{
  int w = 0;
  int h = 0;
  CodeNum(w, 0, BIGPOSITIVE, absolute.image_size_dist);
  CodeNum(h, 0, BIGPOSITIVE, absolute.image_size_dist);
  if (! encoding)
    {
      if (w || h)
        G_THROW( ERR_MSG("JB2Image.bad_dict2") );
    }
  placement.last_left = 1;
  placement.last_row_left = 0;
  placement.last_row_bottom = 0;
  placement.last_right = 0;
  fill_short_list(placement.last_row_bottom);
  record.gotstartrecordp = 1;
}

void 
JB2Dict::JB2Codec::code_image_size(JB2Image &jim)
{
  if (encoding)
    {
      placement.image_columns = jim.get_width();
      placement.image_rows = jim.get_height();
    }
  CodeNum(placement.image_columns, 0, BIGPOSITIVE, absolute.image_size_dist);
  CodeNum(placement.image_rows, 0, BIGPOSITIVE, absolute.image_size_dist);
  if (! encoding)
    {
      if (!placement.image_columns || !placement.image_rows)
        G_THROW( ERR_MSG("JB2Image.zero_dim") );
      jim.set_dimension(placement.image_columns, placement.image_rows);
    }
  placement.last_left = 1 + placement.image_columns;
  placement.last_row_left = 0;
  placement.last_row_bottom = placement.image_rows;
  placement.last_right = 0;
  fill_short_list(placement.last_row_bottom);
  record.gotstartrecordp = 1;
}

inline int
JB2Dict::JB2Codec::get_diff(int x_diff,NumContext &rel_loc)
{
   CodeNum(x_diff, BIGNEGATIVE, BIGPOSITIVE, rel_loc);
   return x_diff;
}

void 
JB2Dict::JB2Codec::code_relative_location(JB2Blit *jblt, int rows, int columns)
{
  // Check start record
  if (!record.gotstartrecordp)
    G_THROW( ERR_MSG("JB2Image.no_start") );
  // Find location
  int bottom=0, left=0, top=0, right=0;
  int x_diff, y_diff;
  int new_row;
  if (encoding)
    {
      left = jblt->left + 1;
      bottom = jblt->bottom + 1;
      right = left + columns - 1;
      top = bottom + rows - 1;
      new_row = (left < placement.last_left);
    }
  // Code offset type
  CodeBit(new_row, offset_type_dist);
  if (new_row)
    {
      // Begin a new row
      x_diff=get_diff(left-placement.last_row_left,relative.rel_loc_x_last);
      y_diff=get_diff(top-placement.last_row_bottom,relative.rel_loc_y_last);
      if (!encoding)
        {
          left = placement.last_row_left + x_diff;
          top = placement.last_row_bottom + y_diff;
          right = left + columns - 1;
          bottom = top - rows + 1;
        }
      placement.last_left = placement.last_row_left = left;
      placement.last_right = right;
      placement.last_bottom = placement.last_row_bottom = bottom;
      fill_short_list(bottom);
    }
  else
    {
      // Same row
      x_diff=get_diff(left-placement.last_right,relative.rel_loc_x_current);
      y_diff=get_diff(bottom-placement.last_bottom,relative.rel_loc_y_current);
      if (!encoding)
        {
          left = placement.last_right + x_diff;
          bottom = placement.last_bottom + y_diff;
          right = left + columns - 1;
          top = bottom + rows - 1;
        }
      placement.last_left = left;
      placement.last_right = right;
      placement.last_bottom = update_short_list(bottom);
    }
  // Store in blit record
  if (!encoding)
    {
      jblt->bottom = bottom - 1;
      jblt->left = left - 1;
    }
}

void 
JB2Dict::JB2Codec::code_absolute_location(JB2Blit *jblt, int rows, int columns)
{
  // Check start record
  if (!record.gotstartrecordp)
    G_THROW( ERR_MSG("JB2Image.no_start") );
  int left, top;
  if (encoding)
    {
      // Code TOP and LEFT
      left = jblt->left + 1;
      top = jblt->bottom + rows - 1 + 1;
    }
  CodeNum(left, 1, placement.image_columns, absolute.abs_loc_x);
  CodeNum(top, 1, placement.image_rows, absolute.abs_loc_y);
  if (! encoding)
    {
      jblt->bottom = top - rows + 1 - 1;
      jblt->left = left - 1;
    }
}

void 
JB2Dict::JB2Codec::code_absolute_mark_size(GBitmap &bm, int border)
{
  int xsize = 0;
  int ysize = 0;
  if (encoding)
    {
      xsize = bm.columns();
      ysize = bm.rows();
    }
  CodeNum(xsize, 0, BIGPOSITIVE, absolute.abs_size_x);
  CodeNum(ysize, 0, BIGPOSITIVE, absolute.abs_size_y);
  if (! encoding)
    {
      if ((xsize!=(unsigned short)xsize) || (ysize!=(unsigned short)ysize))
        G_THROW( ERR_MSG("JB2Image.bad_number") );
      bm.init(ysize, xsize, border);
    }
}

void 
JB2Dict::JB2Codec::code_relative_mark_size(GBitmap &bm, int cw, int ch, int border)
{
  int xdiff, ydiff;
  if (encoding)
    {
      xdiff = bm.columns()-cw;
      ydiff = bm.rows()-ch;
    }
  CodeNum(xdiff, BIGNEGATIVE, BIGPOSITIVE, relative.rel_size_x);
  CodeNum(ydiff, BIGNEGATIVE, BIGPOSITIVE, relative.rel_size_y);
  if (! encoding)
    {
      int xsize = cw + xdiff;
      int ysize = ch + ydiff;
      if ((xsize!=(unsigned short)xsize) || (ysize!=(unsigned short)ysize))
        G_THROW( ERR_MSG("JB2Image.bad_number") );
      bm.init(ysize, xsize, border);
    }
}




// A shared parent needs an independent border before cross coding.
// GBitmap::init locks the source while copying. Finish the copy before
// acquiring the target lock and keep that lock until the last row is used.
template<class Code>
static void
with_coding_bitmap(GBitmap &target, GP<GBitmap> *parent, Code code)
{
  if (parent && (*parent)->monitor())
    *parent = GBitmap::create(**parent, 0);
  GMonitorLock lock(target.monitor());
  code(target.columns(), target.rows());
}

void
JB2Dict::JB2Codec::code_bitmap_directly(GBitmap &bm)
{
  with_coding_bitmap(bm, nullptr, [this, &bm](int width, int height) {
    bm.minborder(3);
    const int dy = height - 1;
    code_bitmap_directly(bm, width, dy, bm[dy+2], bm[dy+1], bm[dy]);
  });
}

void 
JB2Dict::JB2Codec::code_bitmap_directly(
  GBitmap &bm,const int dw, int dy,
  unsigned char *up2, unsigned char *up1, unsigned char *up0 )
{
      ZPCodec &zp=*gzp;
      // iterate on rows
      while (dy >= 0)
        {
          int context=get_direct_context(up2, up1, up0, 0);
          for(int dx=0;dx < dw;)
            {
              int n;
              if (encoding)
                {
                  n = up0[dx++];
                  zp.encoder(n, bitmap.bitdist[context]);
                }
              else
                {
                  n = zp.decoder(bitmap.bitdist[context]);
                  up0[dx++] = n;
                }
              context=shift_direct_context(context, n, up2, up1, up0, dx);
            }
          // next row
          dy -= 1;
          up2 = up1;
          up1 = up0;
          up0 = bm[dy];
        }
#ifndef NDEBUG
      bm.check_border();
#endif
}





// CODE BITMAP BY CROSS CODING

void 
JB2Dict::JB2Codec::code_bitmap_by_cross_coding (GBitmap &bm, GP<GBitmap> &cbm, const int libno)
{
  with_coding_bitmap(bm, &cbm, [this, &bm, &cbm, libno](int dw, int dh) {
    const int cw = cbm->columns();
    const LibRect &l = library().bounds(libno);
    const int xd2c = (dw/2 - dw + 1) - ((l.right - l.left + 1)/2 - l.right);
    const int yd2c = (dh/2 - dh + 1) - ((l.top - l.bottom + 1)/2 - l.top);
    if (xd2c < -15 || xd2c > 15 || yd2c < -15 || yd2c > 15)
      G_THROW( ERR_MSG("JB2Image.bad_number") );
    bm.minborder(2);
    cbm->minborder(2-xd2c);
    cbm->minborder(2+dw+xd2c-cw);
    const int dy = dh - 1;
    const int cy = dy + yd2c;
#ifndef NDEBUG
    bm.check_border();
    cbm->check_border();
#endif
    code_bitmap_by_cross_coding(bm, *cbm, xd2c, dw, dy, cy, bm[dy+1], bm[dy],
      (*cbm)[cy+1] + xd2c, (*cbm)[cy] + xd2c, (*cbm)[cy-1] + xd2c);
  });
}

void 
JB2Dict::JB2Codec::code_bitmap_by_cross_coding (GBitmap &bm, GBitmap &cbm,
  const int xd2c, const int dw, int dy, int cy,
  unsigned char *up1, unsigned char *up0, unsigned char *xup1, 
  unsigned char *xup0, unsigned char *xdn1 )
{
      ZPCodec &zp=*gzp;
      // iterate on rows
      while (dy >= 0)
        {
          int context=get_cross_context(
                            up1, up0, xup1, xup0, xdn1, 0);
          for(int dx=0;dx < dw;)
            {
              int n;
              if (encoding)
                {
                  n = up0[dx++];
                  zp.encoder(n, bitmap.cbitdist[context]);
                }
              else
                {
                  n = zp.decoder(bitmap.cbitdist[context]);
                  up0[dx++] = n;
                }
              context=shift_cross_context(context, n,  
                                  up1, up0, xup1, xup0, xdn1, dx);
            }
          // next row
          up1 = up0;
          up0 = bm[--dy];
          xup1 = xup0;
          xup0 = xdn1;
          xdn1 = cbm[(--cy)-1] + xd2c;
#ifndef NDEBUG
          bm.check_border();
#endif
        }
}




// Dictionaries and pages use the same record order. The concrete
// record coder supplies the different START_OF_DATA payloads.
template<class Emit>
static void
write_jb2_header(const JB2Dict &dict, Emit emit)
{
  if (dict.get_inherited_shape_count() > 0)
    emit(REQUIRED_DICT_OR_RESET);
  emit(START_OF_DATA);
  if (!!dict.comment)
    emit(PRESERVED_COMMENT);
}

// CODE JB2DICT RECORD

static JB2Dict &
checked_dictionary(const GP<JB2Dict> &dict)
{
  if (!dict)
    G_THROW( ERR_MSG("JB2Image.bad_number") );
  return *dict;
}

static GP<GBitmap>
prepare_shape_bitmap(JB2Shape *shape, bool encoding, int parent)
{
  if (!shape)
    G_THROW( ERR_MSG("JB2Image.bad_number") );
  if (!encoding)
    {
      shape->bits = GBitmap::create();
      shape->parent = parent;
    }
  return shape->bits;
}

void
JB2Dict::JB2Codec::code_record(
  int &rectype, const GP<JB2Dict> &gjim, JB2Shape *xjshp)
{
  code_record_type(rectype);
  if (rectype == NEW_MARK_LIBRARY_ONLY || rectype == MATCHED_REFINE_LIBRARY_ONLY)
    {
      GP<GBitmap> bm = prepare_shape_bitmap(xjshp, encoding, -1);
      GP<GBitmap> parent;
      if (rectype == NEW_MARK_LIBRARY_ONLY)
        {
          code_absolute_mark_size(*bm, 4);
          code_bitmap_directly(*bm);
        }
      else
        {
          JB2Dict &jim = checked_dictionary(gjim);
          const int match = code_match_index(xjshp->parent, jim);
          parent = jim.get_shape(xjshp->parent).bits;
          const LibRect &l = library().bounds(match);
          code_relative_mark_size(*bm, l.right-l.left+1, l.top-l.bottom+1, 4);
          code_bitmap_by_cross_coding(*bm, parent, xjshp->parent);
        }
      if (!encoding)
        {
          const int shapeno = checked_dictionary(gjim).add_shape(*xjshp);
          add_library(shapeno, *xjshp);
          bm->compress();
        }
      return;
    }

  // A context reset after the initial record does not need a dictionary.
  switch (rectype)
    {
    case START_OF_DATA:
      {
        JB2Dict &jim = checked_dictionary(gjim);
        code_image_size(jim);
        code_eventual_lossless_refinement();
        if (!encoding)
          init_library(jim);
        break;
      }
    case PRESERVED_COMMENT:
      code_comment(checked_dictionary(gjim).comment);
      break;
    case REQUIRED_DICT_OR_RESET:
      if (!record.gotstartrecordp)
        code_inherited_shape_count(checked_dictionary(gjim));
      else
        reset_numcoder();
      break;
    case END_OF_DATA:
      break;
    default:
      G_THROW( ERR_MSG("JB2Image.bad_type") );
    }
}


// The coding library numbers every shape, including the inherited prefix.
// A dictionary caches only its own suffix. Manually added shapes have no
// cached bounds and still use the bitmap's locked bounding-box calculation.
template<class Storage, class Bounds>
static void
cache_local_bounds(const JB2Dict &dict, const GTArray<Bounds> &library, Storage &local)
{
  auto &cache = local.boxes;
  const int first = dict.get_inherited_shape_count();
  const int count = dict.get_shape_count() - first;
  cache.resize(0, count - 1);
  for (int i = 0; i < count; ++i)
    cache[i] = library[first + i];
}

template<class Storage, class Bounds>
static void
read_local_bounds(JB2Dict &dict, int index, const Storage &local, Bounds &dest)
{
  const auto &cache = local.boxes;
  const int first = dict.get_inherited_shape_count();
  if (index >= first && index < first + cache.size())
    dest = cache[index - first];
  else
    dest.compute_bounding_box(*dict.get_shape(index).bits);
}

// CODE JB2DICT

void 
JB2Dict::JB2Codec::code(const GP<JB2Dict> &gjim)
{
  if(!gjim)
  {
    G_THROW( ERR_MSG("JB2Image.bad_number") );
  }
  JB2Dict &jim=*gjim;
  if (encoding)
    {
      // -------------------------
      // THIS IS THE ENCODING PART
      // -------------------------
      int firstshape = jim.get_inherited_shape_count();
      int nshape = jim.get_shape_count();
      init_library(jim);
      write_jb2_header(jim, [this, &gjim](int type) {
        code_record(type, gjim, 0);
      });
      int rectype;
      // Encode every shape
      int shapeno;
      DJVU_PROGRESS_TASK(jb2code,"jb2 encode", nshape-firstshape);
      for (shapeno=firstshape; shapeno<nshape; shapeno++)
        {
          DJVU_PROGRESS_RUN(jb2code, (shapeno-firstshape)|0xff);
          // Code shape
          JB2Shape &jshp = jim.get_shape(shapeno);
          rectype=(jshp.parent >= 0)
            ?MATCHED_REFINE_LIBRARY_ONLY:NEW_MARK_LIBRARY_ONLY;
          code_record(rectype, gjim, &jshp);
          add_library(shapeno, jshp);
	  // Check numcoder status
	  if (cur_ncell > CELLCHUNK) 
	    {
	      rectype = REQUIRED_DICT_OR_RESET;
	      code_record(rectype, 0, 0);	      
	    }
        }
      // Code end of data record
      rectype = END_OF_DATA;
      code_record(rectype, gjim, 0); 
      gzp=0;
    }
  else
    {
      // -------------------------
      // THIS IS THE DECODING PART
      // -------------------------
      int rectype;
      JB2Shape tmpshape;
      do {
        code_record(rectype, gjim, &tmpshape);        
      } while(rectype != END_OF_DATA);
      if (!record.gotstartrecordp)
        G_THROW( ERR_MSG("JB2Image.no_start") );
      cache_local_bounds(jim, libinfo, jim.local);
      jim.compress();
    }
}



// CODE JB2IMAGE RECORD

namespace {
// JB2 records distinguish where a new shape goes (library, image or
// both) from how its bitmap is coded (directly or by refinement).
struct ImageRecord
{
  int type;
  const GP<JB2Image> &image;
  JB2Shape *shape;
  JB2Blit *blit;

  bool has_shape() const
  {
    return (type >= NEW_MARK && type <= MATCHED_REFINE_IMAGE_ONLY)
        || type == NON_MARK_DATA;
  }

  bool is_refinement() const
  {
    return type >= MATCHED_REFINE && type <= MATCHED_REFINE_IMAGE_ONLY;
  }

  bool in_library() const
  {
    return type == NEW_MARK || type == NEW_MARK_LIBRARY_ONLY
        || type == MATCHED_REFINE || type == MATCHED_REFINE_LIBRARY_ONLY;
  }

  bool has_blit() const
  {
    return type == MATCHED_COPY || (has_shape() && type != NEW_MARK_LIBRARY_ONLY
                                    && type != MATCHED_REFINE_LIBRARY_ONLY);
  }

  int border() const
  {
    return is_refinement() || in_library() ? 4 : 3;
  }

  JB2Image &checked_image() const
  {
    if (!image)
      G_THROW( ERR_MSG("JB2Image.bad_number") );
    return *image;
  }

  GP<GBitmap> prepare_shape(bool encoding) const
  {
    return prepare_shape_bitmap(shape, encoding, type == NON_MARK_DATA ? -2 : -1);
  }

  void finish_shape(const GP<GBitmap> &bm, int shapeno) const
  {
    if (bm)
      bm->compress();
    if (has_blit())
      {
        blit->shapeno = shapeno;
        image->add_blit(*blit);
      }
  }

  int copy_index(bool encoding) const
  {
    return encoding ? blit->shapeno : 0;
  }
};

// A matched copy is positioned relative to its ink bounds. The legacy
// encoder used the bitmap dimensions instead. Adjust the placement only
// for the duration of location coding.
template<class Bounds, class Place>
void place_copy(const ImageRecord &item, bool encoding, int shapeno,
                const Bounds &bounds, Place place)
{
  JB2Blit &blit = *item.blit;
  if (!encoding)
    blit.shapeno = shapeno;
  GP<GBitmap> bm = item.image->get_shape(blit.shapeno).bits;
  blit.left += bounds.left;
  blit.bottom += bounds.bottom;
  if (item.image->reproduce_old_bug)
    place(bm->rows(), bm->columns());
  else
    place(bounds.top - bounds.bottom + 1, bounds.right - bounds.left + 1);
  blit.left -= bounds.left;
  blit.bottom -= bounds.bottom;
  if (!encoding)
    {
      if (bm)
        bm->compress();
      item.image->add_blit(blit);
    }
}
}

void
JB2Dict::JB2Codec::code_record(
  int &rectype, const GP<JB2Image> &gjim, JB2Shape *xjshp, JB2Blit *jblt)
{
  code_record_type(rectype);
  const ImageRecord item = { rectype, gjim, xjshp, jblt };
  if (item.has_shape())
    {
      GP<GBitmap> bm = item.prepare_shape(encoding);
      GP<GBitmap> parent;
      if (item.is_refinement())
        {
          JB2Image &jim = item.checked_image();
          const int match = code_match_index(xjshp->parent, jim);
          parent = jim.get_shape(xjshp->parent).bits;
          const LibRect &l = library().bounds(match);
          code_relative_mark_size(*bm, l.right-l.left+1, l.top-l.bottom+1, item.border());
          // The image codec omits cross-coding for library-only refinements.
          if (item.has_blit())
            code_bitmap_by_cross_coding(*bm, parent, match);
        }
      else
        {
          code_absolute_mark_size(*bm, item.border());
          code_bitmap_directly(*bm);
        }
      if (rectype == NON_MARK_DATA)
        code_absolute_location(jblt, bm->rows(), bm->columns());
      else if (item.has_blit())
        code_relative_location(jblt, bm->rows(), bm->columns());
      if (!encoding)
        {
          const int shapeno = item.checked_image().add_shape(*xjshp);
          library().mark_local(shapeno);
          if (item.in_library())
            add_library(shapeno, *xjshp);
          item.finish_shape(bm, shapeno);
        }
      return;
    }
  switch (rectype)
    {
    case START_OF_DATA:
      {
        JB2Image &jim = item.checked_image();
        code_image_size(jim);
        code_eventual_lossless_refinement();
        if (!encoding)
          init_library(jim);
        break;
      }
    case MATCHED_COPY:
      {
        int shapeno = item.copy_index(encoding);
        const int match = code_match_index(shapeno, item.checked_image());
        place_copy(item, encoding, shapeno, library().bounds(match),
                   [this,jblt](int rows, int cols) {
                     code_relative_location(jblt, rows, cols);
                   });
        break;
      }
    case PRESERVED_COMMENT:
      code_comment(item.checked_image().comment);
      break;
    case REQUIRED_DICT_OR_RESET:
      {
        JB2Image &jim = item.checked_image();
        if (!record.gotstartrecordp)
          code_inherited_shape_count(jim);
        else
          reset_numcoder();
        break;
      }
    case END_OF_DATA:
      break;
    default:
      G_THROW( ERR_MSG("JB2Image.unknown_type") );
    }
}


// CODE JB2IMAGE

void 
JB2Dict::JB2Codec::code(const GP<JB2Image> &gjim)
{
  if(!gjim)
  {
    G_THROW( ERR_MSG("JB2Image.bad_number") );
  }
  JB2Image &jim=*gjim;
  if (encoding)
    {
      // -------------------------
      // THIS IS THE ENCODING PART
      // -------------------------
      init_library(jim);
      const int nblit = jim.get_blit_count();
      library().prepare_local(jim.get_inherited_shape_count(), jim.get_shape_count());
      write_jb2_header(jim, [this, &gjim](int type) {
        code_record(type, gjim, 0, 0);
      });
      int rectype;
      // Encode every blit
      int blitno;
      DJVU_PROGRESS_TASK(jb2code,"jb2 encode", nblit);
      for (blitno=0; blitno<nblit; blitno++)
        {
          DJVU_PROGRESS_RUN(jb2code, blitno|0xff);
          JB2Blit *jblt = jim.get_blit(blitno);
          int shapeno = jblt->shapeno;
          JB2Shape &jshp = jim.get_shape(shapeno);
          // Tests if shape exists in library
          if (library().contains(shapeno))
            {
              int rectype = MATCHED_COPY;
              code_record(rectype, gjim, 0, jblt);
            }
          // Avoid coding null shapes/blits
          else if (jshp.bits) 
            {
              // Make sure all parents have been coded
              if (jshp.parent >= 0 && !library().contains(jshp.parent))
                encode_libonly_shape(gjim, jshp.parent);
              // The encoder always adds each new shape to the library.
              // Later occurrences use MATCHED_COPY, irrespective of how
              // many times a shape appears or whether it is a parent.
              int type = jshp.parent < 0 ? NEW_MARK : MATCHED_REFINE;
              code_record(type, gjim, &jshp, jblt);
              add_library(shapeno, jshp);
            }
	  // Check numcoder status
	  if (cur_ncell > CELLCHUNK) 
	    {
	      rectype = REQUIRED_DICT_OR_RESET;
	      code_record(rectype, 0, 0);
	    }
        }
      // Code end of data record
      rectype = END_OF_DATA;
      code_record(rectype, gjim, 0, 0); 
      gzp=0;
    }
  else
    {
      // -------------------------
      // THIS IS THE DECODING PART
      // -------------------------
      int rectype;
      JB2Blit tmpblit;
      JB2Shape tmpshape;
      do
        {
          code_record(rectype, gjim, &tmpshape, &tmpblit);        
        } 
      while(rectype!=END_OF_DATA);
      if (!record.gotstartrecordp)
        G_THROW( ERR_MSG("JB2Image.no_start") );
      jim.compress();
    }
}


////////////////////////////////////////
//// HELPERS
////////////////////////////////////////

void 
JB2Dict::JB2Codec::encode_libonly_shape(
  const GP<JB2Image> &gjim, int shapeno )
{
  if(!gjim)
  {
    G_THROW( ERR_MSG("JB2Image.bad_number") );
  }
  JB2Image &jim=*gjim;
  // Recursively encode parent shape
  JB2Shape &jshp = jim.get_shape(shapeno);
  if (jshp.parent >= 0 && !library().contains(jshp.parent))
    encode_libonly_shape(gjim, jshp.parent);
  // Test that library shape must be encoded
  if (!library().contains(shapeno))
    {
      // Code library entry
      int rectype=(jshp.parent >= 0)
            ?NEW_MARK_LIBRARY_ONLY:MATCHED_REFINE_LIBRARY_ONLY;
      code_record(rectype, gjim, &jshp, 0);      
      // Add shape to library
      add_library(shapeno, jshp);
      // Check numcoder status
      if (cur_ncell > CELLCHUNK) 
	{
	  rectype = REQUIRED_DICT_OR_RESET;
	  code_record(rectype, 0, 0);
	}
    }
}

// Scan one row or column without inspecting padding beyond its last pixel.
static bool
has_ink(const unsigned char *pixels, int count, int stride)
{
  for (int i = 0; i < count; ++i)
    if (pixels[size_t(i) * stride])
      return true;
  return false;
}

void 
JB2Dict::LibRect::compute_bounding_box(const GBitmap &bm)
{
  // Avoid trouble
  GMonitorLock lock(bm.monitor());
  // Get size
  const int w = bm.columns();
  const int h = bm.rows();
  const int s = bm.rowsize();
  right = w-1;
  while (right >= 0 && !has_ink(bm[0]+right, h, s))
    --right;
  top = h-1;
  while (top >= 0 && !has_ink(bm[top], w, 1))
    --top;
  left = 0;
  while (left <= right && !has_ink(bm[0]+left, h, s))
    ++left;
  bottom = 0;
  while (bottom <= top && !has_ink(bm[bottom], w, 1))
    ++bottom;
  // A well formed shape is tight: its ink reaches close to each of the
  // four edges.  An empty margin larger than this indicates a strange
  // (potentially malicious) bitmap, e.g. a huge bitmap with a tiny amount
  // of ink in a corner, or no ink at all.  Such bitmaps are meaningless
  // in a dictionary and make the scanning above needlessly expensive when
  // many of them are declared.  Rejecting the first one stops the attack.
  // This mirrors the +-15 guard in code_bitmap_by_cross_coding.
  const int maxscan = 15;
  if (right < 0 || top < 0 ||
      (w-1) - right > maxscan || (h-1) - top > maxscan ||
      left > maxscan || bottom > maxscan)
    G_THROW( ERR_MSG("JB2Image.bad_number") );
}


void
JB2Dict::get_bounding_box(int shapeno, LibRect &dest)
{
  if (shapeno < inherited_shapes && inherited_dict)
    inherited_dict->get_bounding_box(shapeno, dest);
  else
    read_local_bounds(*this, shapeno, local, dest);
}


GP<JB2Dict>
JB2Dict::create(void)
{
  return new JB2Dict();
}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

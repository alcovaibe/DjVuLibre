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

#include "GIFFManager.h"
#include "GException.h"
#include "debug.h"


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif


GIFFChunk::~GIFFChunk(void) {}

GIFFManager::~GIFFManager(void) {}

GP<GIFFManager> 
GIFFManager::create(void)
{
  GIFFManager *iff=new GIFFManager();
  GP<GIFFManager> retval=iff;
  iff->init();
  return retval;
}

GP<GIFFManager> 
GIFFManager::create(const GUTF8String &name)
{
  GIFFManager *iff=new GIFFManager();
  GP<GIFFManager> retval=iff;
  iff->init(name);
  return retval;
}

// A type prefix is optional. When an existing chunk is renamed without
// a prefix, it retains its current type.
static void
split_chunk_name(GUTF8String &name, GUTF8String &type)
{
  const int colon = name.search(':');
  if (colon >= 0)
    {
      type = name.substr(0, colon);
      name = name.substr(colon + 1, (unsigned int)-1);
    }
}

static void
store_chunk_id(const GUTF8String &name, char (&id)[5])
{
  if (name.search(':') >= 0)
    G_THROW( ERR_MSG("GIFFManager.one_colon") );
  if (name.contains(".[]") >= 0)
    G_THROW( ERR_MSG("GIFFManager.bad_char") );
  strncpy(id, (const char *)name, 4);
  id[4] = 0;
  for (int i = strlen(id); i < 4; ++i)
    id[i] = ' ';
}

void
GIFFChunk::set_name(GUTF8String name)
{
  DEBUG_MSG("GIFFChunk::set_name(): name='" << name << "'\n");
  DEBUG_MAKE_INDENT(3);
  split_chunk_name(name, type);
  store_chunk_id(name, GIFFChunk::name);
}

// A selector may omit FORM, but must spell out other container types.
static bool
matches_chunk_name(GUTF8String &name, const GUTF8String &type, const char *id)
{
  GUTF8String prefix;
  split_chunk_name(name, prefix);
  const GUTF8String sname = (name.substr(0,4)+"    ").substr(0,4);
  return (prefix == type || (!giff_detail::has_type(prefix) && type == "FORM"))
    && sname == id;
}

bool
GIFFChunk::check_name(GUTF8String name)
{
  return matches_chunk_name(name, type, GIFFChunk::name);
}

// A bracket can select a sibling occurrence or the insertion position.
// Parent creation checks for trailing text later, when resolving the
// complete selector. A zero checked length defers that validation.
static GUTF8String
split_index(const GUTF8String &name, int &index, unsigned int checked_length)
{
  const int open = name.search('[');
  if (open < 0)
    return name;
  const int close = name.search(']', open + 1);
  if (close < 0)
    G_THROW(ERR_MSG("GIFFManager.unmatched"));
  if (checked_length > (unsigned int)(close + 1))
    G_THROW(ERR_MSG("GIFFManager.garbage"));
  index = name.substr(open + 1, close - open - 1).toInt();
  return name.substr(0, open);
}

static GUTF8String
decode_child_name(const GUTF8String &name, int &number)
{
  DEBUG_MSG("GIFFChunk::decode_name(): Checking brackets in name '" << name << "'\n");
  DEBUG_MAKE_INDENT(3);

  if (name.search('.')>=0)
    G_THROW( ERR_MSG("GIFFManager.no_dots") );

  number = 0;
  GUTF8String short_name = split_index(name, number, name.length());

  const int colon=short_name.search(':');
  if (colon>=0)
    short_name=short_name.substr(colon+1,(unsigned int)-1);

  // Match the space padding used by store_chunk_id without truncating queries.
  const unsigned int length = short_name.length();
  if (length < 4)
    short_name += GUTF8String("    ", 4 - length);

  DEBUG_MSG("short_name='" << short_name << "'\n");
  DEBUG_MSG("number=" << number << "\n");

  return short_name;
}

GUTF8String
GIFFChunk::decode_name(const GUTF8String &name, int &number)
{
  return decode_child_name(name, number);
}

// Child indexes in a path count matches. Insertion and the optional
// position result use the absolute position in the parent's list.
static GPosition
find_child(const GPList<GIFFChunk> &children, const GUTF8String &id,
           int occurrence, int *position)
{
  int index = 0, match = 0;
  for (GPosition pos = children; pos; ++pos, ++index)
    if (children[pos]->get_name() == id && match++ == occurrence)
      {
        if (position)
          *position = index;
        return pos;
      }
  return GPosition();
}

static GP<GIFFChunk>
lookup_child(const GPList<GIFFChunk> &children, const GUTF8String &id,
             int occurrence, int *position)
{
  const GPosition pos = find_child(children, id, occurrence, position);
  return pos ? children[pos] : GP<GIFFChunk>();
}

static void
remove_child(GPList<GIFFChunk> &children, const GUTF8String &id,
             int occurrence, const char *parent)
{
  GPosition pos = find_child(children, id, occurrence, nullptr);
  if (!pos)
    G_THROW( ERR_MSG("GIFFManager.no_chunk") "\t"+id+"\t"+GUTF8String(occurrence)+"\t"+GUTF8String(parent, 4));
  children.del(pos);
}

static int
count_children(const GPList<GIFFChunk> &children, const GUTF8String *name = nullptr)
{
  if (!name)
    return children.size();
  if (name->contains("[]") >= 0)
    G_THROW( ERR_MSG("GIFFManager.no_brackets") );
  int number;
  const GUTF8String id = decode_child_name(*name, number);
  int count = 0;
  for (GPosition pos = children; pos; ++pos)
    count += children[pos]->get_name() == id;
  return count;
}

static bool
is_property(const GIFFChunk &chunk)
{
  return chunk.get_type() == "PROP";
}

static void
insert_child(GPList<GIFFChunk> &children, const GP<GIFFChunk> &child, int position)
{
  GPosition pos;
  if (position >= 0 && children.nth(position, pos))
    children.insert_before(pos, child);
  else
    children.append(child);
}

void
GIFFChunk::add_chunk(const GP<GIFFChunk> &chunk, int position)
{
  DEBUG_MSG("GIFFChunk::add_chunk(): Adding chunk to '" << get_name() <<
     "' @ position=" << position << "\n");
  DEBUG_MAKE_INDENT(3);
  if (!is_container())
    type = "FORM";
  if (is_property(*chunk))
    type = "LIST";
  insert_child(chunks, chunk, position);
}

void
GIFFChunk::del_chunk(const GUTF8String &name)
{
  int number;
  const GUTF8String id = decode_name(name, number);
  remove_child(chunks, id, number, GIFFChunk::name);
}

GP<GIFFChunk>
GIFFChunk::get_chunk(const GUTF8String &name, int *position)
{
  int number;
  const GUTF8String id = decode_name(name, number);
  return lookup_child(chunks, id, number, position);
}

int
GIFFChunk::get_chunks_number(void)
{
  return count_children(chunks);
}

int
GIFFChunk::get_chunks_number(const GUTF8String &name)
{
  return count_children(chunks, &name);
}

// IFF requires properties before ordinary children. Keep insertion order
// within each group without allocating a second list.
static void
save_children(IFFByteStream &stream, const GPList<GIFFChunk> &children)
{
  for (GPosition pos = children; pos; ++pos)
    if (is_property(*children[pos]))
      children[pos]->save(stream);
  for (GPosition pos = children; pos; ++pos)
    if (!is_property(*children[pos]))
      children[pos]->save(stream);
}

// TArray's pointer conversion addresses index zero, even when the first
// logical byte has a different index. Empty arrays have no valid subscript.
static const char *
array_bytes(const TArray<char> &data)
{
  return data.size() ? &data[data.lbound()] : nullptr;
}

static void
save_payload(IFFByteStream &stream, const TArray<char> &data)
{
  stream.get_bytestream()->writall(array_bytes(data), data.size());
}

// Plain IDs have no type separator in the on-disk header.
static bool
write_chunk_header(IFFByteStream &stream, const GIFFChunk &chunk, bool use_trick)
{
  const bool container = chunk.is_container();
  stream.put_chunk(container ? chunk.get_full_name() : chunk.get_name(), use_trick);
  return container;
}

void
GIFFChunk::save(IFFByteStream &stream, bool use_trick)
{
  DEBUG_MSG("GIFFChunk::save(): saving chunk '" << get_full_name() << "'\n");
  DEBUG_MAKE_INDENT(3);
  if (write_chunk_header(stream, *this, use_trick))
    save_children(stream, chunks);
  else
    save_payload(stream, data);
  stream.close_chunk();
}

//************************************************************************

static const char *
component_end(const char *cursor)
{
  while (*cursor && *cursor != '.')
    ++cursor;
  return cursor;
}

// Parent components use occurrence numbers. Create any intervening
// siblings before resolving the complete selector with get_chunk().
static GP<GIFFChunk>
ensure_parent(GIFFChunk &parent, const GUTF8String &name)
{
  int number = 0;
  const GUTF8String id = split_index(name, number, 0);
  for (int i=parent.get_chunks_number(id); i<number+1; ++i)
    parent.add_chunk(GIFFChunk::create(id));
  GP<GIFFChunk> child = parent.get_chunk(name);
  if (!child)
    G_THROW(ERR_MSG("GIFFManager.unknown") "\t"+name);
  return child;
}

// An absolute path names the root first. Only insertion may initialize
// an unnamed root, including replacing it with a supplied container.
static bool
prepare_insertion(GP<GIFFChunk> &root, GUTF8String &path, const GP<GIFFChunk> &chunk)
{
  const bool unnamed = !root->get_name().length();
  if (!path.length() || path[0] != '.')
    {
      if (unnamed)
        G_THROW(ERR_MSG("GIFFManager.no_top_name"));
      return true;
    }
  if (unnamed && path.length() == 1)
    {
      if (!chunk->is_container())
        G_THROW(ERR_MSG("GIFFManager.no_top_cont"));
      root = chunk;
      return false;
    }

  const int dot = path.search('.', 1);
  const GUTF8String name = path.substr(1, dot < 0 ? -1 : dot - 1);
  if (unnamed)
    root->set_name(name);
  if (!root->check_name(name))
    G_THROW(ERR_MSG("GIFFManager.wrong_name") "\t"+name);
  path = dot < 0 ? GUTF8String() : path.substr(dot + 1, -1);
  return true;
}

// During removal stop at the parent, leaving the last component in leaf.
// Insertion creates missing ancestors. Lookup never modifies the tree.
static GP<GIFFChunk>
follow_path(GP<GIFFChunk> current, const GUTF8String &path, int *position,
            const char **leaf = nullptr, bool create = false)
{
  for (const char *start = path; ; )
    {
      const char *end = component_end(start);
      if (leaf && !*end)
        {
          *leaf = start;
          return current;
        }
      if (end > start)
        {
          const GUTF8String name(start, end - start);
          current = create ? ensure_parent(*current, name) : current->get_chunk(name, position);
        }
      if (!current || !*end)
        return current;
      start = end + 1;
    }
}

void
GIFFManager::add_chunk(GUTF8String parent_name, const GP<GIFFChunk> &chunk, int pos)
{
  DEBUG_MSG("GIFFManager::add_chunk(): Adding chunk to name='" << parent_name << "'\n");
  DEBUG_MAKE_INDENT(3);
  if (prepare_insertion(top_level, parent_name, chunk))
    follow_path(top_level, parent_name, nullptr, nullptr, true)->add_chunk(chunk, pos);
}

// The array overload historically passes the complete selector as the
// parent path and validates a final bracket against that full length.
static GUTF8String
payload_id(const GUTF8String &path, int &position)
{
  const int dot = path.rsearch('.');
  const GUTF8String name = dot < 0 ? path : path.substr(dot + 1, -1);
  return split_index(name, position, path.length());
}

void
GIFFManager::add_chunk(GUTF8String name, const TArray<char> &data)
{
  DEBUG_MSG("GIFFManager::add_chunk(): adding plain chunk with name='" << name << "'\n");
  DEBUG_MAKE_INDENT(3);
  int pos = -1;
  const GUTF8String id = payload_id(name, pos);
  add_chunk(name, GIFFChunk::create(id, data), pos);
}

void
GIFFManager::del_chunk(void)
{
  del_chunk(GUTF8String());
}

// A path naming only the root is distinct from a trailing dot.
static bool
strip_root(const GP<GIFFChunk> &root, GUTF8String &path, const char *empty_error)
{
  if (!path.length())
    G_THROW(empty_error);
  if (path[0] != '.')
    return false;
  const int dot = path.search('.', 1);
  const GUTF8String name = path.substr(1, dot < 0 ? -1 : dot - 1);
  if (!root->check_name(name))
    G_THROW(ERR_MSG("GIFFManager.wrong_name2") "\t"+name);
  if (dot < 0)
    return true;
  path = path.substr(dot + 1, -1);
  return false;
}

static void
remove_descendant(const GP<GIFFChunk> &root, const GUTF8String &path)
{
  const char *leaf = nullptr;
  GP<GIFFChunk> parent = follow_path(root, path, nullptr, &leaf);
  if (!parent)
    G_THROW(ERR_MSG("GIFFManager.cant_find") "\t"+GUTF8String(path));
  if (!*leaf)
    G_THROW(GUTF8String(ERR_MSG("GIFFManager.malformed") "\t")+path);
  parent->del_chunk(leaf);
}

void
GIFFManager::del_chunk(GUTF8String name)
{
  DEBUG_MSG("GIFFManager::del_chunk(): Deleting chunk '" << name << "'\n");
  DEBUG_MAKE_INDENT(3);
  if (strip_root(top_level, name, ERR_MSG("GIFFManager.del_empty")))
    top_level = GIFFChunk::create();
  else
    remove_descendant(top_level, name);
}

GP<GIFFChunk>
GIFFManager::get_chunk(GUTF8String name, int *position)
{
  DEBUG_MSG("GIFFManager::get_chunk(): Returning chunk '" << name << "'\n");
  DEBUG_MAKE_INDENT(3);
  if (strip_root(top_level, name, ERR_MSG("GIFFManager.get_empty")))
    return top_level;
  return follow_path(top_level, name, position);
}

int
GIFFManager::get_chunks_number(void)
{
  DEBUG_MSG("GIFFManager::get_chunks_number()\n");
  DEBUG_MAKE_INDENT(3);
  return top_level->get_chunks_number();
}

// A bare selector counts children. An absolute root is matched literally.
static int
count_path(GIFFManager &manager, GIFFChunk &root, const GUTF8String &path)
{
  const int dot = path.rsearch('.');
  if (dot < 0)
    return root.get_chunks_number(path);
  if (!dot)
    return root.get_name() == path.substr(1, -1) ? 1 : 0;
  const GP<GIFFChunk> parent = manager.get_chunk(path.substr(0, dot));
  return parent ? parent->get_chunks_number(path.substr(dot + 1, -1)) : 0;
}

int
GIFFManager::get_chunks_number(const GUTF8String &name)
{
  DEBUG_MSG("GIFFManager::get_chunks_number(): name='" << name << "'\n");
  DEBUG_MAKE_INDENT(3);
  return count_path(*this, *top_level, name);
}

// Read exactly one child. The caller owns the surrounding IFF boundary
// and adds the child only after its complete contents have been read.
static GP<GIFFChunk>
load_child(GIFFManager &manager, IFFByteStream &stream, const GUTF8String &id, int size)
{
  if (IFFByteStream::check_id(id))
    {
      GP<GIFFChunk> child = GIFFChunk::create(id);
      manager.load_chunk(stream, child);
      return child;
    }
  TArray<char> data(size - 1);
  stream.get_bytestream()->readall((char *)data, data.size());
  return GIFFChunk::create(id, data);
}

void
GIFFManager::load_chunk(IFFByteStream &stream, GP<GIFFChunk> chunk)
{
  DEBUG_MSG("GIFFManager::load_chunk(): loading contents of chunk '" <<
    chunk->get_name() << "'\n");
  DEBUG_MAKE_INDENT(3);
  int size;
  GUTF8String id;
  while ((size = stream.get_chunk(id)))
    {
      chunk->add_chunk(load_child(*this, stream, id, size));
      stream.close_chunk();
    }
}

static GP<ByteStream>
array_input(const TArray<char> &data)
{
  return ByteStream::create(array_bytes(data), data.size());
}

void
GIFFManager::load_file(const TArray<char> &data)
{
  load_file(array_input(data));
}

// Keep the top-level FORM framing separate from recursive chunk traversal.
static void
load_form(GIFFManager &manager, const GP<GIFFChunk> &root, const GP<ByteStream> &input)
{
  const GP<IFFByteStream> stream = IFFByteStream::create(input);
  GUTF8String id;
  if (stream->get_chunk(id))
    {
      if (id.substr(0, 5) != "FORM:")
        G_THROW( ERR_MSG("GIFFManager.cant_find2") );
      manager.set_name(id);
      manager.load_chunk(*stream, root);
      stream->close_chunk();
    }
}

void
GIFFManager::load_file(GP<ByteStream> str)
{
  load_form(*this, top_level, str);
}

void
GIFFManager::save_file(TArray<char> &data)
{
  GP<ByteStream> stream = ByteStream::create();
  save_file(stream);
  data = stream->get_data();
}

static void
save_form(GIFFChunk &root, const GP<ByteStream> &output)
{
  const GP<IFFByteStream> stream = IFFByteStream::create(output);
  root.save(*stream, true);
}

void
GIFFManager::save_file(GP<ByteStream> str)
{
  save_form(*top_level, str);
}

#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif


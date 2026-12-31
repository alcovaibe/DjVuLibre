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

#include "DjVmDir.h"
#include "TextCodec.h"
#include "BSByteStream.h"
#include "GURL.h"
#include "debug.h"

#include <ctype.h>


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif


GP<DjVmDir::File>
DjVmDir::File::create(const GUTF8String &load_name,
  const GUTF8String &save_name, const GUTF8String &title,
  const FILE_TYPE file_type)
{
  File *file_ptr=new File();
  GP<File> file=file_ptr;
  file_ptr->set_load_name(load_name);
  file_ptr->set_save_name(save_name);
  file_ptr->set_title(title);
  file_ptr->flags=(file_type & TYPE_MASK);
  return file;
}

// Keep the historic byte escaping for names that cannot make a round
// trip through the native character set.
static GUTF8String
escaped_component_name(const GUTF8String &value)
{
  static const char hex[] = "0123456789ABCDEF";
  char *buf;
  GPBuffer<char> storage(buf, 2 * value.length() + 1);
  char *out = buf;
  int i = 0;
  char c = value[i++];
  while (c)
    {
      int len = value.nextChar(i) - i;
      if (len > 1 || (len == 1 && (c & 0x80)))
        {
          do
            {
              *out++ = hex[(c >> 4) & 0xf];
              *out++ = hex[c & 0xf];
              c = value[i++];
            }
          while (c && --len > 0);
        }
      else
        {
          *out++ = c;
          c = value[i++];
        }
    }
  *out = 0;
  return GUTF8String(buf);
}

static bool
native_component_name(const GUTF8String &value)
{
  return GUTF8String(GNativeString(value)) == value;
}

const GUTF8String &
DjVmDir::File::check_save_name(const bool xis_bundled)
{
  if (!xis_bundled && !valid_name)
    {
      const GUTF8String &current = get_save_name();
      const bool native = native_component_name(current);
      valid_name = true;
      if (!native)
        {
          const GUTF8String escaped = escaped_component_name(current);
          oldname = current;
          name = escaped;
        }
    }
  return get_save_name();
}

const GUTF8String &
DjVmDir::File::get_save_name(void) const
{
  return name.length() ? name : id;
}

GUTF8String
DjVmDir::File::safe_component(const GUTF8String &raw)
{
  // Find the start of the last path component.  Both separators are
  // always treated as separators: ids and names are portable data and
  // a backslash that is inert on the producing platform may be a
  // separator on the consuming platform.
  const char *s = raw;
  const char *last = s;
  for (const char *p = s; *p; ++p)
    if (*p == '/' || *p == '\\')
      last = p + 1;
  GUTF8String base(last);
  if (base.length() == 0 || base == "." || base == "..")
    G_THROW( ERR_MSG("DjVmDir.bad_file") "\t" + raw );
  return base;
}

void
DjVmDir::File::set_load_name(const GUTF8String &xid)
{
  id=safe_component(xid);
}

static GUTF8String
component_save_name(const GUTF8String &id, const GUTF8String &requested)
{
  if (!requested.length())
    {
      const GURL url = GURL::UTF8(id);
      return url.is_valid() ? url.fname() : id;
    }
  GURL url = GURL::UTF8(requested);
  if (!url.is_valid())
    url = GURL::Filename::UTF8(requested);
  return url.fname();
}

void
DjVmDir::File::set_save_name(const GUTF8String &xname)
{
  valid_name = false;
  name = component_save_name(id, xname);
  oldname = "";
}

/* DjVmDir::File */

DjVmDir::File::File(void) : offset(0), size(0), valid_name(false),
   flags(0), page_num(-1) { }

GUTF8String
DjVmDir::File::get_str_type(void) const
{
   GUTF8String type;
   switch(flags & TYPE_MASK)
   {
      case INCLUDE:
        type="INCLUDE";
        break;
      case PAGE:
        type="PAGE";
        break;
      case THUMBNAILS:
        type="THUMBNAILS";
        break;
      case SHARED_ANNO:
        type="SHARED_ANNO";
        break;
      default:
        //  Internal error: please modify DjVmDir::File::get_str_type()
        //  to contain all possible File types.
	      G_THROW( ERR_MSG("DjVmDir.get_str_type") );
   }
   return type;
}


const int DjVmDir::version=1;

static int
read_directory_strings(ByteStream &stream, GTArray<char> &strings)
{
  char buffer[1024];
  int length;
  while ((length = stream.read(buffer, sizeof(buffer))))
    {
      const int start = strings.size();
      strings.resize(start + length - 1);
      memcpy((char *)strings + start, buffer, length);
    }
  const int size = strings.size();
  DEBUG_MSG("size of decompressed names block=" << size << "\n");
  // Terminate the final ID and its optional name and title.
  strings.resize(size + 3);
  memset((char *)strings + size, 0, 4);
  return size;
}

static void
read_directory_records(ByteStream &input, GPList<DjVmDir::File> &files, int count,
                       bool bundled, int version)
{
  for (int i = 0; i < count; ++i)
    {
      GP<DjVmDir::File> file = DjVmDir::File::create();
      files.append(file);
      if (!bundled)
        {
          file->offset = file->size = 0;
          continue;
        }
      file->offset = input.read32();
      if (!version)
        file->size = input.read24();
      if (!file->offset)
        G_THROW( ERR_MSG("DjVmDir.no_indirect") );
    }
}

namespace {
class DirectoryStrings
{
  GTArray<char> data;
  const char *ptr;
  const char *end;

  void take(GUTF8String &value)
  {
    value = ptr;
    ptr += value.length() + 1;
  }

public:
  explicit DirectoryStrings(ByteStream &body)
  {
    const int size = read_directory_strings(body, data);
    ptr = data;
    end = ptr + size;
  }

  void read(GUTF8String &id, GUTF8String &name, GUTF8String &title,
            bool has_name, bool has_title)
  {
    if (ptr >= end)
      G_THROW(ByteStream::EndOfFile);
    take(id);
    if (has_name)
      take(name);
    else
      name = id;
    if (has_title)
      {
        take(title);
        // Keep component IDs and file names byte-exact for lookup.
        title = TextCodec::decode((const char *)title, title.length());
      }
    else
      title = id;
  }
};
}

static int
count_directory_pages(const GPList<DjVmDir::File> &files)
{
  int shared = 0, pages = 0;
  for (GPosition pos = files; pos; ++pos)
    {
      const DjVmDir::File &file = *files[pos];
      shared += file.is_shared_anno();
      pages += file.is_page();
    }
  if (shared > 1)
    G_THROW( ERR_MSG("DjVmDir.corrupt") );
  return pages;
}

static void
index_directory(const GPList<DjVmDir::File> &files, GPMap<GUTF8String, DjVmDir::File> &index,
                GUTF8String DjVmDir::File::*field, const char *error)
{
  for (GPosition pos = files; pos; ++pos)
    {
      GP<DjVmDir::File> file = files[pos];
      const GUTF8String &key = (*file).*field;
      if (index.contains(key))
        G_THROW(error + key);
      index[key] = file;
    }
}

namespace {

GP<DjVmDir::File>
lookup_file(const GPMap<GUTF8String, DjVmDir::File> &index, const GUTF8String &key)
{
  GPosition pos;
  if (index.contains(key, pos))
    return index[pos];
  return nullptr;
}

GP<DjVmDir::File>
require_file(const GPMap<GUTF8String, DjVmDir::File> &index, const GUTF8String &id)
{
  GP<DjVmDir::File> file = lookup_file(index, id);
  if (!file)
    G_THROW(ERR_MSG("DjVmDir.no_info") "\t" + GUTF8String(id));
  return file;
}

GP<DjVmDir::File>
shared_annotation(const GPList<DjVmDir::File> &files)
{
  for (GPosition pos = files; pos; ++pos)
    if (files[pos]->is_shared_anno())
      return files[pos];
  return nullptr;
}

// Physical positions include all components, while only pages advance
// the page index. Insertion and lookup must use exactly the same ordering.
GPosition
locate_component(const GPList<DjVmDir::File> &files, int position, int &page)
{
  GPosition pos = files;
  page = 0;
  for (int i = 0; pos && i < position; ++i, ++pos)
    if (files[pos]->is_page())
      ++page;
  return pos;
}

int
component_position(const GPList<DjVmDir::File> &files, const DjVmDir::File *file)
{
  int number = 0;
  for (GPosition pos = files; pos; ++pos, ++number)
    if (files[pos] == file)
      return number;
  return -1;
}

GP<DjVmDir::File>
page_at(const GPArray<DjVmDir::File> &pages, int number)
{
  if (number < pages.size())
    return pages[number];
  return nullptr;
}

template<class Indexes>
void clear_indexes(Indexes &indexes)
{
  indexes.pages.resize(-1);
  indexes.by_name.empty();
  indexes.by_id.empty();
}

// A decoded directory owns all three indexes. Complete the page index
// before validating names, and all names before IDs, in legacy error order.
template<class Indexes>
void index_components(Indexes &indexes, const GPList<DjVmDir::File> &files,
                      int DjVmDir::File::*number, GUTF8String DjVmDir::File::*name,
                      GUTF8String DjVmDir::File::*id)
{
  indexes.pages.resize(count_directory_pages(files) - 1);
  int next = 0;
  for (GPosition pos = files; pos; ++pos)
    {
      const GP<DjVmDir::File> &file = files[pos];
      if (file->is_page())
        {
          indexes.pages[next] = file;
          (*file).*number = next++;
        }
    }
  index_directory(files, indexes.by_name, name, ERR_MSG("DjVmDir.dupl_name") "\t");
  index_directory(files, indexes.by_id, id, ERR_MSG("DjVmDir.dupl_id") "\t");
}

void
insert_page(GPArray<DjVmDir::File> &pages, int at, const GP<DjVmDir::File> &file,
            int DjVmDir::File::*number)
{
  pages.resize(pages.size());
  for (int i = pages.size()-1; i > at; --i)
    {
      pages[i] = pages[i-1];
      (*pages[i]).*number = i;
    }
  pages[at] = file;
  (*file).*number = at;
}

void
remove_page(GPArray<DjVmDir::File> &pages, const GP<DjVmDir::File> &file,
            int DjVmDir::File::*number)
{
  // A file can be shared by multiple directories. Its cached page number
  // is not a reliable position in this particular array.
  int at = 0;
  while (at < pages.size() && pages[at] != file)
    ++at;
  if (at == pages.size())
    return;
  for (int i = at; i+1 < pages.size(); ++i)
    {
      pages[i] = pages[i+1];
      (*pages[i]).*number = i;
    }
  pages.resize(pages.size()-2);
}

template<class Indexes>
void insert_component(Indexes &indexes, GPList<DjVmDir::File> &files,
                      const GP<DjVmDir::File> &file, const GUTF8String &id,
                      const GUTF8String &name, int position, int DjVmDir::File::*number)
{
  // Validate all constraints before making the file visible in either map.
  if (indexes.by_id.contains(id))
    G_THROW(ERR_MSG("DjVmDir.dupl_id2") "\t" + id);
  if (indexes.by_name.contains(name))
    G_THROW(ERR_MSG("DjVmDir.dupl_name2") "\t" + name);
  if (file->is_shared_anno() && shared_annotation(files))
    G_THROW(ERR_MSG("DjVmDir.multi_save2"));
  indexes.by_name[name] = file;
  indexes.by_id[id] = file;

  // Appending is the usual path when assembling a document. The page
  // count already excludes dictionaries, thumbnails and shared annotations.
  int page = indexes.pages.size();
  if (position >= files.size())
    files.append(file);
  else
    {
      const GPosition pos = locate_component(files, position, page);
      files.insert_before(pos, file);
    }
  if (file->is_page())
    insert_page(indexes.pages, page, file, number);
}

template<class Indexes>
void unregister_component(Indexes &indexes, const GP<DjVmDir::File> &file,
                          const GUTF8String &id, const GUTF8String &name,
                          int DjVmDir::File::*number)
{
  indexes.by_name.del(name);
  indexes.by_id.del(id);
  if (file->is_page())
    remove_page(indexes.pages, file, number);
}

template<class Indexes>
void rename_component(Indexes &indexes, const GPList<DjVmDir::File> &files,
                      const GUTF8String &id, const GUTF8String &name,
                      GUTF8String DjVmDir::File::*field)
{
  // Save-name normalization can change the stored name outside this map.
  // Check the records themselves and retain the legacy error priority.
  for (GPosition pos = files; pos; ++pos)
    {
      GP<DjVmDir::File> file = files[pos];
      if (file->get_load_name() != id && (*file).*field == name)
        G_THROW(ERR_MSG("DjVmDir.name_in_use") "\t" + GUTF8String(name));
    }
  GP<DjVmDir::File> file = require_file(indexes.by_id, id);
  GUTF8String &current = (*file).*field;
  indexes.by_name.del(current);
  current = name;
  indexes.by_name[current] = file;
}

} // namespace

void
DjVmDir::decode(const GP<ByteStream> &gstr)
{
  DEBUG_MSG("DjVmDir::decode(): decoding contents of 'DIRM' chunk...\n");
  DEBUG_MAKE_INDENT(3);
  GCriticalSectionLock lock(&class_lock);
  files_list.empty();
  clear_indexes(indexes);

  const int header = gstr->read8();
  const bool bundled = (header & 0x80) != 0;
  const int ver = header & 0x7f;
  DEBUG_MSG("DIRM version=" << ver << ", our version=" << version << "\n");
  if (ver > version)
    G_THROW( ERR_MSG("DjVmDir.version_error") "\t"
             + GUTF8String(version) + "\t" + GUTF8String(ver));
  DEBUG_MSG("bundled directory=" << bundled << "\n");
  DEBUG_MSG("reading the directory records...\n");
  const int count = gstr->read16();
  DEBUG_MSG("number of files=" << count << "\n");
  if (!count)
    return;

  DEBUG_MSG("reading offsets (and sizes for ver==0)\n");
  read_directory_records(*gstr, files_list, count, bundled, ver);
  GP<ByteStream> body = BSByteStream::create(gstr);

  // Version 1 stores sizes together, ahead of the flag bytes.
  if (ver)
    {
      DEBUG_MSG("reading and decompressing sizes...\n");
      for (GPosition pos = files_list; pos; ++pos)
        files_list[pos]->size = body->read24();
    }
  DEBUG_MSG("reading and decompressing flags...\n");
  for (GPosition pos = files_list; pos; ++pos)
    files_list[pos]->flags = body->read8();
  if (!ver)
    {
      DEBUG_MSG("converting flags from version 0...\n");
      for (GPosition pos = files_list; pos; ++pos)
        {
          const unsigned char old = files_list[pos]->flags;
          unsigned char flags = old & File::IS_PAGE_0 ? File::PAGE : File::INCLUDE;
          if (old & File::HAS_NAME_0)
            flags |= File::HAS_NAME;
          if (old & File::HAS_TITLE_0)
            flags |= File::HAS_TITLE;
          files_list[pos]->flags = flags;
        }
    }

  DEBUG_MSG("reading and decompressing names...\n");
  DirectoryStrings strings(*body);
  for (GPosition pos = files_list; pos; ++pos)
    {
      File &file = *files_list[pos];
      strings.read(file.id, file.name, file.title,
                   file.flags & File::HAS_NAME, file.flags & File::HAS_TITLE);
    }

  index_components(indexes, files_list, &File::page_num, &File::name, &File::id);
}

void
DjVmDir::encode(const GP<ByteStream> &gstr, const bool do_rename) const
{
  bool bundled = true;
  GPosition pos = files_list;
  if (files_list.size() && !files_list[pos]->offset)
    bundled = false;
  for (pos=files_list; pos; ++pos)
    if ( !bundled !=  !files_list[pos]->offset)
      //  There directory contains both indirect and bundled records.
      G_THROW( ERR_MSG("DjVmDir.bad_dir") );
  // Do the real work
  encode(gstr, bundled, do_rename);
}

// Offsets must remain uncompressed. The second pass replaces the
// placeholder offsets without changing the length of the directory.
static void
write_directory_offsets(ByteStream &stream, const GPList<DjVmDir::File> &files)
{
  for (GPosition pos=files; pos; ++pos)
    {
      const int offset=files[pos]->offset;
      if (!offset)
        G_THROW( ERR_MSG("DjVmDir.bad_dir") );
      stream.write32(offset);
    }
}

static void
write_directory_string(ByteStream &stream, const GUTF8String &value)
{
  stream.writestring(value);
  stream.write8(0);
}

static bool
directory_has_name(const GUTF8String &id, const GUTF8String &name,
                   const GUTF8String &oldname, bool rename, bool previous)
{
  if (!rename)
    return name.length() && name!=id;
  // A nonempty replacement name preserves the existing flag.
  if (!name)
    return oldname.length() && oldname!=name;
  return previous;
}

static void
write_directory_names(ByteStream &stream, const GUTF8String &id,
                      const GUTF8String &name, const GUTF8String &title,
                      bool with_name, bool with_title)
{
  write_directory_string(stream, id);
  if (with_name && name.length())
    write_directory_string(stream, name);
  if (with_title && title.length())
    write_directory_string(stream, title);
}

void
DjVmDir::encode(const GP<ByteStream> &gstr, const bool bundled, const bool do_rename) const
{
  DEBUG_MSG("DjVmDir::encode(): encoding contents of the 'DIRM' chunk do_rename=" << do_rename << "\n");
  DEBUG_MAKE_INDENT(3);
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  gstr->write8(version | ((int)bundled << 7));
  gstr->write16(files_list.size());
  if (!files_list.size())
    return;

  int shared=0;
  for (GPosition pos=files_list; pos; ++pos)
    shared += files_list[pos]->is_shared_anno();
  if (shared>1)
    G_THROW( ERR_MSG("DjVmDir.multi_save") );
  if (bundled)
    write_directory_offsets(*gstr, files_list);

  const GP<ByteStream> body=BSByteStream::create(gstr, 50);
  for (GPosition pos=files_list; pos; ++pos)
    body->write24(files_list[pos]->size);

  // DIRM stores all flags before the first string.
  const bool rename=do_rename || !bundled;
  for (GPosition pos=files_list; pos; ++pos)
    {
      File &file=*files_list[pos];
      if (directory_has_name(file.id, file.name, file.oldname, rename,
                             file.flags & File::HAS_NAME))
        file.flags |= File::HAS_NAME;
      else
        file.flags &= ~File::HAS_NAME;
      if (file.title.length() && file.title!=file.id)
        file.flags |= File::HAS_TITLE;
      else
        file.flags &= ~File::HAS_TITLE;
      body->write8(file.flags);
    }
  for (GPosition pos=files_list; pos; ++pos)
    {
      const File &file=*files_list[pos];
      const GUTF8String &id=rename && !!file.name ? file.name : file.id;
      const GUTF8String &name=rename ? file.oldname : file.name;
      write_directory_names(*body, id, name, file.title,
                            file.flags & File::HAS_NAME, file.flags & File::HAS_TITLE);
    }
}

GP<DjVmDir::File>
DjVmDir::page_to_file(int page_num) const
{
   GCriticalSectionLock lock((GCriticalSection *) &class_lock);

   return page_at(indexes.pages, page_num);
}

GP<DjVmDir::File>
DjVmDir::name_to_file(const GUTF8String &name) const
{
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  return lookup_file(indexes.by_name, name);
}

GP<DjVmDir::File>
DjVmDir::id_to_file(const GUTF8String &id) const
{
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  return lookup_file(indexes.by_id, id);
}

GP<DjVmDir::File>
DjVmDir::title_to_file(const GUTF8String &title, GPosition spos) const
{
  if (! title)
    return 0;
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  if (! spos)
    for (GPosition pos = spos; pos; ++pos)
      if (files_list[pos]->is_page() && files_list[pos]->title == title)
        return files_list[pos];
  for (GPosition pos = files_list; pos; ++pos)
    if (files_list[pos]->is_page() && files_list[pos]->title == title)
      return files_list[pos];
  return 0;
}

GP<DjVmDir::File>
DjVmDir::pos_to_file(int fileno, int *ppageno) const
{
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  int pageno;
  const GPosition pos = locate_component(files_list, fileno, pageno);
  if (!pos)
    return 0;
  if (ppageno)
    *ppageno = pageno;
  return files_list[pos];
}

GPList<DjVmDir::File>
DjVmDir::get_files_list(void) const
{
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  return files_list;
}

int
DjVmDir::get_files_num(void) const
{
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  return files_list.size();
}

int
DjVmDir::get_pages_num(void) const
{
   GCriticalSectionLock lock((GCriticalSection *) &class_lock);
   return indexes.pages.size();
}

int
DjVmDir::get_file_pos(const File * f) const
{
   GCriticalSectionLock lock((GCriticalSection *) &class_lock);
   return component_position(files_list, f);
}

int
DjVmDir::get_page_pos(int page_num) const
{
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  GP<File> file = page_at(indexes.pages, page_num);
  return file ? component_position(files_list, file) : -1;
}

GP<DjVmDir::File>
DjVmDir::get_shared_anno_file(void) const
{
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  return shared_annotation(files_list);
}

int
DjVmDir::insert_file(const GP<File> &file, int pos_num)
{
  DEBUG_MSG("DjVmDir::insert_file(): name='" << file->name << "', pos=" << pos_num << "\n");
  DEBUG_MAKE_INDENT(3);
  GCriticalSectionLock lock(&class_lock);
  if (pos_num < 0)
    pos_num = files_list.size();
  insert_component(indexes, files_list, file, file->id, file->name, pos_num, &File::page_num);
  return pos_num;
}

void
DjVmDir::delete_file(const GUTF8String &id)
{
  DEBUG_MSG("Deleting file with id='" << (const char *)id << "'\n");
  DEBUG_MAKE_INDENT(3);
  GCriticalSectionLock lock(&class_lock);
  for (GPosition pos = files_list; pos; ++pos)
    {
      GP<File> file = files_list[pos];
      if (id != file->id)
        continue;
      unregister_component(indexes, file, file->id, file->name, &File::page_num);
      files_list.del(pos);
      break;
    }
}

void
DjVmDir::set_file_name(const GUTF8String &id, const GUTF8String &name)
{
  GCriticalSectionLock lock(&class_lock);
  rename_component(indexes, files_list, id, name, &File::name);
}

void
DjVmDir::set_file_title(const GUTF8String &id, const GUTF8String &title)
{
  GCriticalSectionLock lock(&class_lock);
  require_file(indexes.by_id, id)->set_title(title);
}

void
DjVmDir::confine_save_names(void)
{
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  for(GPosition pos=files_list;pos;++pos)
  {
    GP<File> file=files_list[pos];
    file->set_save_name(File::safe_component(file->get_save_name()));
  }
}

typedef GMap<GUTF8String,void *> SavedNames;
typedef GMap<GUTF8String,GPList<DjVmDir::File> > NameConflicts;

static void
collect_conflicts(const GPList<DjVmDir::File> &files, bool bundled,
                  SavedNames &used, NameConflicts &conflicts)
{
  for (GPosition pos=files; pos; ++pos)
    {
      const GUTF8String name = files[pos]->check_save_name(bundled).downcase();
      if (used.contains(name))
        conflicts[name].append(files[pos]);
      else
        used[name] = 0;
    }
}

static GUTF8String
numbered_name(const GUTF8String &name, int &count, const SavedNames &used)
{
  const int dot = name.rsearch('.', 0);
  const GUTF8String stem = dot < 0 ? name : name.substr(0, dot);
  const GUTF8String suffix = dot < 0 ? GUTF8String() : name.substr(dot, -1);
  GUTF8String candidate;
  do
    candidate = stem + "-" + GUTF8String(count++) + suffix;
  while (used.contains(candidate.downcase()));
  return candidate;
}

// Keep the first spelling in each case-insensitive group. For subsequent
// files try the load name before assigning a numbered suffix.
static void
resolve_names(const GPList<DjVmDir::File> &files, bool bundled,
              void (DjVmDir::File::*rename)(const GUTF8String &))
{
  SavedNames used;
  NameConflicts conflicts;
  collect_conflicts(files, bundled, used, conflicts);
  for (GPosition pos=conflicts; pos; ++pos)
    {
      int count = 1;
      const GPList<DjVmDir::File> &group = conflicts[pos];
      for (GPosition item=group; item; ++item)
        {
          DjVmDir::File &file = *group[item];
          GUTF8String name = file.get_load_name();
          if (!native_component_name(name) || conflicts.contains(name))
            name = numbered_name(conflicts.key(pos), count, used);
          (file.*rename)(name);
          used[name] = 0;
        }
    }
}

GPList<DjVmDir::File>
DjVmDir::resolve_duplicates(const bool save_as_bundled)
{
  GCriticalSectionLock lock(&class_lock);
  resolve_names(files_list, save_as_bundled, &File::set_save_name);
  return files_list;
}

#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

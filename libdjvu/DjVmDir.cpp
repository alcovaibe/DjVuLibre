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
#include <climits>
#include <cstring>
#include <string>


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
// Read the NUL-delimited name block incrementally. Most fields fit in one
// buffer. Only a field crossing a refill needs temporary storage.
class DirectoryStrings
{
  ByteStream &body;
  char buffer[4096];
  const char *ptr = buffer;
  const char *end = buffer;
  std::string partial;

  bool available()
  {
    if (ptr == end)
      {
        ptr = buffer;
        end = buffer + body.read(buffer, sizeof(buffer));
      }
    return ptr != end;
  }

  void append(const char *start, size_t count)
  {
    // DjVu string lengths and their trailing NUL must fit an int.
    if (count > INT_MAX - 1 - partial.size())
      G_THROW(ERR_MSG("DjVmDir.corrupt"));
    partial.append(start, count);
  }

  GUTF8String take()
  {
    partial.clear();
    while (available())
      {
        const auto *zero = static_cast<const char *>(std::memchr(ptr, 0, end-ptr));
        const char *begin = ptr;
        if (zero)
          {
            ptr = zero + 1;
            if (partial.empty())
              return GUTF8String(begin);
            append(begin, zero-begin);
            break;
          }
        append(ptr, end-ptr);
        ptr = end;
      }
    // Older writers may omit the last terminator or optional strings.
    return GUTF8String(partial.c_str());
  }

public:
  explicit DirectoryStrings(ByteStream &stream) : body(stream) {}

  void read(GUTF8String &id, GUTF8String &name, GUTF8String &title,
            bool has_name, bool has_title)
  {
    if (!available())
      G_THROW(ByteStream::EndOfFile);
    id = take();
    name = has_name ? take() : id;
    if (has_title)
      {
        const GUTF8String raw = take();
        // Keep component IDs and file names byte-exact for lookup.
        title = TextCodec::decode((const char *)raw, raw.length());
      }
    else
      title = id;
  }

  void finish()
  {
    // Consume any padding and the compressed stream terminator as before.
    while (body.read(buffer, sizeof(buffer))) {}
  }
};

using DirectoryFile = DjVmDir::File;
using DirectoryFiles = GPList<DirectoryFile>;

int read_directory_header(ByteStream &input, DirectoryFiles &files)
{
  const int header = input.read8();
  const int ver = header & 0x7f;
  if (ver > DjVmDir::version)
    G_THROW(ERR_MSG("DjVmDir.version_error") "\t"
            + GUTF8String(DjVmDir::version) + "\t" + GUTF8String(ver));
  const int count = input.read16();
  read_directory_records(input, files, count, (header & 0x80) != 0, ver);
  return ver;
}

// The compressed section stores each column together, in record order.
// Only the directory knows how to update the private fields of a File.
template<class ReadFlags, class ReadNames>
void read_directory_body(const GP<ByteStream> &stream, const DirectoryFiles &files,
                         int version, ReadFlags read_flags, ReadNames read_names)
{
  if (files.isempty())
    return;
  const auto body = BSByteStream::create(stream);
  if (version)
    for (GPosition pos = files; pos; ++pos)
      files[pos]->size = body->read24();
  for (GPosition pos = files; pos; ++pos)
    read_flags(*files[pos], body->read8());
  DirectoryStrings strings(*body);
  for (GPosition pos = files; pos; ++pos)
    read_names(*files[pos], strings);
  strings.finish();
}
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

// Save names and load IDs are independent namespaces. A miss in one
// index must never fall back to the other, even when a key is required.
enum class DirectoryKey { SaveName, LoadId };

template<class Indexes>
GP<DirectoryFile>
lookup_file(const Indexes &indexes, DirectoryKey kind, const GUTF8String &key)
{
  const auto &index = kind == DirectoryKey::LoadId ? indexes.by_id : indexes.by_name;
  const GPosition pos = index.contains(key);
  if (pos)
    return index[pos];
  return nullptr;
}

template<class Indexes>
GP<DirectoryFile>
require_file(const Indexes &indexes, const GUTF8String &id)
{
  GP<DirectoryFile> file = lookup_file(indexes, DirectoryKey::LoadId, id);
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

// A page-only directory has identical physical and logical positions.
// Use the directory's own index, never a page number cached in a shared file.
struct DirectorySize
{
  int components;
  int pages;
  bool direct_position(int number) const
  {
    return number >= 0 && components == pages;
  }
};

DirectorySize directory_size(const DirectoryFiles &files, const GPArray<DirectoryFile> &pages)
{
  return {files.size(), pages.size()};
}

GP<DirectoryFile>
component_at(const DirectoryFiles &files, const GPArray<DirectoryFile> &pages,
             int number, int *page)
{
  const auto size = directory_size(files, pages);
  if (number >= size.components)
    return nullptr;
  if (size.direct_position(number))
    {
      if (page)
        *page = number;
      return pages[number];
    }
  int preceding;
  const GPosition pos = locate_component(files, number, preceding);
  if (!pos)
    return nullptr;
  if (page)
    *page = preceding;
  return files[pos];
}

int page_position(const DirectoryFiles &files, const GPArray<DirectoryFile> &pages, int number)
{
  const auto size = directory_size(files, pages);
  if (size.direct_position(number))
    return number < size.pages ? number : -1;
  const auto file = page_at(pages, number);
  return file ? component_position(files, file) : -1;
}

GP<DirectoryFile>
find_page_title(const GPArray<DirectoryFile> &pages, const GUTF8String &title,
                GUTF8String DirectoryFile::*field)
{
  if (!!title)
    for (int i = 0; i < pages.size(); ++i)
      if ((*pages[i]).*field == title)
        return pages[i];
  return nullptr;
}

template<class Indexes>
void reset_directory(DirectoryFiles &files, Indexes &indexes)
{
  files.empty();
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
  // Check the tail first for descending removals. Only consult this
  // directory's index as another directory can renumber a shared File.
  int at = pages.size()-1;
  while (at >= 0 && pages[at] != file)
    --at;
  if (at < 0)
    return;
  for (int i = at; i+1 < pages.size(); ++i)
    {
      pages[i] = pages[i+1];
      (*pages[i]).*number = i;
    }
  pages.resize(pages.size()-2);
}

template<class Indexes>
int insert_component(Indexes &indexes, GPList<DjVmDir::File> &files,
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
  const auto size = directory_size(files, indexes.pages);
  int page = size.pages;
  if (position < 0)
    position = size.components;
  if (position >= size.components)
    files.append(file);
  else
    {
      const GPosition pos = locate_component(files, position, page);
      files.insert_before(pos, file);
    }
  if (file->is_page())
    insert_page(indexes.pages, page, file, number);
  return position;
}

template<class Indexes>
void remove_component(Indexes &indexes, DirectoryFiles &files, const GUTF8String &id,
                      GUTF8String DirectoryFile::*name, int DirectoryFile::*number)
{
  // A shared record can be renamed independently of the directory.
  // Match its current ID in physical order, as before.
  for (GPosition pos = files; pos; ++pos)
    {
      const GP<DirectoryFile> file = files[pos];
      if (id != file->get_load_name())
        continue;
      indexes.by_name.del((*file).*name);
      indexes.by_id.del(file->get_load_name());
      if (file->is_page())
        remove_page(indexes.pages, file, number);
      files.del(pos);
      return;
    }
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
  GP<DjVmDir::File> file = require_file(indexes, id);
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
  reset_directory(files_list, indexes);
  try
    {
      const int ver = read_directory_header(*gstr, files_list);
      DEBUG_MSG("DIRM version=" << ver << ", files="
                << directory_size(files_list, indexes.pages).components << "\n");
      const auto set_flags = [ver](File &file, unsigned char flags) {
        if (!ver)
          {
            const unsigned char old = flags;
            flags = old & File::IS_PAGE_0 ? File::PAGE : File::INCLUDE;
            if (old & File::HAS_NAME_0)
              flags |= File::HAS_NAME;
            if (old & File::HAS_TITLE_0)
              flags |= File::HAS_TITLE;
          }
        file.flags = flags;
      };
      read_directory_body(gstr, files_list, ver, set_flags, [](File &file, DirectoryStrings &strings) {
        strings.read(file.id, file.name, file.title,
                     file.flags & File::HAS_NAME, file.flags & File::HAS_TITLE);
      });

      index_components(indexes, files_list, &File::page_num, &File::name, &File::id);
    }
  catch (...)
    {
      // A failure can occur after some indexes have already been populated.
      reset_directory(files_list, indexes);
      throw;
    }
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
distinct_field(const GUTF8String &value, const GUTF8String &fallback)
{
  return value.length() && value != fallback;
}

static bool
directory_has_name(const GUTF8String &id, const GUTF8String &name,
                   const GUTF8String &oldname, bool rename, bool previous)
{
  if (!rename)
    return distinct_field(name, id);
  // A nonempty replacement name preserves the existing flag.
  if (!name)
    return distinct_field(oldname, name);
  return previous;
}

static void
write_optional_field(ByteStream &stream, const GUTF8String &value, bool present)
{
  if (present && value.length())
    write_directory_string(stream, value);
}

// When renaming, the save name becomes the wire ID and the previous
// spelling becomes the optional name. Preserve the legacy presence test.
static void
write_directory_names(ByteStream &stream, const GUTF8String &id,
                      const GUTF8String &name, const GUTF8String &oldname,
                      bool rename, bool with_name)
{
  write_directory_string(stream, rename && !!name ? name : id);
  write_optional_field(stream, rename ? oldname : name, with_name);
}

namespace {
bool bundled_directory(const DirectoryFiles &files)
{
  GPosition pos = files;
  if (!pos)
    return true;
  const bool bundled = !djvm_dir_detail::indirect(files);
  for (++pos; pos; ++pos)
    if (bundled != (files[pos]->offset != 0))
      G_THROW(ERR_MSG("DjVmDir.bad_dir"));
  return bundled;
}

template<class WriteFlags, class WriteNames>
void write_directory(const GP<ByteStream> &stream, const DirectoryFiles &files, bool bundled,
                     WriteFlags write_flags, WriteNames write_names)
{
  stream->write8(DjVmDir::version | (int(bundled) << 7));
  stream->write16(files.size());
  if (files.isempty())
    return;
  int shared = 0;
  for (GPosition pos = files; pos; ++pos)
    shared += files[pos]->is_shared_anno();
  if (shared > 1)
    G_THROW(ERR_MSG("DjVmDir.multi_save"));
  if (bundled)
    write_directory_offsets(*stream, files);

  const auto body = BSByteStream::create(stream, 50);
  for (GPosition pos = files; pos; ++pos)
    body->write24(files[pos]->size);
  for (GPosition pos = files; pos; ++pos)
    body->write8(write_flags(*files[pos]));
  for (GPosition pos = files; pos; ++pos)
    write_names(*body, *files[pos]);
}
}

void
DjVmDir::encode(const GP<ByteStream> &gstr, const bool do_rename) const
{
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  encode(gstr, bundled_directory(files_list), do_rename);
}

void
DjVmDir::encode(const GP<ByteStream> &gstr, const bool bundled, const bool do_rename) const
{
  DEBUG_MSG("DjVmDir::encode(): encoding contents of the 'DIRM' chunk do_rename=" << do_rename << "\n");
  DEBUG_MAKE_INDENT(3);
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  const bool rename = do_rename || !bundled;
  const auto set_flags = [rename](File &file) {
    if (directory_has_name(file.id, file.name, file.oldname, rename,
                           file.flags & File::HAS_NAME))
      file.flags |= File::HAS_NAME;
    else
      file.flags &= ~File::HAS_NAME;
    if (distinct_field(file.title, file.id))
      file.flags |= File::HAS_TITLE;
    else
      file.flags &= ~File::HAS_TITLE;
    return file.flags;
  };
  write_directory(gstr, files_list, bundled, set_flags, [rename](ByteStream &out, const File &file) {
    write_directory_names(out, file.id, file.name, file.oldname, rename,
                          file.flags & File::HAS_NAME);
    write_optional_field(out, file.title, file.flags & File::HAS_TITLE);
  });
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
  return lookup_file(indexes, DirectoryKey::SaveName, name);
}

GP<DjVmDir::File>
DjVmDir::id_to_file(const GUTF8String &id) const
{
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  return lookup_file(indexes, DirectoryKey::LoadId, id);
}

GP<DjVmDir::File>
DjVmDir::title_to_file(const GUTF8String &title, GPosition) const
{
  // Preserve first-match semantics. The legacy position was never used.
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  return find_page_title(indexes.pages, title, &File::title);
}

GP<DjVmDir::File>
DjVmDir::pos_to_file(int fileno, int *ppageno) const
{
  GCriticalSectionLock lock((GCriticalSection *) &class_lock);
  return component_at(files_list, indexes.pages, fileno, ppageno);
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
  return directory_size(files_list, indexes.pages).components;
}

int
DjVmDir::get_pages_num(void) const
{
   GCriticalSectionLock lock((GCriticalSection *) &class_lock);
   return directory_size(files_list, indexes.pages).pages;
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
  return page_position(files_list, indexes.pages, page_num);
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
  return insert_component(indexes, files_list, file, file->id, file->name,
                          pos_num, &File::page_num);
}

void
DjVmDir::delete_file(const GUTF8String &id)
{
  DEBUG_MSG("Deleting file with id='" << (const char *)id << "'\n");
  DEBUG_MAKE_INDENT(3);
  GCriticalSectionLock lock(&class_lock);
  remove_component(indexes, files_list, id, &File::name, &File::page_num);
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
  require_file(indexes, id)->set_title(title);
}

// Both save-name passes must visit components in physical order.
template<class Visit>
static void
visit_save_names(const DirectoryFiles &files, Visit visit)
{
  for (GPosition pos = files; pos; ++pos)
    visit(files[pos]);
}

void
DjVmDir::confine_save_names(void)
{
  GCriticalSectionLock lock(&class_lock);
  visit_save_names(files_list, [](GP<File> file) {
    file->set_save_name(File::safe_component(file->get_save_name()));
  });
}

typedef GMap<GUTF8String,void *> SavedNames;
typedef GMap<GUTF8String,GPList<DjVmDir::File> > NameConflicts;

static void
collect_conflicts(const GPList<DjVmDir::File> &files, bool bundled,
                  SavedNames &used, NameConflicts &conflicts)
{
  visit_save_names(files, [&](const GP<DirectoryFile> &file) {
    const GUTF8String name = file->check_save_name(bundled).downcase();
    if (used.contains(name))
      conflicts[name].append(file);
    else
      used[name] = 0;
  });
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

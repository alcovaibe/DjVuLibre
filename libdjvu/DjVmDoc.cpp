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

#include "DjVmDoc.h"
#include "DjVmNav.h"
#include "DataPool.h"
#include "IFFByteStream.h"
#include "GOS.h"
#include "debug.h"


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif

static const char octets[4]={0x41,0x54,0x26,0x54};

typedef GMap<GUTF8String,GUTF8String> SavedComponents;

// A bundle keeps its directory names. An extracted page must reference
// exactly the basename written for a child or supplied by the caller.
static GUTF8String
include_name(const DjVmDir::File &file, const SavedComponents *saved, bool on_disk)
{
  if (saved)
    {
      const GPosition found = saved->contains(file.get_load_name());
      if (found)
        return (*saved)[found];
    }
  const GUTF8String &name = file.get_save_name();
  return on_disk ? DjVmDir::File::safe_component(name) : name;
}

// Copy one component, remapping INCL chunks while saving.
static void
save_file(
  IFFByteStream &iff_in, IFFByteStream &iff_out, const DjVmDir &dir,
  SavedComponents &incl, const SavedComponents *saved = nullptr, bool on_disk = false)
{
  GUTF8String chkid;
  if (iff_in.get_chunk(chkid))
  {
    iff_out.put_chunk(chkid,true);
    if(!chkid.cmp("FORM:",5))
    {
      for(;iff_in.get_chunk(chkid);iff_in.close_chunk())
      {
        iff_out.put_chunk(chkid);
        if(chkid == "INCL")
        {
          GUTF8String incl_str;
          char buffer[1024];
          int length;
          while((length=iff_in.read(buffer, 1024)))
            incl_str+=GUTF8String(buffer, length);
          // Eat '\n' in the beginning and at the end
          while(incl_str.length() && incl_str[0]=='\n')
          {
            incl_str=incl_str.substr(1,(unsigned int)(-1));
          }
          while(incl_str.length()>0 && incl_str[(int)incl_str.length()-1]=='\n')
          {
            incl_str.setat(incl_str.length()-1, 0);
          }
          GPosition pos=incl.contains(incl_str);
          if(pos)
          { 
            iff_out.get_bytestream()->writestring(incl[pos]);
          }else
          {
            GP<DjVmDir::File> incl_file=dir.id_to_file(incl_str); 
            if(incl_file)
            {
              DEBUG_MSG("INCL '"<<(const char *)incl_file->get_save_name()<<"'\n");
              const GUTF8String incl_name = include_name(*incl_file, saved, on_disk);
              incl[incl_str]=incl_name;
              iff_out.get_bytestream()->writestring(incl_name);
            }else
            {
              DEBUG_MSG("BOGUS INCL '"<<(const char *)incl_str<<"'\n");
              iff_out.copy(*iff_in.get_bytestream());
            }
          }
        }else
        {
          iff_out.copy(*iff_in.get_bytestream());
        }
        iff_out.close_chunk();
      }
    }else
    {
      iff_out.copy(*iff_in.get_bytestream());
    }
    iff_out.close_chunk();
    iff_in.close_chunk();
  }
}

DjVmDoc::DjVmDoc(void)
{
   DEBUG_MSG("DjVmDoc::DjVmDoc(): Constructing empty DjVm document.\n");
   DEBUG_MAKE_INDENT(3);
}

void
DjVmDoc::init(void)
{
  dir=DjVmDir::create();
}

GP<DjVmDoc>
DjVmDoc::create(void)
{
  DjVmDoc *doc=new DjVmDoc();
  GP<DjVmDoc> retval=doc;
  doc->init();
  return retval;
}

// A ByteStream reference can point to a caller-owned stack object.
// Copy from the current position without taking ownership of the stream.
static GP<DataPool>
copy_stream(ByteStream &stream)
{
  GP<DataPool> pool = DataPool::create();
  char buffer[1024];
  while (const size_t count = stream.read(buffer, sizeof(buffer)))
    pool->add_data(buffer, count);
  pool->set_eof();
  return pool;
}

typedef GPMap<GUTF8String,DataPool> ComponentPools;

static void
insert_component(DjVmDir &dir, ComponentPools &pools, const GP<DjVmDir::File> &file,
                 GP<DataPool> pool, int pos)
{
  if (!file)
    G_THROW(ERR_MSG("DjVmDoc.no_zero_file"));
  const GUTF8String &id = file->get_load_name();
  if (pools.contains(id))
    G_THROW(ERR_MSG("DjVmDoc.no_duplicate"));

  char buffer[4];
  if (pool->get_data(buffer, 0, 4) == 4 && !memcmp(buffer, octets, 4))
    pool = DataPool::create(pool, 4, -1);

  // The directory also validates save names and shared annotations.
  // Reserve the ID there first, then roll it back if the map cannot grow.
  dir.insert_file(file, pos);
  G_TRY {
    pools[id] = pool;
  } G_CATCH_ALL {
    dir.delete_file(id);
    G_RETHROW;
  } G_ENDCATCH;
}

void
DjVmDoc::insert_file(const GP<DjVmDir::File> &file, GP<DataPool> pool, int pos)
{
  insert_component(*dir, data, file, pool, pos);
}

void
DjVmDoc::insert_file(
  ByteStream &stream, DjVmDir::File::FILE_TYPE file_type,
  const GUTF8String &name, const GUTF8String &id, const GUTF8String &title,
  int pos)
{
  const GP<DjVmDir::File> file = DjVmDir::File::create(name, id, title, file_type);
  insert_file(file, copy_stream(stream), pos);
}

void
DjVmDoc::insert_file(
  const GP<DataPool> &pool, DjVmDir::File::FILE_TYPE file_type,
  const GUTF8String &name, const GUTF8String &id, const GUTF8String &title,
  int pos)
{
   const GP<DjVmDir::File> file(
     DjVmDir::File::create(name, id, title, file_type));
      // Call low level insert
   insert_file(file, pool, pos);
}

static void
remove_component(DjVmDir &dir, ComponentPools &pools, const GUTF8String &id)
{
  if (!pools.contains(id))
    G_THROW(GUTF8String(ERR_MSG("DjVmDoc.cant_delete") "\t") + id);
  dir.delete_file(id);
  pools.del(id);
}

void
DjVmDoc::delete_file(const GUTF8String &id)
{
  // The caller can pass a reference to the directory entry being removed.
  const GUTF8String key(id);
  remove_component(*dir, data, key);
}

void 
DjVmDoc::set_djvm_nav(GP<DjVmNav> n)
{
  if (n && ! n->isValidBookmark())
    G_THROW("Invalid bookmark data");
  nav = n;
}

static GP<DataPool>
checked_component(const ComponentPools &pools, const GUTF8String &id)
{
  GPosition pos;
  if (!pools.contains(id, pos))
    G_THROW(GUTF8String(ERR_MSG("DjVmDoc.cant_find") "\t") + id);
  const GP<DataPool> pool = pools[pos];
  G_TRY {
    const GP<IFFByteStream> iff = IFFByteStream::create(pool->get_stream());
    GUTF8String chunk;
    if (iff->get_chunk(chunk) < 0)
      G_THROW(ERR_MSG("DjVmDoc.not_IFF"));
  } G_CATCH_ALL {
    G_THROW(ERR_MSG("DjVmDoc.not_IFF") "\t" + id);
  } G_ENDCATCH;
  return pool;
}

GP<DataPool>
DjVmDoc::get_data(const GUTF8String &id) const
{
  return checked_component(data, id);
}

void
DjVmDoc::write(const GP<ByteStream> &gstr)
{
  const GMap<GUTF8String,void *> reserved;
  write(gstr,reserved);
}

static inline GUTF8String
get_name(const DjVmDir::File &file)
{
  const GUTF8String save_name(file.get_save_name());
  return save_name.length()?save_name:(file.get_load_name());
}

static bool
has_reserved_name(const GPList<DjVmDir::File> &files,
                  const GMap<GUTF8String,void *> &reserved)
{
  if (!reserved.size())
    return false;
  for (GPosition pos=files; pos; ++pos)
    if (reserved.contains(files[pos]->get_load_name()) ||
        reserved.contains(files[pos]->get_save_name()))
      return true;
  return false;
}

static GUTF8String
available_name(const GUTF8String &name, const GMap<GUTF8String,void *> &reserved,
               const GMap<GUTF8String,void *> &used)
{
  const int dot=name.rsearch('.');
  const GUTF8String stem=dot>0 ? name.substr(0,dot) : name;
  const GUTF8String extension=dot>0 ? name.substr(dot,-1) : GUTF8String();
  int series=0;
  GUTF8String candidate;
  do
    candidate=stem+"_"+GUTF8String(++series)+extension;
  while (reserved.contains(candidate) || used.contains(candidate));
  return candidate;
}

static void
rename_reserved_files(DjVmDir &dir, GPList<DjVmDir::File> &files,
                      const GMap<GUTF8String,void *> &reserved)
{
  for (;;)
    {
      GMap<GUTF8String,void *> used;
      for (GPosition pos=files; pos; ++pos)
        used[::get_name(*files[pos])]=0;
      bool changed=false;
      for (GPosition pos=files; pos; ++pos)
        {
          const GP<DjVmDir::File> file=files[pos];
          const GUTF8String name=::get_name(*file);
          if (reserved.contains(name))
            {
              dir.set_file_name(file->get_load_name(), available_name(name, reserved, used));
              changed=true;
            }
        }
      if (!changed)
        return;
      files=dir.resolve_duplicates(true);
    }
}

// Use the same header for offset measurement and the final output.
static void
begin_document(IFFByteStream &iff, DjVmDir &dir, const GP<DjVmNav> &nav, bool rename)
{
  iff.put_chunk("FORM:DJVM", 1);
  iff.put_chunk("DIRM");
  dir.encode(iff.get_bytestream(),rename);
  iff.close_chunk();
  if (nav)
    {
      iff.put_chunk("NAVM");
      nav->encode(iff.get_bytestream());
      iff.close_chunk();
    }
}

// Directory sizes must describe the rewritten bytes, including any
// renamed INCL references. Indirect records have no component offsets.
static void
prepare_directory(const GPList<DjVmDir::File> &files,
                  GPMap<GUTF8String,DataPool> &data, DjVmDir &dir,
                  bool bundled, bool rename)
{
  GMap<GUTF8String,GUTF8String> incl;
  for (GPosition pos=files; pos; ++pos)
    {
      DjVmDir::File &file = *files[pos];
      file.offset = bundled ? 0xffffffff : 0;
      GPosition entry = data.contains(file.get_load_name());
      if (!entry)
        G_THROW(ERR_MSG("DjVmDoc.no_data") "\t" + file.get_load_name());
      if (rename)
        {
          GP<ByteStream> output = ByteStream::create();
          {
            GP<IFFByteStream> input = IFFByteStream::create(data[entry]->get_stream());
            GP<IFFByteStream> target = IFFByteStream::create(output);
            ::save_file(*input, *target, dir, incl);
          }
          output->seek(0L);
          data[entry] = DataPool::create(output);
        }
      file.size = data[entry]->get_length();
      if (!file.size)
        G_THROW(ERR_MSG("DjVmDoc.zero_file"));
    }
}

static int
bundle_header_size(DjVmDir &dir, const GP<DjVmNav> &nav, bool rename)
{
  GP<IFFByteStream> header = IFFByteStream::create(ByteStream::create());
  begin_document(*header, dir, nav, rename);
  header->close_chunk();
  return header->tell();
}

static void
position_components(const GPList<DjVmDir::File> &files, int offset)
{
  for (GPosition pos=files; pos; ++pos)
    {
      if (offset & 1)
        ++offset;
      files[pos]->offset = offset;
      offset += files[pos]->size;
    }
}

// Both forms have one header. A bundle also needs the padded offsets
// of the component streams before the final DIRM can be emitted.
static void
write_document(const GP<ByteStream> &stream, DjVmDir &dir, const GP<DjVmNav> &nav,
               ComponentPools &pools, const GMap<GUTF8String,void *> *reserved)
{
  const bool bundled = reserved != nullptr;
  GPList<DjVmDir::File> files = bundled ? dir.resolve_duplicates(true) : dir.get_files_list();
  const bool rename = bundled && has_reserved_name(files, *reserved);
  if (rename)
    rename_reserved_files(dir, files, *reserved);
  prepare_directory(files, pools, dir, bundled, rename);
  if (bundled)
    position_components(files, bundle_header_size(dir, nav, rename));

  GP<IFFByteStream> iff = IFFByteStream::create(stream);
  begin_document(*iff, dir, nav, rename);
  if (bundled)
    for (GPosition pos = files; pos; ++pos)
      {
        const GP<DataPool> pool = checked_component(pools, files[pos]->get_load_name());
        if (iff->tell() & 1)
          iff->get_bytestream()->write8(0);
        iff->copy(*pool->get_stream());
      }
  iff->close_chunk();
  iff->flush();
}

void
DjVmDoc::write(const GP<ByteStream> &stream, const GMap<GUTF8String,void *> &reserved)
{
  write_document(stream, *dir, nav, data, &reserved);
}

// Read exactly the first directory. The caller still owns the open FORM
// while creating component pools. Only file-backed input can follow links.
static void
read_component_directory(IFFByteStream &iff, DjVmDir &dir, const char *form_error)
{
  GUTF8String id;
  iff.get_chunk(id);
  if (id != "FORM:DJVM")
    G_THROW(form_error);
  iff.get_chunk(id);
  if (id != "DIRM")
    G_THROW(ERR_MSG("DjVmDoc.no_dirm_chunk"));
  dir.decode(iff.get_bytestream());
  iff.close_chunk();
}

static void
load_components(DjVmDir &dir, GPMap<GUTF8String,DataPool> &data,
                const GP<DataPool> &pool, const GURL *base)
{
  data.empty();
  if (!base && dir.is_indirect())
    G_THROW(ERR_MSG("DjVmDoc.cant_read_indr"));

  const GPList<DjVmDir::File> files = dir.get_files_list();
  for (GPosition pos=files; pos; ++pos)
    {
      const DjVmDir::File &file = *files[pos];
      const GUTF8String &name = file.get_load_name();
      DEBUG_MSG("reading contents of file '" << name << "'\n");
      if (base)
        {
          const GURL::UTF8 url(DjVmDir::File::safe_component(name), *base);
          data[name] = DataPool::create(url);
        }
      else
        data[name] = DataPool::create(pool, file.offset, file.size);
    }
}

static void
read_document(DjVmDir &dir, ComponentPools &pools, const GP<DataPool> &pool,
              const GURL *url)
{
  GP<IFFByteStream> iff = IFFByteStream::create(pool->get_stream());
  read_component_directory(*iff, dir, url ? ERR_MSG("DjVmDoc.no_form_djvm2")
                                          : ERR_MSG("DjVmDoc.no_form_djvm"));
  if (url && dir.is_indirect())
    {
      const GURL base = url->base();
      load_components(dir, pools, pool, &base);
    }
  else
    load_components(dir, pools, pool, nullptr);
}

void
DjVmDoc::read(const GP<DataPool> &pool)
{
  read_document(*dir, data, pool, nullptr);
}

void
DjVmDoc::read(ByteStream &stream)
{
  read(copy_stream(stream));
}

void
DjVmDoc::read(const GURL &url)
{
  read_document(*dir, data, DataPool::create(url), &url);
}

void
DjVmDoc::write_index(const GP<ByteStream> &stream)
{
  write_document(stream, *dir, nav, data, nullptr);
}

void
DjVmDoc::save_page(
  const GURL &codebase, const DjVmDir::File &file) const
{
  GMap<GUTF8String,GUTF8String> incl;
  save_file(codebase,file,&incl);
}

void
DjVmDoc::save_page(
  const GURL &codebase, const DjVmDir::File &file,
  GMap<GUTF8String,GUTF8String> &incl ) const
{
  save_file(codebase,file,&incl);
}

void
DjVmDoc::save_file(
  const GURL &codebase, const DjVmDir::File &file) const
{
  save_file(codebase,file,0);
}

// Both the indirect index and the page streams must release an existing
// file-backed pool before opening the same path for writing.
static GURL
component_output_url(const GURL &base, const GUTF8String &name)
{
  const GURL::UTF8 url(name, base);
  DEBUG_MSG("storing file '" << url << "'\n");
  DataPool::load_file(url);
  return url;
}

static GUTF8String
save_component(const GURL &base, const DjVmDir::File &file, const DjVmDir &dir,
               SavedComponents &includes, const GP<DataPool> &pool,
               const SavedComponents *saved = nullptr)
{
  const GUTF8String name = DjVmDir::File::safe_component(file.get_save_name());
  const GURL url = component_output_url(base, name);
  const GP<ByteStream> input = pool->get_stream();
  const GP<ByteStream> output = ByteStream::create(url, "wb");
  ::save_file(*IFFByteStream::create(input), *IFFByteStream::create(output), dir,
              includes, saved, true);
  return name;
}

GUTF8String
DjVmDoc::save_file(const GURL &codebase, const DjVmDir::File &file,
                   GMap<GUTF8String,GUTF8String> &incl, const GP<DataPool> &pool) const
{
  return save_component(codebase, file, *dir, incl, pool);
}

// A page may include a shared resource through multiple paths. Follow
// directory IDs iteratively and mark each file after a successful write.
// A null output map requests just the named component.
static void
save_components(const DjVmDoc &doc, const DjVmDir &dir, const GURL &base,
                const DjVmDir::File &first, SavedComponents *saved)
{
  GPList<DjVmDir::File> pending;
  SavedComponents owners;
  if (saved)
    for (GPosition pos = *saved; pos; ++pos)
      owners[(*saved)[pos].downcase()] = saved->key(pos);
  const DjVmDir::File *file = &first;
  GP<DjVmDir::File> included;
  for (;;)
    {
      const GUTF8String &id = file->get_load_name();
      if (!saved || !saved->contains(id))
        {
          SavedComponents children;
          const GUTF8String output_key = DjVmDir::File::safe_component(file->get_save_name()).downcase();
          if (owners.contains(output_key))
            G_THROW(ERR_MSG("DjVmDir.name_in_use") "\t" + file->get_save_name());
          const GUTF8String name = save_component(base, *file, dir, children, doc.get_data(id), saved);
          owners[output_key] = id;
          if (!saved)
            return;
          (*saved)[id] = name;
          for (GPosition pos = children; pos; ++pos)
            {
              const GUTF8String &key = children.key(pos);
              if (!saved->contains(key))
                pending.append(dir.id_to_file(key));
            }
        }
      if (pending.isempty())
        return;
      GPosition pos = pending.firstpos();
      included = pending[pos];
      pending.del(pos);
      if (!included)
        G_THROW(ERR_MSG("DjVmDoc.no_data"));
      file = included;
    }
}

void
DjVmDoc::save_file(const GURL &codebase, const DjVmDir::File &file,
                   GMap<GUTF8String,GUTF8String> *incl) const
{
  save_components(*this, *dir, codebase, file, incl);
}

static void
expand_components(const DjVmDoc &doc, DjVmDir &dir, const GURL &base)
{
  dir.confine_save_names();
  const GPList<DjVmDir::File> files = dir.resolve_duplicates(false);
  for (GPosition pos = files; pos; ++pos)
    doc.save_file(base, *files[pos]);
}

void
DjVmDoc::expand(const GURL &codebase, const GUTF8String &idx_name)
{
   DEBUG_MSG("DjVmDoc::expand(): Expanding into '" << codebase << "'\n");
   DEBUG_MAKE_INDENT(3);

   // Resolve duplicates only after confining names to the output directory.
   expand_components(*this, *dir, codebase);

   if (idx_name.length())
   {
      const GURL url = component_output_url(codebase, idx_name);
      GP<ByteStream> str = ByteStream::create(url, "wb");
      write_index(str);
   }
}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

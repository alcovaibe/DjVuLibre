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

#include "DjVuDocEditor.h"
#include "DjVuImage.h"
#include "IFFByteStream.h"
#include "DataPool.h"
#include "DjVuThumbnail.h"
#include "GOS.h"
#include "GURL.h"
#include "DjVuAnno.h"
#include "DjVmNav.h"

#include "debug.h"

#include <ctype.h>

#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif


static const char octets[4]={0x41,0x54,0x26,0x54};

int        DjVuDocEditor::thumbnails_per_file=10;

// This is a structure for active files and DataPools. It may contain
// a DjVuFile, which is currently being used by someone (I check the list
// and get rid of hanging files from time to time) or a DataPool,
// which is "custom" with respect to the document (was modified or
// inserted), or both.
//
// DjVuFile is set to smth!=0 when it's created using url_to_file().
//          It's reset back to ZERO in clean_files_map() when
//	  it sees, that a given file is not used by anyone.
// DataPool is updated when a file is inserted
class DjVuDocEditor::File : public GPEnabled
{
public:
  // 'pool' below may be non-zero only if it cannot be retrieved
  // by the DjVuDocument, that is it either corresponds to a
  // modified DjVuFile or it has been inserted. Otherwise it's ZERO
  // Once someone assigns a non-zero DataPool, it remains non-ZERO
  // (may be updated if the file gets modified) and may be reset
  // only by save() or save_as() functions.
  GP<DataPool>	pool;

  // If 'file' is non-zero, it means, that it's being used by someone
  // We check for unused files from time to time and ZERO them.
  // But before we do it, we may save the DataPool in the case if
  // file has been modified.
  GP<DjVuFile>	file;
};

typedef GPMap<GUTF8String, DjVuDocEditor::File> EditorFiles;

// Newly inserted components have no backing directory data yet. Publish
// their owned pool before exposing any references to the new component.
static void
cache_inserted_pool(EditorFiles &files, GCriticalSection &guard,
                    const GUTF8String &id, const GP<DataPool> &pool)
{
  GP<DjVuDocEditor::File> entry=new DjVuDocEditor::File;
  entry->pool=pool;
  GCriticalSectionLock lock(&guard);
  files[id]=entry;
}

// During child import a decoder may have been attached to the parent.
// Publish the rewritten INCL bytes without replacing that decoder.
static void
update_imported_pool(EditorFiles &files, GCriticalSection &guard,
                     const GUTF8String &id, const GP<DataPool> &pool)
{
  GCriticalSectionLock lock(&guard);
  files[id]->pool=pool;
}

void
DjVuDocEditor::check(void)
{
   if (!initialized) G_THROW( ERR_MSG("DjVuDocEditor.not_init") );
}

DjVuDocEditor::DjVuDocEditor(void)
{
   initialized=false;
   refresh_cb=0;
   refresh_cl_data=0;
}

typedef GPMap<GUTF8String, DataPool> EditorThumbnails;

static void
clear_thumbnails(EditorThumbnails &images, GCriticalSection &guard)
{
  GCriticalSectionLock lock(&guard);
  images.empty();
}

// Read from the base document while THUM records are still available.
// Once imported, thumbnails follow page IDs across directory edits.
static void
import_thumbnails(DjVuDocEditor &editor, EditorThumbnails &images)
{
  const int count=editor.get_pages_num();
  for (int page=0; page<count; ++page)
    {
      const auto image=editor.DjVuDocument::get_thumbnail(page, true);
      if (image)
        images[editor.page_to_id(page)]=image;
    }
}

DjVuDocEditor::~DjVuDocEditor(void)
{
   clear_thumbnails(thumb_map, thumb_lock);
   DataPool::close_all();
}

// A new editor needs a valid empty DJVM stream before document initialization.
static GP<DataPool>
empty_document(GURL &name)
{
  name=GURL::Filename::UTF8("noname.djvu");
  const GP<DjVmDoc> doc=DjVmDoc::create();
  const GP<ByteStream> stream=ByteStream::create();
  doc->write(stream);
  stream->seek(0, SEEK_SET);
  return DataPool::create(stream);
}

// The base document requests its bytes through the editor. Publish the
// initialized flag first, after setting up the source URL and pool.
static void
attach_editor(DjVuDocEditor &editor, const GURL &url, bool &initialized)
{
  initialized=true;
  editor.DjVuDocument::init(url, &editor);
}

// Keep the original document and its port routes alive until the editable
// directory and thumbnails have both been imported. A converted pool answers
// requests for the original URL without rewriting the source on disk.
template<class Finish>
static void
read_editor_source(DjVuDocEditor &editor, const GURL &url, GP<DataPool> &pool,
                   int &type, int &pages, Finish finish)
{
  const auto source=DjVuDocument::create_wait(url, &editor);
  if (!source->is_init_ok())
    G_THROW( ERR_MSG("DjVuDocEditor.open_fail") "\t" +url.get_string());

  type=source->get_doc_type();
  pages=source->get_pages_num();
  if (type==DjVuDocument::OLD_BUNDLED || type==DjVuDocument::OLD_INDEXED ||
      type==DjVuDocument::SINGLE_PAGE)
    {
      const auto bytes=ByteStream::create();
      source->write(bytes, true);
      bytes->seek(0);
      pool=DataPool::create(bytes);
    }
  finish();
}

void
DjVuDocEditor::init(void)
{
   DEBUG_MSG("DjVuDocEditor::init() called\n");
   DEBUG_MAKE_INDENT(3);

      // If you remove this check be sure to delete thumb_map
   if (initialized) G_THROW( ERR_MSG("DjVuDocEditor.init") );

   doc_pool=empty_document(doc_url);

   orig_doc_type=UNKNOWN_TYPE;
   orig_doc_pages=0;

   attach_editor(*this, doc_url, initialized);
}

void
DjVuDocEditor::init(const GURL &url)
{
   DEBUG_MSG("DjVuDocEditor::init() called: url='" << url << "'\n");
   DEBUG_MAKE_INDENT(3);

      // If you remove this check be sure to delete thumb_map
   if (initialized)
     G_THROW( ERR_MSG("DjVuDocEditor.init") );

   doc_pool=DataPool::create(url);
   doc_url=url;
   read_editor_source(*this, doc_url, doc_pool, orig_doc_type, orig_doc_pages, [&] {
     attach_editor(*this, doc_url, initialized);
     GCriticalSectionLock lock(&thumb_lock);
     import_thumbnails(*this, thumb_map);
     unfile_thumbnails();
   });
}

// Document URLs normally contain the stable load ID. A cached file can
// also have an updated save name after set_file_name(). Use the document's
// ID-first lookup order and keep the cache keyed by load ID.
static GP<DjVmDir::File>
editor_record(const DjVmDir &directory, const GUTF8String &key)
{
  const auto file = directory.id_to_file(key);
  return file ? file : directory.name_to_file(key);
}

// All component-cache lookups use the original load ID. In particular,
// a lookup on a missing record must never insert an empty map entry.
static GP<DjVuDocEditor::File>
cached_component(const EditorFiles &files, const GUTF8String &id)
{
  const GPosition pos=files.contains(id);
  if (pos)
    return files[pos];
  return 0;
}

static GP<DataPool>
component_data(const EditorFiles &files, const GUTF8String &id)
{
  const auto entry=cached_component(files, id);
  if (!entry)
    return 0;
  if (entry->file)
    {
      const auto data=entry->file->get_init_data_pool();
      if (data)
        return data;
    }
  return entry->pool;
}

static GP<DjVuFile>
cached_decoder(const EditorFiles &files, const GUTF8String &id)
{
  const auto entry=cached_component(files, id);
  if (entry)
    return entry->file;
  return 0;
}

// A decoder may be recreated after an idle period. Attach it without
// replacing an inserted or modified pool already stored under this ID.
static void
cache_decoder(EditorFiles &files, const GUTF8String &id, const GP<DjVuFile> &file)
{
  const auto entry=cached_component(files, id);
  if (entry)
    entry->file=file;
  else
    {
      const GP<DjVuDocEditor::File> created=new DjVuDocEditor::File;
      created->file=file;
      files[id]=created;
    }
}

static void
rename_cached_component(const EditorFiles &files, const GUTF8String &id,
                        const GUTF8String &name)
{
  const auto entry=cached_component(files, id);
  if (entry)
    {
      const auto pool=entry->pool;
      if (pool)
        pool->load_file();
      const auto file=entry->file;
      if (file)
        file->set_name(name);
    }
}

GP<DataPool>
DjVuDocEditor::request_data(const DjVuPort * source, const GURL & url)
{
   DEBUG_MSG("DjVuDocEditor::request_data(): url='" << url << "'\n");
   DEBUG_MAKE_INDENT(3);

      // Check if we have either original data or converted (to new format),
      // if all the story is about the DjVuDocument's data
   if (url==doc_url)
     return doc_pool;

      // Now see if we have any file matching the url
   const GP<DjVmDir::File> frec(editor_record(*djvm_dir, url.fname()));
   if (frec)
   {
      GCriticalSectionLock lock(&files_lock);
      const auto data=component_data(files_map, frec->get_load_name());
      if (data)
        return data;
   }

      // Finally let DjVuDocument cope with it. It may be a connected DataPool
      // for a BUNDLED format. Or it may be a file. Anyway, it was not
      // manually included, so it should be in the document.
   const GP<DataPool> pool(DjVuDocument::request_data(source, url));

      // We do NOT update the 'File' structure, because our rule is that
      // we keep a separate copy of DataPool in 'File' only if it cannot
      // be retrieved from DjVuDocument (like it has been "inserted" or
      // corresponds to a modified file).
   return pool;
}

// Release an idle decoder without losing edits that exist only in memory.
// Pass the reference itself so that checking get_count() does not retain it.
static void
release_idle_file(GP<DjVuFile> &file, GP<DataPool> &pool)
{
  if (file && file->get_count()==1)
    {
      DEBUG_MSG("ZEROing file '" << file->get_url() << "'\n");
      if (file->is_modified())
        pool=file->get_djvu_data(false);
      file=0;
    }
}

static void
prune_components(EditorFiles &files)
{
   for(GPosition pos=files;pos;)
   {
      const auto f=files[pos];
      release_idle_file(f->file, f->pool);
      if (!f->file && !f->pool)
      {
         DEBUG_MSG("Removing record '" << files.key(pos) << "'\n");
         GPosition this_pos=pos;
         ++pos;
         files.del(this_pos);
      } else ++pos;
   }
}

void
DjVuDocEditor::clean_files_map(void)
      // Will go thru the map of files looking for unreferenced
      // files or records w/o DjVuFile and DataPool.
      // These will be modified and/or removed.
{
   DEBUG_MSG("DjVuDocEditor::clean_files_map() called\n");
   DEBUG_MAKE_INDENT(3);

   GCriticalSectionLock lock(&files_lock);

   prune_components(files_map);
}

GP<DjVuFile>
DjVuDocEditor::url_to_file(const GURL & url, bool dont_create) const
{
   DEBUG_MSG("DjVuDocEditor::url_to_file(): url='" << url << "'\n");
   DEBUG_MAKE_INDENT(3);

      // Check if have a DjVuFile with this url cached (created before
      // and either still active or left because it has been modified)
   GP<DjVmDir::File> frec;
   if((const DjVmDir *)djvm_dir)
     frec=editor_record(*djvm_dir, url.fname());
   if (frec)
   {
      GCriticalSectionLock lock(&(const_cast<DjVuDocEditor *>(this)->files_lock));
      const auto cached=cached_decoder(files_map, frec->get_load_name());
      if (cached)
        return cached;
   }

   const_cast<DjVuDocEditor *>(this)->clean_files_map();

      // We don't have the file cached. Let DjVuDocument create the file.
   const GP<DjVuFile> file(DjVuDocument::url_to_file(url, dont_create));

      // And add it to our private "cache"
   if (file && frec)
   {
      GCriticalSectionLock lock(&(const_cast<DjVuDocEditor *>(this)->files_lock));
      cache_decoder(const_cast<DjVuDocEditor *>(this)->files_map,
                    frec->get_load_name(), file);
   }

   return file;
}

GUTF8String
DjVuDocEditor::page_to_id(int page_num) const
{
   if (page_num<0 || page_num>=get_pages_num())
     G_THROW( ERR_MSG("DjVuDocEditor.page_num") "\t"+GUTF8String(page_num));
   const GP<DjVmDir::File> f(djvm_dir->page_to_file(page_num));
   if (! f)
     G_THROW( ERR_MSG("DjVuDocEditor.page_num") "\t"+GUTF8String(page_num));

   return f->get_load_name();
}

GUTF8String
DjVuDocEditor::find_unique_id(GUTF8String id)
{
  const GP<DjVmDir> dir(get_djvm_dir());

  GUTF8String base, ext;
  const int dot=id.rsearch('.');
  if(dot >= 0)
  {
    base=id.substr(0,dot);
    ext=id.substr(dot+1,(unsigned int)-1);
  }else
  {
    base=id;
  }

  int cnt=0;
  while (!(!dir->id_to_file(id) &&
           !dir->name_to_file(id) &&
           !dir->title_to_file(id)))
  {
     cnt++;
     id=base+"_"+GUTF8String(cnt);
     if (ext.length())
       id+="."+ext;
  }
  return id;
}

// Use the original trimmed INCL name as the map key and the resolved URL
// to load the child from the parent file's directory.
static GUTF8String
read_include_name(IFFByteStream &input)
{
  GUTF8String name;
  char buffer[1024];
  int length;
  while ((length=input.read(buffer, sizeof(buffer))))
    name+=GUTF8String(buffer, length);
  while (name.length() && isspace((unsigned char)name[0]))
    name=name.substr(1, (unsigned int)-1);
  while (name.length() && isspace((unsigned char)name[(int)name.length()-1]))
    name.setat(name.length()-1, 0);
  return name;
}

static void
write_include(IFFByteStream &out, const GUTF8String &id)
{
  out.put_chunk("INCL");
  out.get_bytestream()->writestring(id);
  out.close_chunk();
}

// Pool insertion strips references. Group insertion resolves child URLs
// recursively and rewrites successful references to their directory IDs.
// In both cases copy all other chunks, including unknown ones, in order.
template<class ImportChild>
static GP<DataPool>
rewrite_includes(const GP<DataPool> &pool, const GURL *parent,
                 const GP<DjVmDir::File> &shared, GUTF8String &errors,
                 ImportChild import_child)
{
  const GP<IFFByteStream> input=IFFByteStream::create(pool->get_stream());
  const GP<ByteStream> bytes=ByteStream::create();
  const GP<IFFByteStream> output=IFFByteStream::create(bytes);
  GUTF8String id;
  if (!input->get_chunk(id) && !parent)
    return pool;
  output->put_chunk(id);
  bool found=false;
  while (input->get_chunk(id))
    {
      if (id!="INCL")
        {
          output->put_chunk(id);
          output->copy(*input->get_bytestream());
          input->close_chunk();
          output->close_chunk();
          if (shared && id=="INFO")
            write_include(*output, shared->get_load_name());
          continue;
        }
      found=true;
      if (!parent)
        {
          input->close_chunk();
          continue;
        }
      const GUTF8String name=read_include_name(*input);
      input->close_chunk();
      G_TRY
        {
          if (!name.length())
            G_THROW(ERR_MSG("DjVuFile.malformed"));
          const GURL::UTF8 url(name, parent->base());
          GUTF8String child_id;
          if (import_child(url, name, child_id))
            write_include(*output, child_id);
        }
      G_CATCH(exc)
        {
          // A failed child must not suppress subsequent valid references.
          if (errors.length())
            errors+="\n\n";
          errors+=exc.get_cause();
        }
      G_ENDCATCH;
    }
  output->close_chunk();
  if (!parent && !found)
    return pool;

  // Group imports can refer to temporary files. Always own the new bytes.
  bytes->seek(0);
  return DataPool::create(bytes);
}

GP<DataPool>
DjVuDocEditor::strip_incl_chunks(const GP<DataPool> &pool)
{
  GUTF8String errors;
  return rewrite_includes(pool, 0, 0, errors,
    [](const GURL &, const GUTF8String &, GUTF8String &) { return false; });
}

GUTF8String
DjVuDocEditor::insert_file(const GURL &file_url, const GUTF8String &parent_id,
                           int chunk_num, DjVuPort *source)
      // Will open the 'file_name' and insert it into an existing DjVuFile
      // with ID 'parent_id'. Will insert the INCL chunk at position chunk_num
      // Will NOT process ANY files included into the file being inserted.
      // Moreover it will strip out any INCL chunks in that file...
{
   DEBUG_MSG("DjVuDocEditor::insert_file(): fname='" << file_url <<
             "', parent_id='" << parent_id << "'\n");
   DEBUG_MAKE_INDENT(3);
   const GP<DjVmDir> dir(get_djvm_dir());

   if(!source)
     source=this;
      // Create DataPool and see if the file exists
   GP<DataPool> file_pool;
   if(file_url.is_empty()||file_url.is_local_file_url())
   {
     file_pool=DataPool::create(file_url);
   }else
   {
     file_pool=source->request_data(source, file_url);
     if(source != this)
     {
       file_pool=DataPool::create(file_pool->get_stream());
     }
   }
   if(file_pool && file_url && DjVuDocument::djvu_import_codec)
   {
     (*DjVuDocument::djvu_import_codec)(file_pool,file_url,properties.needs_compression,properties.can_compress);
   }

      // Strip any INCL chunks
   file_pool=strip_incl_chunks(file_pool);

      // Check if parent ID is valid
   GP<DjVmDir::File> parent_frec(dir->id_to_file(parent_id));
   if (!parent_frec)
     parent_frec=dir->name_to_file(parent_id);
   if (!parent_frec)
     parent_frec=dir->title_to_file(parent_id);
   if (!parent_frec)
     G_THROW( ERR_MSG("DjVuDocEditor.no_file") "\t" +parent_id);
   const GP<DjVuFile> parent_file(get_djvu_file(parent_id));
   if (!parent_file)
     G_THROW( ERR_MSG("DjVuDocEditor.create_fail") "\t"+parent_id);

      // Now obtain ID for the new file
   const GUTF8String id(find_unique_id(file_url.fname()));

      // Add it into the directory
   const GP<DjVmDir::File> frec(
     DjVmDir::File::create(id, id, id, DjVmDir::File::INCLUDE));
   int pos=dir->get_file_pos(parent_frec);
   if (pos>=0)
     ++pos;
   dir->insert_file(frec, pos);

   cache_inserted_pool(files_map, files_lock, id, file_pool);

      // And insert it into the parent DjVuFile
   parent_file->insert_file(id, chunk_num);

   return id;
}

// Index pages with an NDIR describe their children and must not be
// inserted as ordinary pages. Reject other containers before scanning.
static bool
is_insertable_page(DataPool &pool, const GURL &url)
{
  GP<IFFByteStream> iff=IFFByteStream::create(pool.get_stream());
  GUTF8String id;
  iff->get_chunk(id);
  if (id!="FORM:DJVI" && id!="FORM:DJVU" && id!="FORM:BM44" && id!="FORM:PM44")
    G_THROW( ERR_MSG("DjVuDocEditor.not_1_page") "\t"+url.get_string());
  while (iff->get_chunk(id))
    {
      if (id=="NDIR")
        return false;
      iff->close_chunk();
    }
  return true;
}

      // First it will insert the 'file_url' at position 'file_pos'.
      //
      // Then it will process all the INCL chunks in the file and try to do
      // the same thing with the included files. If insertion of an included
      // file fails, it will proceed with other INCL chunks until it does
      // them all. In the very end we will throw exception to let the caller
      // know about problems with included files.
      //
      // If the name of a file being inserted conflicts with some other
      // name, which has been in DjVmDir prior to call to this function,
      // it will be modified. name2id is the translation table to
      // keep track of these modifications.
      //
      // Also, if a name is in name2id, we will not insert that file again.
      //
      // Will return TRUE if the file has been successfully inserted.
      // FALSE, if the file contains NDIR chunk and has been skipped.
// A position from the alias map can serve both the duplicate check
// and the ID lookup. Never insert an entry just to test for a match.
static const GUTF8String *
imported_id(const GMap<GUTF8String,GUTF8String> &aliases, const GUTF8String &name)
{
  const GPosition pos=aliases.contains(name);
  return pos ? &aliases[pos] : nullptr;
}

bool
DjVuDocEditor::insert_file(const GURL &file_url, bool is_page,
  int & file_pos, GMap<GUTF8String, GUTF8String> & name2id,
  DjVuPort *source)
{

  DEBUG_MSG("DjVuDocEditor::insert_file(): file_url='" << file_url <<
             "', is_page='" << is_page << "'\n");
  DEBUG_MAKE_INDENT(3);
  if (refresh_cb)
    refresh_cb(refresh_cl_data);


      // We do not want to insert the same file twice (important when
      // we insert a group of files at the same time using insert_group())
      // So we check if we already did that and return if so.
  if (imported_id(name2id, file_url.fname()))
    return true;

  if(!source)
    source=this;

  GP<DataPool> file_pool;
  if(file_url.is_empty()||file_url.is_local_file_url())
  {
    file_pool=DataPool::create(file_url);
  }
  else
  {
    file_pool=source->request_data(source, file_url);
    if(source != this)
    {
      file_pool=DataPool::create(file_pool->get_stream());
    }
  }
       // Create DataPool and see if the file exists
  if(file_pool && !file_url.is_empty() && DjVuDocument::djvu_import_codec)
  {
      (*DjVuDocument::djvu_import_codec)(file_pool,file_url,
                                         properties.needs_compression,
                                         properties.can_compress);
  }

  if (!is_insertable_page(*file_pool, file_url))
    return false;
  return insert_file(file_pool,file_url,is_page,file_pos,name2id,source);
}

static void
remember_id(GMap<GUTF8String,GUTF8String> &aliases, const GUTF8String &name,
            const GUTF8String &id)
{
  aliases[name]=id;
}

// Reuse an existing include under its original ID, even when the caller
// supplied a different filename. A matching pool can record the alias
// early, but only equal IFF contents finish the insertion here.
static bool
reuse_include(DjVuDocument &document, DjVmDir &dir, DataPool &incoming,
              const GUTF8String &name, GMap<GUTF8String,GUTF8String> &aliases)
{
  GPList<DjVmDir::File> files=dir.get_files_list();
  for (GPosition pos=files; pos; ++pos)
    {
      const GP<DjVmDir::File> entry=files[pos];
      if (!entry->is_include() || (entry->size && entry->size!=incoming.get_length()))
        continue;
      const GUTF8String id=entry->get_load_name();
      GP<DjVuFile> file=document.get_djvu_file(id, false);
      const GP<DataPool> pool=file->get_djvu_data(false);
      if (incoming.simple_compare(*pool))
        remember_id(aliases, name, id);
      const GP<IFFByteStream> existing=IFFByteStream::create(pool->get_stream());
      const GP<IFFByteStream> candidate=IFFByteStream::create(incoming.get_stream());
      file=0;
      if (existing->compare(*candidate))
        {
          remember_id(aliases, name, id);
          return true;
        }
    }
  return false;
}

bool
DjVuDocEditor::insert_file(const GP<DataPool> &file_pool,
  const GURL &file_url, bool is_page,
  int & file_pos, GMap<GUTF8String, GUTF8String> & name2id,
  DjVuPort *source)
{
  GUTF8String errors;
  if(file_pool)
  {
    const GP<DjVmDir> dir(get_djvm_dir());
    G_TRY
    {
      const GUTF8String name=file_url.fname();
      GUTF8String id;
      if (const auto known=imported_id(name2id, name))
        id=*known;
      else
        {
          if (!is_page && reuse_include(*this, *dir, *file_pool, name, name2id))
            return true;
          id=find_unique_id(name);
          remember_id(name2id, name, id);
        }

         // Good. Before we continue with the included files we want to
         // complete insertion of this one. Notice, that insertion of
         // children may fail, in which case we will have to modify
         // data for this file to get rid of invalid INCL

         // Create a file record with the chosen ID
      const GP<DjVmDir::File> file(DjVmDir::File::create(id, id, id,
        is_page ? DjVmDir::File::PAGE : DjVmDir::File::INCLUDE ));

         // And insert it into the directory
      file_pos=dir->insert_file(file, file_pos);

      cache_inserted_pool(files_map, files_lock, id, file_pool);

      const auto import_child=[&](const GURL &url, const GUTF8String &child_name,
                                  GUTF8String &child_id)
        {
          if (!insert_file(url, false, file_pos, name2id, source))
            return false;
          child_id=name2id[child_name];
          return true;
        };
      const GP<DataPool> new_file_pool=rewrite_includes(
        file_pool, &file_url, djvm_dir->get_shared_anno_file(), errors, import_child);
      if (file_pos>=0)
        ++file_pos;
      update_imported_pool(files_map, files_lock, id, new_file_pool);
    } G_CATCH(exc) {
      if (errors.length())
        errors+="\n\n";
      errors+=exc.get_cause();
      G_THROW(errors);
    } G_ENDCATCH;

      // The only place where we intercept exceptions is when we process
      // included files. We want to process all of them even if we failed to
      // process one. But here we need to let the exception propagate...
    if (errors.length())
      G_THROW(errors);

    return true;
  }
  return false;
}

// During a group import the original and the renamed document must both
// stay alive while insert_file resolves shared components through their ports.
template<class Insert>
static void
import_pages(DjVuDocEditor &editor, const GURL &url,
             DjVuPort::ErrorRecoveryAction recovery, bool verbose, Insert insert)
{
  GMap<GUTF8String,void *> reserved;
  editor.map_ids(reserved);
  DEBUG_MSG("Read DjVuDocument furl='" << url << "'\n");
  GP<ByteStream> bytes = ByteStream::create();
  GP<DjVuDocument> source = DjVuDocument::create_noinit();
  source->set_verbose_eof(verbose);
  source->set_recover_errors(recovery);
  source->init(url);
  source->wait_for_complete_init();
  DjVuPort::get_portcaster()->add_route(source, &editor);
  DEBUG_MSG("Saving DjVuDocument url='" << url << "' with unique names\n");
  source->write(bytes, reserved);
  bytes->seek(0L);
  DEBUG_MSG("Loading unique names\n");
  GP<DjVuDocument> renamed = DjVuDocument::create(bytes);
  renamed->set_verbose_eof(verbose);
  renamed->set_recover_errors(recovery);
  renamed->wait_for_complete_init();
  DjVuPort::get_portcaster()->add_route(renamed, &editor);
  bytes = 0;
  DEBUG_MSG("Inserting pages\n");
  const int count = renamed->get_pages_num();
  for (int page=0; page<count; ++page)
    insert(renamed->page_to_url(page), renamed);
}

// Read the container after applying the import codec. A repeated filename
// needs the same ID reservation and renaming pass as a multipage document.
static bool
needs_page_import(const GP<DataPool> &data, const GURL &url,
                  const GMap<GUTF8String, GUTF8String> &names)
{
  GUTF8String id;
  IFFByteStream::create(data->get_stream())->get_chunk(id);
  return imported_id(names, url.fname()) || id=="FORM:DJVM";
}

// Report every failed source after processing the group. In particular,
// successful insertions between failures keep their original order.
template<class Import>
static void
import_sources(const GList<GURL> &sources, Import import_source)
{
  GUTF8String errors;
  for (GPosition pos=sources; pos; ++pos)
    {
      const GURL &url=sources[pos];
      DEBUG_MSG("Inserting file '" << url << "'\n");
      G_TRY
        {
          import_source(url);
        }
      G_CATCH(exc)
        {
          if (errors.length())
            errors+="\n\n";
          errors+=exc.get_cause();
        }
      G_ENDCATCH;
    }
  if (errors.length())
    G_THROW(errors);
}

void
DjVuDocEditor::insert_group(const GList<GURL> & file_urls, int page_num,
                             void (* _refresh_cb)(void *), void * _cl_data)
      // The function will insert every file from the list at position
      // corresponding to page_num. If page_num is negative, concatenation
      // will occur. Included files will be processed as well
{
  refresh_cb=_refresh_cb;
  refresh_cl_data=_cl_data;

  G_TRY
  {

     // First translate the page_num to file_pos.
    const GP<DjVmDir> dir(get_djvm_dir());
    int file_pos;
    if (page_num<0 || page_num>=dir->get_pages_num())
    {
      file_pos=-1;
    }
    else
    {
      file_pos=dir->get_page_pos(page_num);
    }

       // Now call the insert_file() for every page. We will remember the
       // name2id translation table. Thus insert_file() will remember IDs
       // it assigned to shared files
    GMap<GUTF8String, GUTF8String> name2id;

    import_sources(file_urls, [&](const GURL &furl) {
        GP<DataPool> data=DataPool::create(furl);
        if (data && furl.is_valid() && furl.is_local_file_url() && djvu_import_codec)
          djvu_import_codec(data, furl, properties.needs_compression, properties.can_compress);
        if (needs_page_import(data, furl, name2id))
        {
          import_pages(*this, furl, recover_errors, verbose_eof,
                       [&](const GURL &url, DjVuDocument *source) {
                         insert_file(url, true, file_pos, name2id, source);
                       });
        }
        else
        {
          insert_file(furl, true, file_pos, name2id, this);
        }
    });
  } G_CATCH_ALL
  {
    refresh_cb=0;
    refresh_cl_data=0;
    G_RETHROW;
  } G_ENDCATCH;
  refresh_cb=0;
  refresh_cl_data=0;
}

// Single-page imports and shared-annotation exclusions use the same
// ordered URL list as batch operations.
static GList<GURL>
single_url(const GURL &url)
{
  GList<GURL> list;
  list.append(url);
  return list;
}

void
DjVuDocEditor::insert_page(const GURL &file_url, int page_num)
{
   DEBUG_MSG("DjVuDocEditor::insert_page(): furl='" << file_url << "'\n");
   DEBUG_MAKE_INDENT(3);

   insert_group(single_url(file_url), page_num);
}

void
DjVuDocEditor::insert_page(GP<DataPool> & _file_pool,
			   const GURL & file_url, int page_num)
      // Use _file_pool as source of data, create a new DjVuFile
      // with name file_name, and insert it as page number page_num
{
   DEBUG_MSG("DjVuDocEditor::insert_page(): pool size='" <<
	     _file_pool->get_size() << "'\n");
   DEBUG_MAKE_INDENT(3);

   const GP<DjVmDir> dir(get_djvm_dir());

      // Strip any INCL chunks (we do not allow to insert hierarchies
      // using this function)
   const GP<DataPool> file_pool(strip_incl_chunks(_file_pool));
   
      // Now obtain ID for the new file
   const GUTF8String id(find_unique_id(file_url.fname()));

      // Add it into the directory
   const GP<DjVmDir::File> frec(DjVmDir::File::create(
     id, id, id, DjVmDir::File::PAGE));
   // A negative page number means append, never an index into the page array.
   const int pos=page_num<0 ? -1 : dir->get_page_pos(page_num);
   dir->insert_file(frec, pos);

   cache_inserted_pool(files_map, files_lock, id, file_pool);
}

static GP<DjVmDir::File>
included_record(const DjVmDir &directory, const GP<DjVuFile> &file)
{
  if (!file)
    G_THROW( ERR_MSG("DjVuDocEditor.no_file") );
  const auto key = file->get_url().fname();
  const auto record = editor_record(directory, key);
  if (!record)
    G_THROW( ERR_MSG("DjVuDocEditor.no_file") "\t" + key );
  return record;
}

typedef GMap<GUTF8String, void *> FileSet;

template<class Key>
static bool
already_visited(GMap<Key, void *> &visited, const Key &key)
{
  if (visited.contains(key))
    return true;
  visited[key]=0;
  return false;
}

// Record every incoming edge, including later visits to a shared file.
// For a flat page-to-leaf graph, removing pages only subtracts those
// edges. Nested includes or a page used as an include need a fresh walk.
template<class Seen>
static void
collect_parents(DjVmDir &directory, const GP<DjVuFile> &file,
                FileSet &refs, Seen seen, bool &flat,
                const GUTF8String *parent=0, GP<DjVmDir::File> record=nullptr)
{
  if (!file)
    G_THROW( ERR_MSG("DjVuDocEditor.no_file") );
  if (!record)
    record=included_record(directory, file);
  const GUTF8String id=record->get_load_name();
  if (parent)
    {
      void *&entry=refs[id];
      if (!entry)
        entry=new FileSet;
      (*static_cast<FileSet *>(entry))[*parent]=0;
      if (record->is_page())
        flat=false;
    }
  if (seen(id, *file))
    return;

  const GPList<DjVuFile> children=file->get_included_files(false);
  if (parent && !children.isempty())
    flat=false;
  for (GPosition pos=children; pos; ++pos)
    collect_parents(directory, children[pos], refs, seen, flat, &id);
}

void
DjVuDocEditor::generate_ref_map(const GP<DjVuFile> & file,
				GMap<GUTF8String, void *> & ref_map,
				GMap<GURL, void *> & visit_map)
      // This private function is used to generate a list (implemented as map)
      // of files referencing the given file. To get list of all parents
      // for file with ID 'id' iterate map obtained as
      // *((GMap<GUTF8String, void *> *) ref_map[id])
{
   bool flat=true;
   collect_parents(*djvm_dir, file, ref_map, [&](const GUTF8String &, const DjVuFile &child) {
     return already_visited(visit_map, child.get_url());
   }, flat);
}

namespace {
// The legacy reference map stores one heap-allocated parent set per
// child. Release any remaining sets even when a nested edit throws.
struct IncludeParents
{
  FileSet entries;

  IncludeParents() {}
  ~IncludeParents()
  {
    for (GPosition pos=entries; pos; ++pos)
      delete static_cast<FileSet *>(entries[pos]);
  }
private:
  IncludeParents(const IncludeParents &);
  IncludeParents &operator=(const IncludeParents &);
};

struct FileRemoval
{
  DjVuDocument &document;
  const GP<DjVmDir> &directory;
  GCriticalSection &thumb_lock;
  GPMap<GUTF8String, DataPool> &thumb_map;
};
}

// Keep the reference sets alive only for the edits that can use them.
// A renamed page may have the same URL as another page's load ID.
// Resolve roots by page index and track the graph by stable IDs.
template<class Edit>
static void
with_include_parents(DjVuDocument &document, DjVmDir &directory, Edit edit)
{
  IncludeParents refs;
  bool flat=true;
  {
    FileSet visited;
    const auto seen=[&](const GUTF8String &id, const DjVuFile &) {
      return already_visited(visited, id);
    };
    const int count=directory.get_pages_num();
    for (int page=0; page<count; ++page)
      collect_parents(directory, document.get_djvu_file(page), refs.entries, seen,
                      flat, nullptr, directory.page_to_file(page));
  }
  edit(refs.entries, flat);
}

static void
unlink_parents(DjVuDocument &document, const GUTF8String &id, FileSet &refs)
{
  GPosition entry=refs.contains(id);
  if (!entry)
    return;
  FileSet *parents=static_cast<FileSet *>(refs[entry]);
  if (!parents)
    return;
  for (GPosition pos=*parents; pos; ++pos)
    {
      const GUTF8String parent_id(parents->key(pos));
      const GP<DjVuFile> parent=document.get_djvu_file(parent_id);
      if (parent)
        parent->unlink_file(id);
    }
  delete parents;
  refs.del(entry);
}

// Only the last parent can retire a shared include. Finish removing the
// current directory record and thumbnail even if a child fails.
static void
remove_component(const FileRemoval &edit, const GUTF8String &id,
                 bool remove_unref, FileSet &refs)
{
  unlink_parents(edit.document, id, refs);
  GUTF8String errors;
  const GP<DjVuFile> file=edit.document.get_djvu_file(id);
  if (file)
    {
      G_TRY
        {
          GPList<DjVuFile> children=file->get_included_files(false);
          for (GPosition pos=children; pos; ++pos)
            {
              const auto child=included_record(*edit.directory, children[pos]);
              const GUTF8String child_id=child->get_load_name();
              const GPosition entry=refs.contains(child_id);
              FileSet *parents=entry ? static_cast<FileSet *>(refs[entry]) : 0;
              if (parents)
                parents->del(id);
              if (remove_unref && (!parents || !parents->size()))
                remove_component(edit, child_id, remove_unref, refs);
            }
        }
      G_CATCH(exc)
        {
          errors+=exc.get_cause();
        }
      G_ENDCATCH;
    }

  edit.directory->delete_file(id);
  GCriticalSectionLock lock(&edit.thumb_lock);
  GPosition pos(edit.thumb_map.contains(id));
  if (pos)
    edit.thumb_map.del(pos);
  if (errors.length())
    G_THROW(errors);
}

void
DjVuDocEditor::remove_file(const GUTF8String &id, bool remove_unref,
                           GMap<GUTF8String, void *> &ref_map)
{
  const FileRemoval edit={*this, djvm_dir, thumb_lock, thumb_map};
  remove_component(edit, id, remove_unref, ref_map);
}

void
DjVuDocEditor::remove_file(const GUTF8String &id, bool remove_unref)
{
  DEBUG_MSG("DjVuDocEditor::remove_file(): id='" << id << "'\n");
  DEBUG_MAKE_INDENT(3);

  if (!djvm_dir->id_to_file(id))
    G_THROW( ERR_MSG("DjVuDocEditor.no_file") "\t"+id);

  with_include_parents(*this, *djvm_dir, [&](FileSet &refs, bool) {
    remove_file(id, remove_unref, refs);
  });
}

void
DjVuDocEditor::remove_page(int page_num, bool remove_unref)
{
   DEBUG_MSG("DjVuDocEditor::remove_page(): page_num=" << page_num << "\n");
   DEBUG_MAKE_INDENT(3);

      // Translate the page_num to ID
   GP<DjVmDir> djvm_dir=get_djvm_dir();
   if (page_num<0 || page_num>=djvm_dir->get_pages_num())
      G_THROW( ERR_MSG("DjVuDocEditor.bad_page") "\t"+GUTF8String(page_num));

      // And call general remove_file()
   remove_file(djvm_dir->page_to_file(page_num)->get_load_name(), remove_unref);
}

// Resolve page numbers before edits change the directory's page order.
static GList<GUTF8String>
page_ids(DjVmDir &directory, const GList<int> &pages)
{
  GList<GUTF8String> ids;
  for (GPosition pos=pages; pos; ++pos)
    {
      const GP<DjVmDir::File> file=directory.page_to_file(pages[pos]);
      if (file)
        ids.append(file->get_load_name());
    }
  return ids;
}

template<class Remove>
static void
remove_selected_pages(DjVuDocEditor &editor, DjVmDir &directory,
                      const GList<int> &pages, bool remove_unref, Remove remove)
{
  const GList<GUTF8String> ids=page_ids(directory, pages);
  GPosition pos=ids;
  if (!pos)
    return;
  with_include_parents(editor, directory, [&](FileSet &refs, bool flat) {
    remove(ids[pos], refs);
    ++pos;
    if (flat)
      for (; pos; ++pos)
        if (directory.id_to_file(ids[pos]))
          remove(ids[pos], refs);
  });
  // For a nested graph, rebuild after each edit as reachability can change.
  for (; pos; ++pos)
    if (directory.id_to_file(ids[pos]))
      editor.remove_file(ids[pos], remove_unref);
}

void
DjVuDocEditor::remove_pages(const GList<int> &page_list, bool remove_unref)
{
  DEBUG_MSG("DjVuDocEditor::remove_pages() called\n");
  DEBUG_MAKE_INDENT(3);
  const GP<DjVmDir> directory=get_djvm_dir();
  if (directory)
    remove_selected_pages(*this, *directory, page_list, remove_unref,
      [&](const GUTF8String &id, FileSet &refs) { remove_file(id, remove_unref, refs); });
}

// The insertion position is measured after erasing the original record.
// Only pull dependencies forward. Appending a page never moves its children.
static void
move_component(DjVuDocument &document, const GP<DjVmDir> &directory,
               const GUTF8String &id, int &file_pos, FileSet &visited)
{
  if (visited.contains(id))
    return;
  visited[id]=0;
  GP<DjVmDir::File> record=directory->id_to_file(id);
  if (!record)
    return;
  record=new DjVmDir::File(*record);
  directory->delete_file(id);
  directory->insert_file(record, file_pos);
  if (file_pos<0)
    return;

  ++file_pos;
  const GP<DjVuFile> file=document.get_djvu_file(id);
  if (!file)
    return;
  GPList<DjVuFile> children=file->get_included_files(false);
  for (GPosition pos=children; pos; ++pos)
    {
      const GUTF8String name(children[pos]->get_url().fname());
      const GP<DjVmDir::File> child=editor_record(*directory, name);
      if (child && directory->get_file_pos(child)>file_pos)
        move_component(document, directory, child->get_load_name(), file_pos, visited);
    }
}

void
DjVuDocEditor::move_file(const GUTF8String &id, int &file_pos,
                         GMap<GUTF8String, void *> &map)
{
  move_component(*this, djvm_dir, id, file_pos, map);
}

void
DjVuDocEditor::move_page(int page_num, int new_page_num)
{
  DEBUG_MSG("DjVuDocEditor::move_page(): page_num=" << page_num <<
	    ", new_page_num=" << new_page_num << "\n");
  DEBUG_MAKE_INDENT(3);

  if (page_num==new_page_num) return;

  int pages_num=get_pages_num();
  if (page_num<0 || page_num>=pages_num)
    G_THROW( ERR_MSG("DjVuDocEditor.bad_page") "\t"+GUTF8String(page_num));

  const GUTF8String id(page_to_id(page_num));
  int file_pos=-1;
  if (new_page_num>=0 && new_page_num<pages_num)
    {
      if (new_page_num>page_num)        // Moving toward the end
	{
	  if (new_page_num<pages_num-1)
	    file_pos=djvm_dir->get_page_pos(new_page_num+1)-1;
	}
      else
	file_pos=djvm_dir->get_page_pos(new_page_num);
    }

  GMap<GUTF8String, void *> map;
  move_file(id, file_pos, map);
}

#ifdef _WIN32_WCE_EMULATION         // Work around odd behavior under WCE Emulation
#define CALLINGCONVENTION __cdecl
#else
#define CALLINGCONVENTION  /* */
#endif

static int
CALLINGCONVENTION
cmp(const void * ptr1, const void * ptr2)
{
   int num1=*(int *) ptr1;
   int num2=*(int *) ptr2;
   return num1<num2 ? -1 : num1>num2 ? 1 : 0;
}

static GList<int>
sortList(const GList<int> & list)
{
   GArray<int> a(list.size()-1);
   int cnt;
   GPosition pos;
   for(pos=list, cnt=0;pos;++pos, cnt++)
      a[cnt]=list[pos];

   qsort((int *) a, a.size(), sizeof(int), cmp);

   GList<int> l;
   for(int i=0;i<a.size();i++)
      l.append(a[i]);

   return l;
}

// Move the outermost page first. A page clipped at either boundary
// reserves that slot so subsequent pages keep their relative order.
static void
shift_selected_pages(DjVuDocEditor &editor, const GP<DjVmDir> &directory,
                     const GList<int> &sorted, int shift)
{
  const GList<GUTF8String> ids=page_ids(*directory, sorted);
  const bool toward_end=shift>0;
  int boundary=toward_end ? directory->get_pages_num()-1 : 0;
  GPosition pos=toward_end ? ids.lastpos() : ids.firstpos();
  while (pos)
    {
      const GP<DjVmDir::File> file=directory->id_to_file(ids[pos]);
      if (file)
        {
          const int page=file->get_page_num();
          int target=page+shift;
          if (toward_end && target>boundary)
            target=boundary--;
          else if (!toward_end && target<boundary)
            target=boundary++;
          editor.move_page(page, target);
        }
      if (toward_end)
        --pos;
      else
        ++pos;
    }
}

void
DjVuDocEditor::move_pages(const GList<int> &page_list, int shift)
{
  if (shift)
    shift_selected_pages(*this, djvm_dir, sortList(page_list), shift);
}

void
DjVuDocEditor::set_file_name(const GUTF8String &id, const GUTF8String &name)
{
   DEBUG_MSG("DjVuDocEditor::set_file_name(), id='" << id << "', name='" << name << "'\n");
   DEBUG_MAKE_INDENT(3);

      // It's important to get the URL now, because later (after we
      // change DjVmDir) id_to_url() will be returning a modified value
   GURL url=id_to_url(id);

      // Change DjVmDir. It will check if the name is unique
   djvm_dir->set_file_name(id, name);

   rename_cached_component(files_map, id, name);
}

void
DjVuDocEditor::set_page_name(int page_num, const GUTF8String &name)
{
   DEBUG_MSG("DjVuDocEditor::set_page_name(), page_num='" << page_num << "'\n");
   DEBUG_MAKE_INDENT(3);

   if (page_num<0 || page_num>=get_pages_num())
      G_THROW( ERR_MSG("DjVuDocEditor.bad_page") "\t"+GUTF8String(page_num));

   set_file_name(page_to_id(page_num), name);
}

void
DjVuDocEditor::set_file_title(const GUTF8String &id, const GUTF8String &title)
{
   DEBUG_MSG("DjVuDocEditor::set_file_title(), id='" << id << "', title='" << title << "'\n");
   DEBUG_MAKE_INDENT(3);

      // Just change DjVmDir. It will check if the title is unique
   djvm_dir->set_file_title(id, title);
}

void
DjVuDocEditor::set_page_title(int page_num, const GUTF8String &title)
{
   DEBUG_MSG("DjVuDocEditor::set_page_title(), page_num='" << page_num << "'\n");
   DEBUG_MAKE_INDENT(3);

   if (page_num<0 || page_num>=get_pages_num())
      G_THROW( ERR_MSG("DjVuDocEditor.bad_page") "\t"+GUTF8String(page_num));

   set_file_title(page_to_id(page_num), title);
}

//****************************************************************************
//************************** Shared annotations ******************************
//****************************************************************************

// Flatten inherited annotations only. Keep the decoder lock through both
// the replacement and the data-pool rebuild, including the idle-file reset.
static void
flatten_page_annotations(DjVuFile &file, const GList<GURL> &ignored)
{
  int max_level=0;
  const GP<ByteStream> merged=file.get_merged_anno(ignored, &max_level);
  if (!merged || max_level<=0)
    return;

  GSafeFlags &flags=file.get_safe_flags();
  GMonitorLock lock(&flags);
  while (flags & DjVuFile::DECODING)
    flags.wait();

  const GP<DjVuAnno> annotations=DjVuAnno::create();
  annotations->decode(merged);
  const GP<ByteStream> data=ByteStream::create();
  annotations->encode(data);
  data->seek(0);
  file.anno=data;
  file.rebuild_data_pool();
  if ((flags & (DjVuFile::DECODE_OK | DjVuFile::DECODE_FAILED |
                DjVuFile::DECODE_STOPPED))==0)
    file.anno=0;
}

// Preserve the shared annotation file. Iterate a snapshot because deleting
// an empty component can change the directory and unlink other records.
static void
clean_included_annotations(DjVuDocEditor &editor, DjVmDir &directory,
                            const GUTF8String &shared_id,
                            void (*progress)(float, void *), void *data)
{
  GPList<DjVmDir::File> files=directory.get_files_list();
  int index=0;
  for (GPosition pos=files; pos; ++pos, ++index)
    {
      const GP<DjVmDir::File> entry=files[pos];
      if (!entry->is_page() && entry->get_load_name()!=shared_id)
        {
          const GP<DjVuFile> file=editor.get_djvu_file(entry->get_load_name());
          if (file)
            {
              file->remove_anno();
              if (file->get_chunks_number()==0)
                editor.remove_file(entry->get_load_name(), true);
            }
        }
      if (progress)
        progress(float(0.5+index/2.0/files.size()), data);
    }
}

void
DjVuDocEditor::simplify_anno(void (* progress_cb)(float progress, void *),
                             void * cl_data)
      // It's important that no decoding is done while this function
      // is running. Otherwise the DjVuFile's decoding routines and
      // this function may attempt to decode/modify a file's
      // annotations at the same time.
{
      // Get the name of the SHARED_ANNO file. We will not
      // touch that file (will not move annotations from it)
   GP<DjVmDir::File> shared_file=djvm_dir->get_shared_anno_file();
   GUTF8String shared_id;
   if (shared_file)
      shared_id=shared_file->get_load_name();

   const auto ignore_list=shared_id.length() ? single_url(id_to_url(shared_id)) : GList<GURL>();

      // First, for every page get merged (or "flatten" or "projected")
      // annotations and store them inside the top-level page file
   int pages_num=djvm_dir->get_pages_num();
   for(int page_num=0;page_num<pages_num;page_num++)
   {
      GP<DjVuFile> djvu_file=get_djvu_file(page_num);
      if (!djvu_file)
        G_THROW( ERR_MSG("DjVuDocEditor.page_fail") "\t" + GUTF8String(page_num));
      flatten_page_annotations(*djvu_file, ignore_list);
      if (progress_cb)
        progress_cb((float)(page_num/2.0/pages_num), cl_data);
   }

   clean_included_annotations(*this, *djvm_dir, shared_id, progress_cb, cl_data);
}

static GP<DataPool>
empty_shared_annotations()
{
  const GP<ByteStream> bytes=ByteStream::create();
  const GP<IFFByteStream> out=IFFByteStream::create(bytes);
  out->put_chunk("FORM:DJVI");
  out->put_chunk("ANTa");
  out->close_chunk();
  out->close_chunk();
  bytes->flush();
  bytes->seek(0);
  return DataPool::create(bytes);
}

void
DjVuDocEditor::create_shared_anno_file(void (* progress_cb)(float progress, void *),
                                       void * cl_data)
{
   if (djvm_dir->get_shared_anno_file())
      G_THROW( ERR_MSG("DjVuDocEditor.share_fail") );

   const GP<DataPool> file_pool=empty_shared_annotations();

      // Get a unique ID for the new file
   const GUTF8String id(find_unique_id("shared_anno.iff"));

      // Add it into the directory
   GP<DjVmDir::File> frec(DjVmDir::File::create(id, id, id,
     DjVmDir::File::SHARED_ANNO));
   djvm_dir->insert_file(frec, 1);

   cache_inserted_pool(files_map, files_lock, id, file_pool);

      // Now include this shared file into every top-level page file
   int pages_num=djvm_dir->get_pages_num();
   for(int page_num=0;page_num<pages_num;page_num++)
   {
      GP<DjVuFile> djvu_file=get_djvu_file(page_num);
      djvu_file->insert_file(id, 1);

      if (progress_cb)
         progress_cb((float) page_num/pages_num, cl_data);
   }
}

void 
DjVuDocEditor::set_djvm_nav(GP<DjVmNav> n)
{
  if (n && ! n->isValidBookmark())
    G_THROW("Invalid bookmark data");
  djvm_nav = n;
}

GP<DjVuFile>
DjVuDocEditor::get_shared_anno_file(void)
{
   GP<DjVuFile> djvu_file;

   GP<DjVmDir::File> frec=djvm_dir->get_shared_anno_file();
   if (frec)
      djvu_file=get_djvu_file(frec->get_load_name());

   return djvu_file;
}

// Query by page ID, never by position in the thumbnail map. Missing
// thumbnails are allowed for any page while editing a document.
static const GP<DataPool> *
stored_thumbnail(const EditorThumbnails &thumbnails, const GUTF8String &id)
{
  const GPosition pos=thumbnails.contains(id);
  return pos ? &thumbnails[pos] : nullptr;
}

GP<DataPool>
DjVuDocEditor::get_thumbnail(int page_num, bool dont_decode)
      // We override DjVuDocument::get_thumbnail() here because
      // pages may have been shuffled and those "thumbnail file records"
      // from the DjVmDir do not describe things correctly.
      //
      // So, first we will check the thumb_map[] if we have a predecoded
      // thumbnail for the given page. If this is the case, we will
      // return it. Otherwise we will ask DjVuDocument to generate
      // this thumbnail for us.
{
   const GUTF8String id(page_to_id(page_num));

   GCriticalSectionLock lock(&thumb_lock);
   const auto image=stored_thumbnail(thumb_map, id);
   if (image)
     return *image;
   unfile_thumbnails();
   return DjVuDocument::get_thumbnail(page_num, dont_decode);
}

int
DjVuDocEditor::get_thumbnails_num(void) const
{
   GCriticalSectionLock lock((GCriticalSection *) &thumb_lock);

   int cnt=0;
   int pages_num=get_pages_num();
   for(int page_num=0;page_num<pages_num;page_num++)
   {
     if (stored_thumbnail(thumb_map, page_to_id(page_num)))
       cnt++;
   }
   return cnt;
}

static int
thumbnail_short_side(const GP<ByteStream> &data)
{
  const GP<IW44Image> image=IW44Image::create_decode(IW44Image::COLOR);
  image->decode_chunk(data);
  const int width=image->get_width();
  const int height=image->get_height();
  return width<height ? width : height;
}

int
DjVuDocEditor::get_thumbnails_size(void) const
{
   DEBUG_MSG("DjVuDocEditor::remove_thumbnails(): doing it\n");
   DEBUG_MAKE_INDENT(3);

   GCriticalSectionLock lock((GCriticalSection *) &thumb_lock);

   int pages_num=get_pages_num();
   for(int page_num=0;page_num<pages_num;page_num++)
   {
     const auto image=stored_thumbnail(thumb_map, page_to_id(page_num));
     if (image)
       return thumbnail_short_side((*image)->get_stream());
  }
  return -1;
}

void
DjVuDocEditor::remove_thumbnails(void)
{
   DEBUG_MSG("DjVuDocEditor::remove_thumbnails(): doing it\n");
   DEBUG_MAKE_INDENT(3);

   unfile_thumbnails();

   DEBUG_MSG("clearing thumb_map\n");
   clear_thumbnails(thumb_map, thumb_lock);
}

// Invalidate outstanding requests before dropping the THUM entries.
// Directory updates may trigger callbacks, so the queue lock must be
// released before touching the directory.
static void
discard_thumbnails(GPList<DjVuDocument::ThumbReq> &requests, GCriticalSection &guard,
                   const GP<DjVmDir> &djvm_dir)
{
   {
     GCriticalSectionLock lock(&guard);
     requests.empty();
   }
   if((const DjVmDir *)djvm_dir)
   {
     GPList<DjVmDir::File> xfiles_list=djvm_dir->get_files_list();
     for(GPosition pos=xfiles_list;pos;++pos)
     {
       GP<DjVmDir::File> f=xfiles_list[pos];
       if (f->is_thumbnails())
         djvm_dir->delete_file(f->get_load_name());
     }
   }
}

void
DjVuDocEditor::unfile_thumbnails(void)
      // Will erase all "THUMBNAILS" files from DjVmDir.
      // This function is useful when filing thumbnails (to get rid of
      // those files, which currently exist: they need to be replaced
      // anyway) and when calling DjVuDocument::get_thumbnail() to
      // be sure, that it will not use wrong information from DjVmDir
{
   DEBUG_MSG("DjVuDocEditor::unfile_thumbnails(): updating DjVmDir\n");
   DEBUG_MAKE_INDENT(3);

   discard_thumbnails(pending.thumbnails, pending.thumbnails_lock, djvm_dir);
}

// The caller holds thumb_lock while reading this group of images.
static GP<DataPool>
thumbnail_bundle(const DjVuDocEditor &editor,
                 const EditorThumbnails &thumbnails,
                 int first, int count, GUTF8String &last_id)
{
  const GP<ByteStream> bytes=ByteStream::create();
  const GP<IFFByteStream> out=IFFByteStream::create(bytes);
  out->put_chunk("FORM:THUM");
  for (int page=first; page<first+count; ++page)
    {
      last_id=editor.page_to_id(page);
      const auto image=stored_thumbnail(thumbnails, last_id);
      if (!image)
        G_THROW( ERR_MSG("DjVuDocEditor.no_thumb") "\t"+GUTF8String(page));
      out->put_chunk("TH44");
      out->copy(*(*image)->get_stream());
      out->close_chunk();
    }
  out->close_chunk();
  bytes->seek(0);
  return DataPool::create(bytes);
}

void
DjVuDocEditor::file_thumbnails(void)
      // The purpose of this function is to create files containing
      // thumbnail images and register them in DjVmDir.
      // If some of the thumbnail images are missing, they'll
      // be generated with generate_thumbnails()
{
   DEBUG_MSG("DjVuDocEditor::file_thumbnails(): updating DjVmDir\n");
   DEBUG_MAKE_INDENT(3);
   unfile_thumbnails();

      // Generate thumbnails if they're missing due to some reason.
   int thumb_num=get_thumbnails_num();
   int size=thumb_num>0 ? get_thumbnails_size() : 128;
   if (thumb_num!=get_pages_num())
   {
     generate_thumbnails(size);
   }

   DEBUG_MSG("filing thumbnails\n");

   GCriticalSectionLock lock(&thumb_lock);

   const int pages=djvm_dir->get_pages_num();
   for (int first=0; first<pages;)
     {
       // The first thumbnail stands alone. Remaining files cover up
       // to thumbnails_per_file pages and use the final page's basename.
       const int limit=first==0 || thumbnails_per_file<1 ? 1 : thumbnails_per_file;
       const int count=limit<pages-first ? limit : pages-first;
       GUTF8String id;
       const GP<DataPool> pool=thumbnail_bundle(*this, thumb_map, first, count, id);
       const int dot=id.rsearch('.');
       id=find_unique_id(id.substr(0, dot>0 ? dot : id.length())+".thumb");

       const GP<DjVmDir::File> file=DjVmDir::File::create(
         id, id, id, DjVmDir::File::THUMBNAILS);
       djvm_dir->insert_file(file, djvm_dir->get_page_pos(first));

       // Register the pool so save_as can read the new component.
       cache_inserted_pool(files_map, files_lock, id, pool);
       first+=count;
     }
}

// Unlike an on-demand request, the editor needs a rewound stream to
// populate the persistent thumbnail map.
static GP<DataPool>
page_thumbnail(const DjVuDocument &document, int page, int width)
{
  const GP<DjVuImage> image=document.get_page(page, true);
  const int height=image->get_height()*width/image->get_width();
  const GP<ByteStream> data=encode_thumbnail(*image, width, height,
                                              document.get_thumbnails_gamma());
  data->seek(0L);
  return DataPool::create(data);
}

static void
ensure_thumbnail(DjVuDocEditor &editor, EditorThumbnails &images, int page, int width)
{
  const GUTF8String id=editor.page_to_id(page);
  if (!stored_thumbnail(images, id))
    {
      const auto thumbnail=page_thumbnail(editor, page, width);
      images[id]=thumbnail;
    }
}

int
DjVuDocEditor::generate_thumbnails(int thumb_size, int page_num)
{
   DEBUG_MSG("DjVuDocEditor::generate_thumbnails(): doing it\n");
   DEBUG_MAKE_INDENT(3);

   if(page_num<(djvm_dir->get_pages_num()))
   {
      ensure_thumbnail(*this, thumb_map, page_num, thumb_size);
      ++page_num;
   }
   else
   {
     page_num = -1;
   }
   return page_num;
}

void
DjVuDocEditor::generate_thumbnails(int thumb_size,
                                   bool (* cb)(int page_num, void *),
                                   void * cl_data)
{
   int page_num=0;
   do
   {
     page_num=generate_thumbnails(thumb_size,page_num);
     if (cb && page_num>0) if (cb(page_num-1, cl_data)) return;
   } while(page_num>=0);
}

static void
store_file(const GP<DjVmDir> & src_djvm_dir, const GP<DjVmDoc> & djvm_doc,
           GP<DjVuFile> & djvu_file, GMap<GURL, void *> & map)
{
   GURL url=djvu_file->get_url();
   if (!map.contains(url))
   {
      map[url]=0;

         // Store included files first
      GPList<DjVuFile> djvu_files_list=djvu_file->get_included_files(false);
      for(GPosition pos=djvu_files_list;pos;++pos)
         store_file(src_djvm_dir, djvm_doc, djvu_files_list[pos], map);

         // Now store contents of this file
      GP<DataPool> file_data=djvu_file->get_djvu_data(false);
      GP<DjVmDir::File> frec=src_djvm_dir->name_to_file(url.name());
      if (frec)
      {
         frec=new DjVmDir::File(*frec);
         djvm_doc->insert_file(frec, file_data, -1);
      }
   }
}

// Pages are sorted by the caller. Share one visited set across all of
// them so an included dictionary is written once, before its first page.
static void
write_selection(DjVuDocument &document, const GP<DjVmDir> &directory,
                const GList<int> &pages, const GP<ByteStream> &output)
{
  const GP<DjVmDoc> selected=DjVmDoc::create();
  GMap<GURL, void *> visited;
  for (GPosition pos=pages; pos; ++pos)
    {
      const GP<DjVmDir::File> record=directory->page_to_file(pages[pos]);
      if (record)
        {
          GP<DjVuFile> file=document.get_djvu_file(record->get_load_name());
          if (file)
            store_file(directory, selected, file, visited);
        }
    }
  selected->write(output);
}

void
DjVuDocEditor::save_pages_as(const GP<ByteStream> &str, const GList<int> &pages)
{
  write_selection(*this, djvm_dir, sortList(pages), str);
}

typedef GMap<GUTF8String, GUTF8String> SavedNames;

static void
remember_unchanged_files(EditorFiles &files, const GP<DjVmDir> &directory,
                         SavedNames &saved)
{
  for (GPosition pos=files; pos; ++pos)
    {
      const GP<DjVuDocEditor::File> entry=files[pos];
      if (entry->pool || (entry->file && entry->file->is_modified()))
        continue;
      const GUTF8String id=files.key(pos);
      const GUTF8String save_name(directory->id_to_file(id)->get_save_name());
      if (id==save_name)
        saved[id]=id;
    }
}

void
DjVuDocEditor::save_file(const GUTF8String &id, const GURL &codebase,
                         const bool only_modified, GMap<GUTF8String,GUTF8String> &map)
{
  if (only_modified)
    remember_unchanged_files(files_map, djvm_dir, map);
  save_file(id, codebase, map);
}

// Indirect output always asks an active file for its current contents.
// A standalone page may reuse its cached bytes if the file is unchanged.
static GP<DataPool>
cached_output(EditorFiles &files, const GUTF8String &id, bool standalone)
{
  const auto entry=cached_component(files, id);
  if (!entry)
    return 0;
  if (!entry->file || (standalone && entry->pool && !entry->file->is_modified()))
    return entry->pool;
  return entry->file->get_djvu_data(false);
}

static void
save_component(DjVuDocument &document, const GP<DjVmDir> &directory,
               EditorFiles &files, const GUTF8String &id, const GURL &codebase,
               SavedNames &saved)
{
  DEBUG_MSG("DjVuDocEditor::save_file(): ID='" << id << "'\n");
  DEBUG_MAKE_INDENT(3);
  if (saved.contains(id))
    return;
  const GP<DjVmDir::File> file=directory->id_to_file(id);
  GP<DataPool> pool=cached_output(files, id, false);
  if (!pool)
    pool=DjVuPort::get_portcaster()->request_data(&document, document.id_to_url(id));
  if (!pool)
    {
      saved[id]=file->get_save_name();
      return;
    }

  // Register this component before following any of its INCL chunks.
  SavedNames includes;
  saved[id]=document.get_djvm_doc()->save_file(codebase, *file, includes, pool);
  for (GPosition pos=includes; pos; ++pos)
    save_component(document, directory, files, includes.key(pos), codebase, saved);
}

void
DjVuDocEditor::save_file(const GUTF8String &id, const GURL &codebase,
                         GMap<GUTF8String,GUTF8String> &map)
{
  save_component(*this, djvm_dir, files_map, id, codebase, map);
}

void
DjVuDocEditor::save(void)
{
   DEBUG_MSG("DjVuDocEditor::save(): saving the file\n");
   DEBUG_MAKE_INDENT(3);

   if (!can_be_saved())
     G_THROW( ERR_MSG("DjVuDocEditor.cant_save") );
   save_as(GURL(), orig_doc_type!=INDIRECT);
}

void
DjVuDocEditor::write(const GP<ByteStream> &gbs, bool force_djvm)
{
  DEBUG_MSG("DjVuDocEditor::write()\n");
  DEBUG_MAKE_INDENT(3);
  if (get_thumbnails_num()==get_pages_num())
  {
    file_thumbnails();
  }else
  { 
    remove_thumbnails();
  }
  clean_files_map();
  DjVuDocument::write(gbs,force_djvm);
}

void
DjVuDocEditor::write(
  const GP<ByteStream> &gbs,const GMap<GUTF8String,void *> &reserved)
{
  DEBUG_MSG("DjVuDocEditor::write()\n");
  DEBUG_MAKE_INDENT(3);
  if (get_thumbnails_num()==get_pages_num())
  {
    file_thumbnails();
  }else
  { 
    remove_thumbnails();
  }
  clean_files_map();
  DjVuDocument::write(gbs,reserved);
}

// Indirect documents store component data separately. Their index consists
// of one DIRM and, when present, the navigation chunk.
static void
write_indirect_index(IFFByteStream &iff, DjVmDir &directory, const GP<DjVmNav> &nav)
{
  iff.put_chunk("FORM:DJVM", 1);
  iff.put_chunk("DIRM");
  directory.encode(iff.get_bytestream());
  iff.close_chunk();
  if (nav)
    {
      iff.put_chunk("NAVM");
      nav->encode(iff.get_bytestream());
      iff.close_chunk();
    }
  iff.close_chunk();
  iff.flush();
}

// A standalone page goes to disk as DJVU. The editor still needs its
// one-page DJVM representation in memory for subsequent edits.
static void
write_standalone_page(DjVuDocument &document, const GP<DjVmDir> &directory,
                      EditorFiles &files, const GURL &target)
{
  const GURL url=document.page_to_url(0);
  const GUTF8String id(directory->page_to_file(0)->get_load_name());
  GP<DataPool> pool=cached_output(files, id, true);
  if (!pool)
    pool=DjVuPort::get_portcaster()->request_data(&document, url);
  if (pool)
    {
      DEBUG_MSG("Saving '" << url << "' to '" << target << "'\n");
      DataPool::load_file(target);
      const GP<ByteStream> output=ByteStream::create(target, "wb");
      output->writall(octets, 4);
      const GP<ByteStream> input=pool->get_stream();
      output->copy(*input);
    }
}

// Writing the bundle recalculates offsets. Publish its pool and directory
// together, whether backing the editor with a file or a memory stream.
static void
store_bundle(DjVuDocument &document, const GURL *target, GP<DataPool> &pool,
             GP<DataPool> &initial, GP<DjVmDir> &directory)
{
  const GP<DjVmDoc> doc=document.get_djvm_doc();
  if (target)
    DataPool::load_file(*target);
  const GP<ByteStream> output=target ? ByteStream::create(*target, "wb")
                                     : ByteStream::create();
  doc->write(output);
  if (target)
    {
      output->flush();
      pool=DataPool::create(*target);
    }
  else
    {
      output->seek(0, SEEK_SET);
      pool=DataPool::create(output);
    }
  initial=pool;
  directory=doc->get_djvm_dir();
}

static void
compress_document(DjVuDocument &document, const GP<DjVmDir> &directory, EditorFiles &files,
                  const GURL &target, bool bundled,
                  void (*codec)(GP<ByteStream> &, const GURL &, bool))
{
  const GP<DjVmDoc> doc=document.get_djvm_doc();
  GP<ByteStream> input=ByteStream::create();
  doc->write(input);
  input->flush();
  input->seek(0, SEEK_SET);
  codec(input, target, !(const DjVmDir *)directory ||
        directory->get_files_num()==1 || bundled);
  // Old pools are valid until the replacement document has been written.
  files.empty();
}

// Only after a successful write can we discard custom pools. Active files
// stay in the cache and follow the new URL or the new document format.
static void
refresh_saved_files(EditorFiles &files, const GURL &target, bool moved, bool bundled)
{
  for (GPosition pos=files; pos;)
    {
      const GP<DjVuDocEditor::File> entry=files[pos];
      entry->pool=0;
      if (!entry->file)
        {
          GPosition old=pos;
          ++pos;
          files.del(old);
        }
      else
        {
          if (moved)
            {
              if (bundled)
                entry->file->move(target);
              else
                entry->file->move(target.base());
            }
          ++pos;
        }
    }
}

static bool
can_overwrite_as_bundle(int type, int pages)
{
  return type==DjVuDocument::BUNDLED || type==DjVuDocument::OLD_BUNDLED ||
         type==DjVuDocument::SINGLE_PAGE ||
         (type==DjVuDocument::OLD_INDEXED && pages==1);
}

static bool
can_save_standalone(DjVmDir &dir, const GP<DjVmNav> &nav)
{
  if (dir.get_files_num()!=1 || nav)
    return false;
  const GP<DjVmDir::File> file=dir.page_to_file(0);
  return file->get_title()==file->get_load_name();
}

// Save pages first so dependent files are remapped before writing the
// remaining components. Only the index has to replace the document pool.
template<class SaveFile>
static void
store_indirect(DjVmDir &dir, const GP<DjVmNav> &nav, const GURL &url,
               GP<DataPool> &pool, GP<DataPool> &initial, SaveFile save)
{
  GPList<DjVmDir::File> files=dir.resolve_duplicates(false);
  const GURL base=url.base();
  const int count=dir.get_pages_num();
  GMap<GUTF8String, GUTF8String> map;
  for (int page=0; page<count; ++page)
    {
      const GUTF8String id=dir.page_to_file(page)->get_load_name();
      save(id, base, map);
    }
  for (GPosition pos=files; pos; ++pos)
    save(files[pos]->get_load_name(), base, map);
  for (GPosition pos=files; pos; ++pos)
    {
      files[pos]->offset=0;
      files[pos]->size=0;
    }
  DataPool::load_file(url);
  const GP<ByteStream> stream=ByteStream::create(url, "wb");
  const GP<IFFByteStream> iff=IFFByteStream::create(stream);
  write_indirect_index(*iff, dir, nav);
  pool=DataPool::create(url);
  initial=pool;
}

void
DjVuDocEditor::save_as(const GURL &where, bool bundled)
{
   DEBUG_MSG("DjVuDocEditor::save_as(): where='" << where << "'\n");
   DEBUG_MAKE_INDENT(3);

      // First see if we need to generate (or just reshuffle) thumbnails...
      // If we have an icon for every page, we will just call
      // file_thumbnails(), which will update DjVmDir and will create
      // the actual bundles with thumbnails (very fast)
      // Otherwise we will remove the thumbnails completely because
      // we really don't want to deal with documents, which have only
      // some of their pages thumbnailed.
   if (get_thumbnails_num()==get_pages_num())
   {
     file_thumbnails();
   }else
   { 
     remove_thumbnails();
   }

   GURL save_doc_url;

   if (where.is_empty())
   {
         // Assume, that we just want to 'save'. Check, that it's possible
         // and proceed.
      if (bundled != can_overwrite_as_bundle(orig_doc_type, orig_doc_pages))
         G_THROW( ERR_MSG("DjVuDocEditor.cant_save2") );
      save_doc_url=doc_url;
   } else
   {
      save_doc_url=where;
   }

   int save_doc_type=bundled ? BUNDLED : INDIRECT;

   clean_files_map();

   GCriticalSectionLock lock(&files_lock);

      // First consider saving in SINGLE_FILE format (one file)
   if(needs_compression())
   {
     DEBUG_MSG("Compressing on output\n");
     remove_thumbnails();
     if(! djvu_compress_codec)
     {
       G_THROW( ERR_MSG("DjVuDocEditor.no_codec") );
     }
     compress_document(*this, djvm_dir, files_map, save_doc_url, bundled, djvu_compress_codec);
     doc_url=GURL();
   }else
   {
     if (can_save_standalone(*djvm_dir, djvm_nav))
     {
       // Here 'bundled' has no effect: we will save it as one page.
       DEBUG_MSG("saving one file...\n");
       write_standalone_page(*this, djvm_dir, files_map, save_doc_url);
       store_bundle(*this, 0, doc_pool, init_data_pool, djvm_dir);
     } else if (save_doc_type==INDIRECT)
     {
       DEBUG_MSG("Saving in INDIRECT format to '" << save_doc_url << "'\n");
       bool save_only_modified=!(save_doc_url!=doc_url || save_doc_type!=orig_doc_type);
       store_indirect(*djvm_dir, djvm_nav, save_doc_url, doc_pool, init_data_pool,
         [this, save_only_modified](const GUTF8String &id, const GURL &base,
                                   GMap<GUTF8String, GUTF8String> &map)
         {
           save_file(id, base, save_only_modified, map);
         });
     } else if (save_doc_type==BUNDLED || save_doc_type==OLD_BUNDLED)
     {
        DEBUG_MSG("Saving in BUNDLED format to '" << save_doc_url << "'\n");

        store_bundle(*this, &save_doc_url, doc_pool, init_data_pool, djvm_dir);
     } else
     {
       G_THROW( ERR_MSG("DjVuDocEditor.cant_save") );
     }

     const bool moved=doc_url!=save_doc_url || orig_doc_type!=save_doc_type;
     refresh_saved_files(files_map, save_doc_url, moved, bundled);
   }
   orig_doc_type=save_doc_type;
   properties.type=save_doc_type;

   if (doc_url!=save_doc_url)
   {
     // Also update document's URL (we moved, didn't we?)
     doc_url=save_doc_url;
     init_url=save_doc_url;
   }
}

GP<DjVuDocEditor> 
DjVuDocEditor::create_wait(void)
{
  DjVuDocEditor *doc=new DjVuDocEditor();
  const GP<DjVuDocEditor> retval(doc);
  doc->init();
  return retval;
}

GP<DjVuDocEditor> 
DjVuDocEditor::create_wait(const GURL &url)
{
  DjVuDocEditor *doc=new DjVuDocEditor();
  const GP<DjVuDocEditor> retval(doc);
  doc->init(url);
  return retval;
}

bool
DjVuDocEditor::inherits(const GUTF8String &class_name) const
{
   return (class_name == "DjVuDocEditor")||DjVuDocument::inherits(class_name);
}

int
DjVuDocEditor::get_orig_doc_type(void) const
{
   return orig_doc_type;
}

bool
DjVuDocEditor::can_be_saved(void) const
{
   return !(needs_rename()||needs_compression()||orig_doc_type==UNKNOWN_TYPE ||
	    orig_doc_type==OLD_INDEXED);
}

int
DjVuDocEditor::get_save_doc_type(void) const
{
   if (orig_doc_type==SINGLE_PAGE)
      if (djvm_dir->get_files_num()==1)
        return SINGLE_PAGE;
      else
        return BUNDLED;
   else if (orig_doc_type==INDIRECT)
     return INDIRECT;
   else if (orig_doc_type==OLD_BUNDLED || orig_doc_type==BUNDLED)
     return BUNDLED;
   else
     return UNKNOWN_TYPE;
}

GURL
DjVuDocEditor::get_doc_url(void) const
{
   return doc_url.is_empty() ? init_url : doc_url;
}



#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

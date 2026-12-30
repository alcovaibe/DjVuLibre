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

// Save the file to disk, remapping INCL chunks while saving.
static void
save_file(
  IFFByteStream &iff_in, IFFByteStream &iff_out, const DjVmDir &dir,
  GMap<GUTF8String,GUTF8String> &incl)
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
              const GUTF8String incl_name=incl_file->get_save_name();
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

void
DjVmDoc::insert_file(const GP<DjVmDir::File> & f,
		     GP<DataPool> data_pool, int pos)
{
   DEBUG_MSG("DjVmDoc::insert_file(): inserting file '" << f->get_load_name() <<
	     "' at pos " << pos << "\n");
   DEBUG_MAKE_INDENT(3);

   if (!f)
     G_THROW( ERR_MSG("DjVmDoc.no_zero_file") );
   if (data.contains(f->get_load_name()))
     G_THROW( ERR_MSG("DjVmDoc.no_duplicate") );

   char buffer[4];
   if (data_pool->get_data(buffer, 0, 4)==4 && !memcmp(buffer, octets, 4))
   {
      data_pool=DataPool::create(data_pool, 4, -1);
   } 
   data[f->get_load_name()]=data_pool;
   dir->insert_file(f, pos);
}

void
DjVmDoc::insert_file(
  ByteStream &data, DjVmDir::File::FILE_TYPE file_type,
  const GUTF8String &name, const GUTF8String &id, const GUTF8String &title,
  int pos)
{
   const GP<DjVmDir::File> file(
     DjVmDir::File::create(name, id, title, file_type));
   const GP<DataPool> pool(DataPool::create());
      // Cannot connect to a bytestream.
      // Must copy data into the datapool.
   int nbytes;
   char buffer[1024];
   while ((nbytes = data.read(buffer, sizeof(buffer))))
      pool->add_data(buffer, nbytes);
   pool->set_eof();
      // Call low level insert
   insert_file(file, pool, pos);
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

void
DjVmDoc::delete_file(const GUTF8String &id)
{
   DEBUG_MSG("DjVmDoc::delete_file(): deleting file '" << id << "'\n");
   DEBUG_MAKE_INDENT(3);
   
   if (!data.contains(id))
      G_THROW(GUTF8String( ERR_MSG("DjVmDoc.cant_delete") "\t") + id);
   
   data.del(id);
   dir->delete_file(id);
}

void 
DjVmDoc::set_djvm_nav(GP<DjVmNav> n)
{
  if (n && ! n->isValidBookmark())
    G_THROW("Invalid bookmark data");
  nav = n;
}

GP<DataPool>
DjVmDoc::get_data(const GUTF8String &id) const
{
  GPosition pos;
  if (!data.contains(id, pos))
    G_THROW(GUTF8String( ERR_MSG("DjVmDoc.cant_find") "\t") + id);
  const GP<DataPool> pool(data[pos]);
   // First check that the file is in IFF format
  G_TRY
  {
    const GP<ByteStream> str_in(pool->get_stream());
    const GP<IFFByteStream> giff_in=IFFByteStream::create(str_in);
    IFFByteStream &iff_in=*giff_in;
    GUTF8String chkid;
    int size=iff_in.get_chunk(chkid);
    if (size<0 || size>0x7fffffff)
      G_THROW( ERR_MSG("DjVmDoc.not_IFF") "\t" + id);
  }
  G_CATCH_ALL 
  {
    G_THROW( ERR_MSG("DjVmDoc.not_IFF") "\t" + id);
  }
  G_ENDCATCH;
  return pool;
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

void
DjVmDoc::write(const GP<ByteStream> &gstr,
               const GMap<GUTF8String,void *> &reserved)
{
  DEBUG_MSG("DjVmDoc::write(): Storing document into the byte stream.\n");
  DEBUG_MAKE_INDENT(3);

  GPList<DjVmDir::File> files_list=dir->resolve_duplicates(true);
  const bool do_rename=has_reserved_name(files_list, reserved);
  if (do_rename)
    rename_reserved_files(*dir, files_list, reserved);

  DEBUG_MSG("pass 2: create dummy DIRM chunk and calculate offsets...\n");
  prepare_directory(files_list, data, *dir, true, do_rename);
  position_components(files_list, bundle_header_size(*dir, nav, do_rename));

  DEBUG_MSG("pass 3: store the file contents.\n");

  GP<IFFByteStream> giff=IFFByteStream::create(gstr);
  IFFByteStream &iff=*giff;
  begin_document(iff, *dir, nav, do_rename);

  for(GPosition pos=files_list;pos;++pos)
  {
    GP<DjVmDir::File> & file=files_list[pos];

    const GP<DataPool> pool=get_data(file->get_load_name());
    const GP<ByteStream> str_in(pool->get_stream());
    if ((iff.tell() & 1)!=0)
    {
      iff.get_bytestream()->write8(0);
    }
    iff.copy(*str_in);
  }

  iff.close_chunk();
  iff.flush();

  DEBUG_MSG("done storing DjVm file.\n");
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

void
DjVmDoc::read(const GP<DataPool> &pool)
{
  DEBUG_MSG("DjVmDoc::read(): reading the BUNDLED doc contents from the pool\n");
  DEBUG_MAKE_INDENT(3);
  const GP<ByteStream> str(pool->get_stream());
  GP<IFFByteStream> iff = IFFByteStream::create(str);
  read_component_directory(*iff, *dir, ERR_MSG("DjVmDoc.no_form_djvm"));
  load_components(*dir, data, pool, 0);
}

void
DjVmDoc::read(ByteStream & str_in)
{
   DEBUG_MSG("DjVmDoc::read(): reading the BUNDLED doc contents from the stream\n");
   DEBUG_MAKE_INDENT(3);

   GP<DataPool> pool=DataPool::create();
   char buffer[1024];
   int length;
   while((length=str_in.read(buffer, 1024)))
      pool->add_data(buffer, length);
   pool->set_eof();

   read(pool);
}

void
DjVmDoc::read(const GURL &url)
{
   DEBUG_MSG("DjVmDoc::read(): reading the doc contents from the HDD\n");
   DEBUG_MAKE_INDENT(3);

   GP<DataPool> pool=DataPool::create(url);
   const GP<ByteStream> str(pool->get_stream());
   GP<IFFByteStream> iff = IFFByteStream::create(str);
   read_component_directory(*iff, *dir, ERR_MSG("DjVmDoc.no_form_djvm2"));
   if (dir->is_bundled())
     read(pool);
   else
     {
       const GURL base = url.base();
       load_components(*dir, data, pool, &base);
     }
}

void
DjVmDoc::write_index(const GP<ByteStream> &str)
{
   DEBUG_MSG("DjVmDoc::write_index(): Storing DjVm index file\n");
   DEBUG_MAKE_INDENT(3);

   prepare_directory(dir->get_files_list(), data, *dir, false, false);
   GP<IFFByteStream> iff = IFFByteStream::create(str);
   begin_document(*iff, *dir, nav, false);
   iff->close_chunk();
   iff->flush();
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

GUTF8String
DjVmDoc::save_file(const GURL &codebase, const DjVmDir::File &file,
  GMap<GUTF8String,GUTF8String> &incl, const GP<DataPool> &pool) const
{
  const GUTF8String save_name(DjVmDir::File::safe_component(file.get_save_name()));
  const GURL url = component_output_url(codebase, save_name);
  const GP<ByteStream> str_in(pool->get_stream());
  const GP<ByteStream> str_out(ByteStream::create(url, "wb"));
  ::save_file( *IFFByteStream::create(str_in),
      *IFFByteStream::create(str_out), *dir, incl);
  return save_name;
}

void
DjVmDoc::save_file(
  const GURL &codebase, const DjVmDir::File &file,
  GMap<GUTF8String,GUTF8String> *incl) const
{
  const GUTF8String load_name=file.get_load_name();
  if(!incl || !incl->contains(load_name))
  {
    GMap<GUTF8String,GUTF8String> new_incl;
    const GUTF8String save_name(
      save_file(codebase,file,new_incl,get_data(load_name)));

    if(incl)
    {
      (*incl)[load_name]=save_name;
      for(GPosition pos=new_incl;pos;++pos)
      {
        save_file(codebase,file,incl);
      }
    }
  }
}

void
DjVmDoc::expand(const GURL &codebase, const GUTF8String &idx_name)
{
   DEBUG_MSG("DjVmDoc::expand(): Expanding into '" << codebase << "'\n");
   DEBUG_MAKE_INDENT(3);

   // Confine save names to the output directory: the names are
   // attacker-controlled in a crafted document and are used to
   // create files on disk (and are written back into the index).
   // Done before resolving duplicates so that uniqueness is
   // computed on the names that will actually be used.
   dir->confine_save_names();

   // Resolve any name conflicts
   // Find the list of all files.
   GPList<DjVmDir::File> files_list=dir->resolve_duplicates(false);

      // store each file
   for(GPosition pos=files_list;pos;++pos)
   {
     save_file(codebase,*files_list[pos]);
   }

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

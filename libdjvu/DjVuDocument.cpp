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

#include "DjVuDocument.h"
#include "DjVmDoc.h"
#include "DjVmDir0.h"
#include "DjVmNav.h"
#include "DjVuNavDir.h"
#include "DjVuImage.h"
#include "DjVuFileCache.h"
#include "IFFByteStream.h"
#include "GOS.h"
#include "DataPool.h"
#include "DjVuThumbnail.h"

#include "debug.h"


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif


static const char octets[4]={0x41,0x54,0x26,0x54};
const float	DjVuDocument::thumb_gamma=(float)2.20;

void (* DjVuDocument::djvu_import_codec)(
  GP<DataPool> &pool, const GURL &url, bool &needs_compression,
  bool &needs_rename )=0;

void (* DjVuDocument::djvu_compress_codec)(
  GP<ByteStream> &doc,const GURL &where,bool bundled)=0;

void
DjVuDocument::set_import_codec(
  void (*codec)(
    GP<DataPool> &pool, const GURL &url, bool &needs_compression, bool &needs_rename ))
{
  djvu_import_codec=codec;
}

void
DjVuDocument::set_compress_codec(
  void (* codec)(
    GP<ByteStream> &doc,const GURL &where,bool bundled))
{
  djvu_compress_codec=codec;
}

DjVuDocument::DjVuDocument(void)
  : recover_errors(ABORT), verbose_eof(false), init_started(false)
{
  services.cache = 0;
  properties.type = UNKNOWN_TYPE;
  properties.needs_compression = false;
  properties.can_compress = false;
  properties.needs_rename = false;
  properties.has_url_names = false;
}

GP<DjVuDocument>
DjVuDocument::create(
  GP<DataPool> pool, GP<DjVuPort> xport, DjVuFileCache * const xcache)
{
  DjVuDocument *doc=new DjVuDocument;
  GP<DjVuDocument> retval=doc;
  doc->init_data_pool=pool;
  doc->start_init(GURL(),xport,xcache);
  return retval;
}

GP<DjVuDocument>
DjVuDocument::create(
  const GP<ByteStream> &bs, GP<DjVuPort> xport, DjVuFileCache * const xcache)
{
  return create(DataPool::create(bs),xport,xcache);
}

GP<DjVuDocument>
DjVuDocument::create_wait(
  const GURL &url, GP<DjVuPort> xport, DjVuFileCache * const xcache)
{
  GP<DjVuDocument> retval=create(url,xport,xcache);
  retval->wait_for_complete_init();
  return retval;
}

// Install both routes before requesting any data. A caller-supplied port
// remains alive for the duration of start_init, including error callbacks.
static DjVuPortcaster *
connect_document(DjVuDocument *document, GP<DjVuPort> &port,
                 GP<DjVuSimplePort> &fallback)
{
  DjVuPortcaster *caster=DjVuPort::get_portcaster();
  if (!port)
    port=fallback=new DjVuSimplePort();
  caster->add_route(document, port);
  caster->add_route(document, document);
  return caster;
}

// Transfer a reference to the worker before it can start. On launch
// failure, keep the document alive until both sets of waiters can wake.
template<class Worker>
static void
launch_initialization(Worker &worker, DjVuDocument *document, void (*run)(void *),
                      GSafeFlags &state, GSafeFlags &flags)
{
  state=DjVuDocument::STARTED;
  worker.life_saver=document;
  if (worker.thread.create(run, document) != 0)
    {
      GP<DjVuDocument> keep_alive=document;
      worker.life_saver=0;
      flags|=DjVuDocument::DOC_INIT_FAILED;
      state|=DjVuDocument::FINISHED;
      G_THROW("DjVuDocument: cannot create initialization thread");
    }
}

void
DjVuDocument::start_init(
  const GURL & url, GP<DjVuPort> xport, DjVuFileCache * xcache)
{
   DEBUG_MSG("DjVuDocument::start_init(): initializing class...\n");
   DEBUG_MAKE_INDENT(3);
   if (init_started)
      G_THROW( ERR_MSG("DjVuDocument.2nd_init") );
   if (!get_count())
      G_THROW( ERR_MSG("DjVuDocument.not_secure") );
   if(url.is_empty())
   {
     if (!init_data_pool)
       G_THROW( ERR_MSG("DjVuDocument.empty_url") );
     if(init_url.is_empty())
     {
       init_url=invent_url("document.djvu");
     }
   }else
   {
     init_url=url;
   }
   
      // Initialize
   services.cache=xcache;
   properties.type=UNKNOWN_TYPE;
   DataPool::close_all();
   DjVuPortcaster *pcaster=connect_document(this, xport, services.simple_port);

   if(!url.is_empty())
   {
     init_data_pool=pcaster->request_data(this, init_url);
     if(init_data_pool)
     {
       if(!init_url.is_empty() && init_url.is_local_file_url() && djvu_import_codec)
       {
         djvu_import_codec(init_data_pool,init_url,properties.needs_compression,properties.needs_rename);
       }
       if(properties.needs_rename)
         properties.can_compress=true;
     }
     if (!init_data_pool) 
     {
       G_THROW( ERR_MSG("DjVuDocument.fail_URL") "\t"+init_url.get_string());
     }
   }
      // Now we say it is ready
   init_started=true;

   launch_initialization(worker, this, static_init_thread, init_thread_flags, flags);
}

// A file can keep itself alive until its decoding thread exits.
static void
stop_routed_files(const GUTF8String &prefix)
{
   GPList<DjVuPort> ports=DjVuPort::get_portcaster()->prefix_to_ports(prefix);
   for(GPosition pos=ports;pos;++pos)
   {
     GP<DjVuPort> port=ports[pos];
     if (port->inherits("DjVuFile"))
     {
       DjVuFile * file=(DjVuFile *) (DjVuPort *) port;
       file->stop_decode(false);
       file->stop(false);	// Disable any access to data
     }
   }
   // Keep the routed ports alive until their data pools have been closed.
   DataPool::close_all();
}

namespace {
enum class StopPending { DataOnly, CancelDecode, WaitForDecode };

template<class Queue>
void
stop_pending_files(Queue &queue, StopPending mode)
{
  for (;;)
    {
      GP<DjVuDocument::UnnamedFile> entry;
      {
        GCriticalSectionLock lock(&queue.files_lock);
        GPosition pos=queue.files;
        if (!pos)
          return;
        entry=queue.files[pos];
        queue.files.del(pos);
      }
      // Never wait for the decoder or run callbacks under the queue lock.
      // An in-progress creator stops its own file if this entry is gone.
      if (entry->file)
        {
          if (mode!=StopPending::DataOnly)
            entry->file->stop_decode(mode==StopPending::WaitForDecode);
          entry->file->stop(false);
        }
    }
}
}

DjVuDocument::~DjVuDocument(void)
{
      // No more messages, please. We're being destroyed.
   get_portcaster()->del_port(this);

      // We want to stop any DjVuFile which has been created by us
      // and is still being decoded. We have to stop them manually because
      // they keep the "life saver" in the decoding thread and won't stop
      // when we clear the last reference to them
   stop_pending_files(pending, StopPending::CancelDecode);
   stop_routed_files(get_int_prefix());
}

void
DjVuDocument::stop_init(void)
{
   DEBUG_MSG("DjVuDocument::stop_init(): making sure that the init thread dies.\n");
   DEBUG_MAKE_INDENT(3);

   GMonitorLock lock(&init_thread_flags);
   while((init_thread_flags & STARTED) &&
	 !(init_thread_flags & FINISHED))
   {
      if (init_data_pool) init_data_pool->stop(true);	// blocking operation

      if (ndir_file) ndir_file->stop(false);

      stop_pending_files(pending, StopPending::DataOnly);
      init_thread_flags.wait(50);
   }
}

void
DjVuDocument::check() const
{
  if (!init_started)
    G_THROW( ERR_MSG("DjVuDocument.not_init") );
}

void
DjVuDocument::static_init_thread(void * cl_data)
{
  DjVuDocument * th=(DjVuDocument *) cl_data;
  GP<DjVuDocument> life_saver=th;
  th->worker.life_saver=0;
  G_TRY {
    th->init_thread();
  } G_CATCH(exc) {
    G_TRY {
      int changed = DjVuDocument::DOC_INIT_FAILED;
      th->flags |= changed;
      get_portcaster()->notify_doc_flags_changed(th, changed, 0);
    } G_CATCH_ALL {
    } G_ENDCATCH;
    G_TRY {
      th->check_unnamed_files();
      if (!exc.cmp_cause(ByteStream::EndOfFile) && th->verbose_eof)
        get_portcaster()->notify_error(th, ERR_MSG("DjVuDocument.init_eof"));
      else if (!exc.cmp_cause(DataPool::Stop))
        get_portcaster()->notify_status(th, ERR_MSG("DjVuDocument.stopped"));
      else
        get_portcaster()->notify_error(th, exc.get_cause());
    } G_CATCH_ALL {
    } G_ENDCATCH;
    th->init_thread_flags |= FINISHED;
  } G_ENDCATCH;
}

// DIR0 lists both pages and includes. The first page form identifies
// the entry to use before its navigation directory has been decoded.
static GUTF8String
first_legacy_page(IFFByteStream &iff, DjVmDir0 &directory)
{
  GUTF8String id;
  int first=0;
  while (!first)
    {
      int offset;
      if (!iff.get_chunk(id, &offset))
        G_THROW( ERR_MSG("DjVuDocument.no_page") );
      if (id=="FORM:DJVU" || id=="FORM:PM44" || id=="FORM:BM44")
        {
          DEBUG_MSG("Got 1st page offset=" << offset << "\n");
          first=offset;
        }
      iff.close_chunk();
    }
  for (int i=0; i<directory.get_files_num(); ++i)
    {
      GP<DjVmDir0::FileRec> file=directory.get_file(i);
      if (file->offset==first)
        return file->name;
    }
  return GUTF8String();
}

// Keep the IFF cursor open between initialization notifications. A modern
// directory is usable before NAVM arrives, and the format of a legacy bundle
// is known before its DIR0 has finished loading.
namespace {
struct DocumentHeader
{
  GP<ByteStream> stream;
  GP<IFFByteStream> iff;
  GUTF8String chunk;
};
}

static DjVuDocument::DOC_TYPE
read_document_header(DocumentHeader &header, DataPool &pool, GP<DjVmDir> &directory)
{
  header.stream=pool.get_stream();
  header.iff=IFFByteStream::create(header.stream);
  IFFByteStream &iff=*header.iff;
  int size=iff.get_chunk(header.chunk);
  if (!size)
    G_THROW( ByteStream::EndOfFile );
  if (size<0)
    G_THROW( ERR_MSG("DjVuDocument.no_file") );
  if (size<8)
    G_THROW( ERR_MSG("DjVuDocument.not_DjVu") );
  if (header.chunk!="FORM:DJVM")
    return DjVuDocument::SINGLE_PAGE;

  iff.get_chunk(header.chunk);
  if (header.chunk=="DIR0")
    return DjVuDocument::OLD_BUNDLED;
  if (header.chunk!="DIRM")
    G_THROW( ERR_MSG("DjVuDocument.bad_format") );
  directory=DjVmDir::create();
  directory->decode(iff.get_bytestream());
  iff.close_chunk();
  return directory->is_bundled() ? DjVuDocument::BUNDLED : DjVuDocument::INDIRECT;
}

static void
read_document_outline(DocumentHeader &header, GP<DjVmNav> &outline)
{
  IFFByteStream &iff=*header.iff;
  if (iff.get_chunk(header.chunk) && header.chunk=="NAVM")
    {
      outline=DjVmNav::create();
      outline->decode(iff.get_bytestream());
      iff.close_chunk();
    }
}

static void
read_legacy_directory(DocumentHeader &header, GP<DjVmDir0> &directory,
                      GUTF8String &first_page_name)
{
  IFFByteStream &iff=*header.iff;
  directory=DjVmDir0::create();
  directory->decode(*iff.get_bytestream());
  iff.close_chunk();
  first_page_name=first_legacy_page(iff, *directory);
  if (!first_page_name.length())
    G_THROW( ERR_MSG("DjVuDocument.no_page") );
}

// A legacy bundle resolves names under the bundle itself. A stand-alone
// page uses the directory that contains it.
static GP<DjVuNavDir>
single_page_directory(const GURL &url, bool bundled, const GUTF8String &first_page)
{
  GP<DjVuNavDir> nav=DjVuNavDir::create(GURL::UTF8("directory", bundled ? url : url.base()));
  nav->insert_page(-1, bundled ? first_page : url.fname());
  return nav;
}

// A type notification may itself request a page. Publish each directory
// only after installing the data required to resolve those requests.
template<class Legacy, class Publish>
static void
read_document_directories(DataPool &pool, int &type, GP<DjVmDir> &directory,
                          GP<DjVmNav> &outline, Legacy &legacy, Publish publish)
{
  DocumentHeader header;
  type=read_document_header(header, pool, directory);
  if (type==DjVuDocument::BUNDLED || type==DjVuDocument::INDIRECT)
    {
      publish(DjVuDocument::DOC_TYPE_KNOWN | DjVuDocument::DOC_DIR_KNOWN);
      read_document_outline(header, outline);
      return;
    }
  publish(DjVuDocument::DOC_TYPE_KNOWN);
  if (type==DjVuDocument::OLD_BUNDLED)
    {
      read_legacy_directory(header, legacy.directory, legacy.first_page_name);
      publish(DjVuDocument::DOC_DIR_KNOWN);
    }
}

void
DjVuDocument::init_thread(void)
{
   DEBUG_MSG("DjVuDocument::init_thread(): guessing what we're dealing with\n");
   DEBUG_MAKE_INDENT(3);

   DjVuPortcaster *pcaster=get_portcaster();
   const auto publish=[this,pcaster](int changed) {
     flags|=changed;
     pcaster->notify_doc_flags_changed(this, changed, 0);
     check_unnamed_files();
   };
   read_document_directories(*init_data_pool, properties.type, djvm_dir,
                             djvm_nav, legacy, publish);

   if (properties.type==OLD_BUNDLED || properties.type==SINGLE_PAGE)
     {
       DEBUG_MSG("Searching for NDIR chunks...\n");
       ndir_file=get_djvu_file(-1);
       if (ndir_file) legacy.navigation=ndir_file->decode_ndir();
       ndir_file=0;	// Otherwise ~DjVuDocument() will stop (=kill) it
       if (!legacy.navigation)
         legacy.navigation=single_page_directory(init_url, properties.type==OLD_BUNDLED,
                                                 legacy.first_page_name);
       else if (properties.type==SINGLE_PAGE)
         properties.type=OLD_INDEXED;
       publish(DOC_NDIR_KNOWN);
     }

   publish(DOC_INIT_OK);
   init_thread_flags|=FINISHED;
   DEBUG_MSG("DOCUMENT IS FULLY INITIALIZED now: doc_type='" <<
	     (properties.type==BUNDLED ? "BUNDLED" :
	      properties.type==OLD_BUNDLED ? "OLD_BUNDLED" :
	      properties.type==INDIRECT ? "INDIRECT" :
	      properties.type==OLD_INDEXED ? "OLD_INDEXED" :
	      properties.type==SINGLE_PAGE ? "SINGLE_PAGE" :
	      "UNKNOWN") << "'\n");
}

bool
DjVuDocument::wait_for_complete_init(void)
{
  flags.enter();
  while(!(flags & DOC_INIT_FAILED) &&
        !(flags & DOC_INIT_OK)) flags.wait();
  flags.leave();
  init_thread_flags.enter();
  while (!(init_thread_flags & FINISHED))
    init_thread_flags.wait();
  init_thread_flags.leave();
  return (flags & (DOC_INIT_OK | DOC_INIT_FAILED))!=0;
}

int
DjVuDocument::wait_get_pages_num(void) const
{
  GSafeFlags &f=const_cast<GSafeFlags &>(flags);
  f.enter();
  while(!(f & DOC_TYPE_KNOWN) &&
        !(f & DOC_INIT_FAILED) &&
        !(f & DOC_INIT_OK)) f.wait();
  f.leave();
  return get_pages_num();
}

GUTF8String
DjVuDocument::get_int_prefix(void) const
{
      // These NAMEs are used to enable DjVuFile sharing inside the same
      // DjVuDocument using DjVuPortcaster. Since URLs are unique to the
      // document, other DjVuDocuments cannot retrieve files until they're
      // assigned some permanent name. After '?' there should be the real
      // file's URL. Please note, that output of this function is used only
      // as name for DjVuPortcaster. Not as a URL.
   GUTF8String retval;
   return retval.format("document_%p%d?", this, hash(init_url));
}

void
DjVuDocument::set_file_aliases(const DjVuFile * file)
{
   DEBUG_MSG("DjVuDocument::set_file_aliases(): setting global aliases for file '"
	     << file->get_url() << "'\n");
   DEBUG_MAKE_INDENT(3);

   DjVuPortcaster * pcaster=DjVuPort::get_portcaster();
   
   GMonitorLock lock(&((DjVuFile *) file)->get_safe_flags());
   pcaster->clear_aliases(file);
   if (file->is_decode_ok() && services.cache)
   {
	 // If file is successfully decoded and caching is enabled,
	 // assign a global alias to this file, so that any other
	 // DjVuDocument will be able to use it.
      
      pcaster->add_alias(file, file->get_url().get_string());
      if (flags & (DOC_NDIR_KNOWN | DOC_DIR_KNOWN))
      {
	 int page_num=url_to_page(file->get_url());
	 if (page_num>=0)
	 {
	    if (page_num==0) pcaster->add_alias(file, init_url.get_string()+"#-1");
	    pcaster->add_alias(file, init_url.get_string()+"#"+GUTF8String(page_num));
	 }
      }
	 // The following line MUST stay here. For OLD_INDEXED documents
	 // a page may finish decoding before DIR or NDIR becomes known
	 // (multithreading, remember), so the code above would not execute
      pcaster->add_alias(file, file->get_url().get_string()+"#-1");
   } else pcaster->add_alias(file, get_int_prefix()+file->get_url());
}

// Only the initialization worker resolves entries. The retained entry
// keeps its file and pool alive even if stop_init cancels the request.
static void
connect_pending_file(DjVuPortcaster &caster, DjVuDocument::UnnamedFile &pending,
                     const GURL &url)
{
  if (pending.data_pool)
    {
      GP<DataPool> pool=caster.request_data(pending.file, url);
      if (!pool)
        G_THROW( ERR_MSG("DjVuDocument.fail_URL") "\t"+url.get_string());
      pending.data_pool->connect(pool);
    }
  pending.file->set_name(url.fname());
  pending.file->move(url.base());
}

namespace {
using PendingFile = DjVuDocument::UnnamedFile;

GPosition
pending_position(const GPList<PendingFile> &files, const GP<PendingFile> &entry)
{
  GPosition pos=files;
  while (pos && files[pos]!=entry)
    ++pos;
  return pos;
}

template<class Queue>
bool
remove_pending_file(Queue &queue, const GP<PendingFile> &entry)
{
  GCriticalSectionLock lock(&queue.files_lock);
  GPosition pos=pending_position(queue.files, entry);
  if (!pos)
    return false;
  queue.files.del(pos);
  return true;
}

template<class Queue, class CreateEntry>
GP<DjVuFile>
request_pending_file(Queue &queue, const GURL &url, DjVuDocument *owner,
                     DjVuPort::ErrorRecoveryAction recovery, bool verbose,
                     CreateEntry create_entry)
{
  // Both lookup overloads already hold the flags monitor. Keep the queue
  // lock local to publication: DjVuFile::init calls request_data itself.
  GP<PendingFile> entry;
  {
    GCriticalSectionLock lock(&queue.files_lock);
    for (GPosition pos=queue.files; pos; ++pos)
      if (queue.files[pos]->url==url)
        return queue.files[pos]->file;
    entry=create_entry();
    entry->data_pool=DataPool::create();
    queue.files.append(entry);
  }

  GP<DjVuFile> file;
  G_TRY
    {
      file=DjVuFile::create(url, owner, recovery, verbose);
    }
  G_CATCH_ALL
    {
      remove_pending_file(queue, entry);
      G_RETHROW;
    }
  G_ENDCATCH;
  {
    GCriticalSectionLock lock(&queue.files_lock);
    if (pending_position(queue.files, entry))
      {
        entry->file=file;
        return file;
      }
  }
  file->stop(false);
  return file;
}

GURL
pending_url(DjVuDocument &doc, PendingFile &entry)
{
  const bool by_id=entry.id_type==PendingFile::ID;
  const GURL url=by_id ? doc.id_to_url(entry.id) : doc.page_to_url(entry.page_num);
  if (url.is_empty() && doc.is_init_complete())
    {
      if (entry.data_pool)
        entry.data_pool->set_eof();
      GUTF8String msg;
      if (by_id)
        msg=ERR_MSG("DjVuDocument.miss_page_name") "\t"+entry.id;
      else
        msg=ERR_MSG("DjVuDocument.miss_page_num") "\t"+GUTF8String(entry.page_num);
      G_THROW(msg);
    }
  return url;
}

template<class Queue, class SetAliases>
void
resolve_pending_files(Queue &queue, DjVuDocument &doc, SetAliases set_aliases)
{
  // Registration locks flags before files_lock. URL lookup also consults
  // flags, so take a snapshot and release files_lock first. Keep records
  // visible to stop_init until the connection and aliases are complete.
  GPList<PendingFile> ready;
  {
    GCriticalSectionLock lock(&queue.files_lock);
    for (GPosition pos=queue.files; pos; ++pos)
      if (queue.files[pos]->file)
        ready.append(queue.files[pos]);
  }
  DjVuPortcaster *caster=DjVuPort::get_portcaster();
  for (GPosition pos=ready; pos; ++pos)
    {
      GP<PendingFile> entry=ready[pos];
      GURL url;
      G_TRY
        {
          url=pending_url(doc, *entry);
        }
      G_CATCH(exc)
        {
          if (remove_pending_file(queue, entry))
            {
              caster->notify_error(&doc, exc.get_cause());
              if (entry->data_pool)
                entry->data_pool->stop();
            }
          continue;
        }
      G_ENDCATCH;
      if (url.is_empty())
        continue;
      {
        GCriticalSectionLock lock(&queue.files_lock);
        if (!pending_position(queue.files, entry))
          continue;
      }

      DEBUG_MSG("Fixing file: '" << entry->url << "'=>'" << url << "'\n");
      G_TRY
        {
          connect_pending_file(*caster, *entry, url);
          set_aliases(entry->file);
        }
      G_CATCH(exc)
        {
          caster->notify_error(&doc, exc.get_cause());
        }
      G_ENDCATCH;
      remove_pending_file(queue, entry);
    }
}
}

void
DjVuDocument::check_unnamed_files(void)
{
  DEBUG_MSG("DjVuDocument::check_unnamed_files(): Seeing if we can fix some...\n");
  DEBUG_MAKE_INDENT(3);
  if (flags & DOC_INIT_FAILED)
    stop_pending_files(pending, StopPending::WaitForDecode);
  else if (flags & DOC_TYPE_KNOWN)
    {
      const auto aliases=[this](const DjVuFile *file) { set_file_aliases(file); };
      resolve_pending_files(pending, *this, aliases);
    }
}

int
DjVuDocument::get_pages_num(void) const
{
  check();
  if (flags & DOC_TYPE_KNOWN)
    {
      if (properties.type==BUNDLED || properties.type==INDIRECT)
	return djvm_dir->get_pages_num();
      else if (flags & DOC_NDIR_KNOWN)
	return legacy.navigation->get_pages_num();
    }
  return 1;
}

// Only bundled files use a synthetic URL rooted at the document itself.
// Indirect names must pass through safe_component before joining the base.
static GURL
component_url(const GUTF8String &name, const GURL &base, bool bundled)
{
  if (bundled)
    return GURL::UTF8(name, base);
  return GURL::UTF8(DjVmDir::File::safe_component(name), base.base());
}

static GURL
directory_url(DjVmDir &directory, int page, const GURL &base, bool bundled)
{
  const GP<DjVmDir::File> file=directory.page_to_file(page<0 ? 0 : page);
  if (!file)
    G_THROW( ERR_MSG("DjVuDocument.big_num") );
  return component_url(file->get_load_name(), base, bundled);
}

static int
directory_page(DjVmDir &directory, const GURL &url, const GURL &base)
{
  if (url.base()!=base)
    return -1;
  const GP<DjVmDir::File> file=directory.id_to_file(url.fname());
  return file ? file->get_page_num() : -1;
}

GURL
DjVuDocument::page_to_url(int page_num) const
{
   check();
   DEBUG_MSG("DjVuDocument::page_to_url(): page_num=" << page_num << "\n");
   DEBUG_MAKE_INDENT(3);
   
   GURL url;
   if (flags & DOC_TYPE_KNOWN)
      switch(properties.type)
      {
	 case SINGLE_PAGE:
         {
           if (page_num<1) 
             url=init_url;
           else
             G_THROW( ERR_MSG("DjVuDocument.big_num") );
           break;
         }
	 case OLD_INDEXED:
	 {
	    if (page_num<0) 
              url=init_url;
	    else if (flags & DOC_NDIR_KNOWN) 
              url=legacy.navigation->page_to_url(page_num);
	    break;
	 }
	 case OLD_BUNDLED:
	 {
	    if (page_num<0) 
              page_num=0;
	    if (page_num==0 && (flags & DOC_DIR_KNOWN))
              url=component_url(legacy.first_page_name, init_url, true);
	    else if (flags & DOC_NDIR_KNOWN)
              url=legacy.navigation->page_to_url(page_num);
	    break;
	 }
         case BUNDLED:
         case INDIRECT:
            if (flags & DOC_DIR_KNOWN)
              url=directory_url(*djvm_dir, page_num, init_url, properties.type==BUNDLED);
            break;
	 default:
	    G_THROW( ERR_MSG("DjVuDocument.unk_type") );
      }
   return url;
}

int
DjVuDocument::url_to_page(const GURL & url) const
{
   check();
   DEBUG_MSG("DjVuDocument::url_to_page(): url='" << url << "'\n");
   DEBUG_MAKE_INDENT(3);

   int page_num=-1;
   if (flags & DOC_TYPE_KNOWN)
      switch(properties.type)
      {
	 case SINGLE_PAGE:
	 case OLD_BUNDLED:
	 case OLD_INDEXED:
	 {
	    if (flags & DOC_NDIR_KNOWN) page_num=legacy.navigation->url_to_page(url);
	    break;
	 }
         case BUNDLED:
         case INDIRECT:
            if (flags & DOC_DIR_KNOWN)
              page_num=directory_page(*djvm_dir, url,
                                      properties.type==BUNDLED ? init_url : init_url.base());
            break;
	 default:
	    G_THROW( ERR_MSG("DjVuDocument.unk_type") );
      }
   return page_num;
}

// New directories accept an ID, a name or a title, in that order.
static GURL
directory_url(DjVmDir &directory, const GUTF8String &id,
              const GURL &base, bool bundled)
{
  GP<DjVmDir::File> file=directory.id_to_file(id);
  if (!file)
    file=directory.name_to_file(id);
  if (!file)
    file=directory.title_to_file(id);
  if (!file)
    return GURL();
  return component_url(file->get_load_name(), base, bundled);
}

static GURL
legacy_url(DjVmDir0 &directory, const GUTF8String &id, const GURL &base)
{
  if (directory.get_file(id))
    return GURL::UTF8(id, base);
  return GURL();
}

GURL
DjVuDocument::id_to_url(const GUTF8String & id) const
{
   check();
   DEBUG_MSG("DjVuDocument::id_to_url(): translating ID='" << id << "' to URL\n");
   DEBUG_MAKE_INDENT(3);

   if (flags & DOC_TYPE_KNOWN)
      switch(properties.type)
      {
         case BUNDLED:
         case INDIRECT:
            if (flags & DOC_DIR_KNOWN)
              return directory_url(*djvm_dir, id, init_url, properties.type==BUNDLED);
            break;
         case OLD_BUNDLED:
            if (flags & DOC_DIR_KNOWN)
              return legacy_url(*legacy.directory, id, init_url);
            break;
	 case OLD_INDEXED:
	 case SINGLE_PAGE:
	    {
	       GURL url=component_url(id, init_url, false);
	       if (url.fname() == "-")
	          G_THROW("Illegal include chunk (corrupted file?)");
	       return url;
	    }
	    break;
      }
   return GURL();
}

GURL
DjVuDocument::id_to_url(const DjVuPort * source, const GUTF8String &id)
{
   return id_to_url(id);
}

GP<DjVuFile>
DjVuDocument::url_to_file(const GURL & url, bool dont_create) const
      // This function is private and is called from two places:
      // id_to_file() and get_djvu_file() ONLY when the structure is known
{
   check();
   DEBUG_MSG("DjVuDocument::url_to_file(): url='" << url << "'\n");
   DEBUG_MAKE_INDENT(3);

      // Try DjVuPortcaster to find existing files.
   DjVuPortcaster * pcaster=DjVuPort::get_portcaster();
   GP<DjVuPort> port;

   if (services.cache)
   {
	 // First - fully decoded files
      port=pcaster->alias_to_port(url.get_string());
      if (port && port->inherits("DjVuFile"))
      {
	 DEBUG_MSG("found fully decoded file using DjVuPortcaster\n");
	 return (DjVuFile *) (DjVuPort *) port;
      }
   }

      // Second - internal files
   port=pcaster->alias_to_port(get_int_prefix()+url);
   if (port && port->inherits("DjVuFile"))
   {
      DEBUG_MSG("found internal file using DjVuPortcaster\n");
      return (DjVuFile *) (DjVuPort *) port;
   }

   GP<DjVuFile> file;
   
   if (!dont_create)
   {
      DEBUG_MSG("creating a new file\n");
      file=DjVuFile::create(url,const_cast<DjVuDocument *>(this),recover_errors,verbose_eof);
      const_cast<DjVuDocument *>(this)->set_file_aliases(file);
   }

   return file;
}

GP<DjVuFile>
DjVuDocument::get_djvu_file(int page_num, bool dont_create) const
{
   check();
   DEBUG_MSG("DjVuDocument::get_djvu_file(): request for page " << page_num << "\n");
   DEBUG_MAKE_INDENT(3);

   DjVuPortcaster * pcaster=DjVuPort::get_portcaster();
   
   GURL url;
   {
	 // I'm locking the flags because depending on what page_to_url()
	 // returns me, I'll be creating DjVuFile in different ways.
	 // And I don't want the situation to change between the moment I call
	 // id_to_url() and I actually create DjVuFile
      GMonitorLock lock(&(const_cast<DjVuDocument *>(this)->flags));
      url=page_to_url(page_num);
      if (url.is_empty())
      {
	    // If init is complete and url is empty, we know for sure, that
	    // smth is wrong with the page_num. So we can return ZERO.
	    // Otherwise we create a temporary file and wait for init to finish
	 if (is_init_complete()) return 0;
	 
	 DEBUG_MSG("Structure is not known => check <doc_url>#<page_num> alias...\n");
	 GP<DjVuPort> port;
	 if (services.cache)
	    port=pcaster->alias_to_port(init_url.get_string()+"#"+GUTF8String(page_num));
	 if (!port || !port->inherits("DjVuFile"))
	 {
	    DEBUG_MSG("failed => invent dummy URL and proceed\n");
	 
	       // Invent some dummy temporary URL. I don't care what it will
	       // be. I'll remember the page_num and will generate the correct URL
	       // after I learn what the document is
            GUTF8String name("page");
            name+=GUTF8String(page_num);
            name+=".djvu";
            url=invent_url(name);

            DjVuDocument *owner=const_cast<DjVuDocument *>(this);
            return request_pending_file(owner->pending, url, owner, recover_errors, verbose_eof,
              [&] { return new UnnamedFile(UnnamedFile::PAGE_NUM, 0, page_num, url, 0); });
	 } else url=((DjVuFile *) (DjVuPort *) port)->get_url();
      }
   }
   
   GP<DjVuFile> file=url_to_file(url, dont_create);
   if (file) 
     pcaster->add_route(file, const_cast<DjVuDocument *>(this));
   return file;
}

GURL
DjVuDocument::invent_url(const GUTF8String &name) const
{
   GUTF8String buffer;
   buffer.format("djvufileurl://%p/%s", this, (const char *)name);
   return GURL(buffer);
}

GP<DjVuFile>
DjVuDocument::get_djvu_file(const GUTF8String& id, bool dont_create)
{
  check();
  DEBUG_MSG("DjVuDocument::get_djvu_file(): ID='" << id << "'\n");
  DEBUG_MAKE_INDENT(3);
  if (!id.length())
    return get_djvu_file(-1);

// Integers are not supported, only ID's  
//  if (id.is_int())
//     return get_djvu_file(id.toInt(),dont_create);
  
  GURL url;
  // I'm locking the flags because depending on what id_to_url()
  // returns me, I'll be creating DjVuFile in different ways.
  // And I don't want the situation to change between the moment I call
  // id_to_url() and I actually create DjVuFile
  {
    GMonitorLock lock(&flags);
    url=id_to_url(id);
    if(url.is_empty() && !id.is_int())
    {
      // If init is complete, we know for sure, that there is no such
      // file with ID 'id' in the document. Otherwise we have to
      // create a temporary file and wait for the init to finish
      if (is_init_complete())
        return 0;
      // Invent some dummy temporary URL. I don't care what it will
      // be. I'll remember the ID and will generate the correct URL
      // after I learn what the document is
      url=invent_url(id);
      DEBUG_MSG("Invented url='" << url << "'\n");

      return request_pending_file(pending, url, this, recover_errors, verbose_eof,
        [&] { return new UnnamedFile(UnnamedFile::ID, id, 0, url, 0); });
    }
  }
     
  return get_djvu_file(url,dont_create);
}

GP<DjVuFile>
DjVuDocument::get_djvu_file(const GURL& url, bool dont_create)
{
   check();
   DEBUG_MSG("DjVuDocument::get_djvu_file(): URL='" << url << "'\n");
   DEBUG_MAKE_INDENT(3);

   if (url.is_empty())
     return 0;

   const GP<DjVuFile> file(url_to_file(url, dont_create));

   if (file)
     get_portcaster()->add_route(file, this);

   return file;
}

static GP<DjVuImage>
decode_page(const GP<DjVuFile> &file, bool sync, DjVuPort *port)
{
  if (!file)
    return 0;
  const GP<DjVuImage> image=DjVuImage::create(file);
  if (port)
    DjVuPort::get_portcaster()->add_route(image, port);
  file->resume_decode();
  if (image && sync)
    image->wait_for_complete_decode();
  return image;
}

GP<DjVuImage>
DjVuDocument::get_page(int page_num, bool sync, DjVuPort * port) const
{
   check();
   DEBUG_MSG("DjVuDocument::get_page(): request for page " << page_num << "\n");
   DEBUG_MAKE_INDENT(3);

   return decode_page(get_djvu_file(page_num), sync, port);
}

GP<DjVuImage>
DjVuDocument::get_page(const GUTF8String &id, bool sync, DjVuPort * port)
{
   check();
   DEBUG_MSG("DjVuDocument::get_page(): ID='" << id << "'\n");
   DEBUG_MAKE_INDENT(3);

   return decode_page(get_djvu_file(id), sync, port);
}

static void
extract_thumbnail(const GP<ByteStream> &stream, int index, DataPool &destination)
{
  const GP<IFFByteStream> iff=IFFByteStream::create(stream);
  GUTF8String id;
  if (!iff->get_chunk(id) || id!="FORM:THUM")
    G_THROW( ERR_MSG("DjVuDocument.bad_thumb") );
  for (int i=0; i<index; ++i)
    {
      if (!iff->get_chunk(id))
        G_THROW( ERR_MSG("DjVuDocument.bad_thumb") );
      iff->close_chunk();
    }
  if (!iff->get_chunk(id) || id!="TH44")
    G_THROW( ERR_MSG("DjVuDocument.bad_thumb") );
  char buffer[1024];
  int length;
  while ((length=iff->read(buffer, sizeof(buffer))))
    destination.add_data(buffer, length);
  destination.set_eof();
}

// Called with the page's flags locked. An unavailable dimension uses
// the original 160-pixel fallback for on-demand previews.
static void
render_thumbnail(const GP<DjVuFile> &file, double gamma, DataPool &destination)
{
  const GP<DjVuImage> image=DjVuImage::create(file);
  image->wait_for_complete_decode();
  const int width=image->get_width();
  const int height=image->get_height();
  const int rows=(height ? height : 160)*160/(width ? width : 160);
  const GP<ByteStream> encoded=encode_thumbnail(*image, 160, rows, gamma);
  TArray<char> data=encoded->get_data();
  destination.add_data((const char *)data, data.size());
  destination.set_eof();
}

namespace {
using Thumbnail = DjVuDocument::ThumbReq;

// Both operations run under thumbnails_lock. Recheck at insertion because
// another caller can request the same page while we locate its source.
GP<Thumbnail> pending_thumbnail(GPList<Thumbnail> &requests, int page,
                                const GP<Thumbnail> *candidate = nullptr)
{
  for (GPosition pos = requests; pos; ++pos)
    {
      const auto &request = requests[pos];
      if (request->page_num == page)
        return request;
    }
  if (!candidate)
    return nullptr;
  requests.append(*candidate);
  return *candidate;
}

template<class Cache>
bool read_stored_thumbnail(DjVuDocument &document, Thumbnail &request, Cache cache)
{
  G_TRY
    {
      if (!request.thumb_file->is_data_present())
        return false;
      extract_thumbnail(request.thumb_file->get_init_data_pool()->get_stream(),
                        request.thumb_chunk, *request.data_pool);
      cache(request.thumb_file);
      request.thumb_file = nullptr;
      request.image_file = nullptr;
    }
  G_CATCH(ex)
    {
      GUTF8String message = ERR_MSG("DjVuDocument.cant_extract") "\n";
      message += ex.get_cause();
      document.get_portcaster()->notify_error(&document, message);
      request.thumb_file = nullptr;
      request.image_file = document.get_djvu_file(request.page_num);
      request.data_pool->set_eof();
    }
  G_ENDCATCH;
  return true;
}

bool decode_thumbnail(DjVuDocument &document, Thumbnail &request, double gamma)
{
  G_TRY
    {
      // A completed request releases its image before leaving this
      // block. Keep the owner of the flags alive until the unlock.
      const GP<DjVuFile> file = request.image_file;
      GMonitorLock lock(&file->get_safe_flags());
      if (file->is_decoding())
        return false;
      const bool ready = file->is_decode_ok();
      if (ready)
        render_thumbnail(file, gamma, *request.data_pool);
      else if (!file->is_decode_failed())
        {
          file->start_decode();
          return false;
        }
      request.thumb_file = nullptr;
      request.image_file = nullptr;
      if (!ready)
        request.data_pool->set_eof();
    }
  G_CATCH(ex)
    {
      GUTF8String message = "Failed to decode thumbnails:\n";
      message += ex.get_cause();
      document.get_portcaster()->notify_error(&document, message);
      request.image_file = nullptr;
      request.thumb_file = nullptr;
      request.data_pool->set_eof();
    }
  G_ENDCATCH;
  return true;
}

template<class Cache>
void process_thumbnails(DjVuDocument &document, GPList<Thumbnail> &requests,
                        double gamma, Cache cache)
{
  for (GPosition pos = requests; pos;)
    {
      // Keep the request alive across notifications and unlinking.
      const GP<Thumbnail> request = requests[pos];
      bool remove = request->thumb_file && read_stored_thumbnail(document, *request, cache);
      // The stored path can also select an image after an extraction error.
      if (request->image_file && decode_thumbnail(document, *request, gamma))
        remove = true;
      GPosition current = pos;
      ++pos;
      if (remove)
        requests.del(current);
    }
}
}

void
DjVuDocument::process_threqs(void)
{
  GCriticalSectionLock lock(&pending.thumbnails_lock);
  process_thumbnails(*this, pending.thumbnails, thumb_gamma,
                     [this](const GP<DjVuFile> &file) { add_to_cache(file); });
}

GP<DjVuDocument::ThumbReq>
DjVuDocument::add_thumb_req(const GP<ThumbReq> &thumb_req)
{
  GCriticalSectionLock lock(&pending.thumbnails_lock);
  return pending_thumbnail(pending.thumbnails, thumb_req->page_num, &thumb_req);
}

// Modern directories include shared components as well as pages. Legacy
// documents expose page file names only. Preserve directory order in both.
static GList<GUTF8String>
component_ids(const DjVuDocument &document, const GP<DjVmDir> &directory)
{
  GList<GUTF8String> ids;
  if (directory)
    {
      const GPList<DjVmDir::File> files=directory->get_files_list();
      for (GPosition pos=files; pos; ++pos)
        ids.append(files[pos]->get_load_name());
    }
  else
    {
      const int count=document.get_pages_num();
      for (int page=0; page<count; ++page)
        ids.append(document.page_to_url(page).fname());
    }
  return ids;
}

static void
reserve_ids(const GList<GUTF8String> &ids, GMap<GUTF8String,void *> &reserved)
{
  for (GPosition pos=ids; pos; ++pos)
    reserved[ids[pos]]=0;
}

GList<GUTF8String>
DjVuDocument::get_id_list(void)
{
  if (!is_init_complete())
    return GList<GUTF8String>();
  return component_ids(*this, djvm_dir);
}

void
DjVuDocument::map_ids(GMap<GUTF8String,void *> &map)
{
  // Resolve the complete list before mutating the caller's map.
  reserve_ids(get_id_list(), map);
}

// A THUM component covers the pages that follow it. Dictionaries and
// other non-page records do not consume a TH44 slot.
static bool
thumbnail_location(DjVmDir &directory, int page, GUTF8String &name, int &index)
{
  const GPList<DjVmDir::File> files=directory.get_files_list();
  GP<DjVmDir::File> thumbnails;
  int first=0, current=-1;
  for (GPosition pos=files; pos; ++pos)
    {
      const GP<DjVmDir::File> file=files[pos];
      if (file->is_thumbnails())
        {
          thumbnails=file;
          first=current+1;
        }
      else if (file->is_page())
        ++current;
      if (current==page)
        break;
    }
  if (!thumbnails)
    return false;
  name=thumbnails->get_load_name();
  index=page-first;
  return true;
}

GP<DataPool>
DjVuDocument::get_thumbnail(int page_num, bool dont_decode)
{
   DEBUG_MSG("DjVuDocument::get_thumbnail(): page_num=" << page_num << "\n");
   DEBUG_MAKE_INDENT(3);

   if (!is_init_complete()) return 0;
   
   {
      GCriticalSectionLock lock(&pending.thumbnails_lock);
      const GP<ThumbReq> existing = pending_thumbnail(pending.thumbnails, page_num);
      if (existing)
        return existing->data_pool;
   }

      // No pending request for this page... Create one
   GP<ThumbReq> thumb_req=new ThumbReq(page_num, DataPool::create());
   
      // First try to find predecoded thumbnail
   if (get_doc_type()==INDIRECT || get_doc_type()==BUNDLED)
   {
      GUTF8String name;
      if (thumbnail_location(*djvm_dir, page_num, name, thumb_req->thumb_chunk))
      {
         thumb_req->thumb_file=get_djvu_file(name);
         thumb_req=add_thumb_req(thumb_req);
         process_threqs();
         return thumb_req->data_pool;
      }
   }

      // Apparently we're out of luck and need to decode the requested
      // page (unless it's already done and if it's allowed) and render
      // it into the thumbnail. If dont_decode is true, do not attempt
      // to create this file (because this will result in a request for data)
   GP<DjVuFile> file=get_djvu_file(page_num, dont_decode);
   if (file)
   {
      thumb_req->image_file=file;

	 // I'm locking the flags here to make sure, that DjVuFile will not
	 // change its state in between of the checks.
      GSafeFlags & file_flags=file->get_safe_flags();
      {
	 GMonitorLock lock(&file_flags);
	 if (thumb_req->image_file->is_decode_ok() || !dont_decode)
	 {
	       // Just add it to the list and call process_threqs(). It
	       // will start decoding if necessary
	    thumb_req=add_thumb_req(thumb_req);
	    process_threqs();
	 } else
	 {
	       // Nothing can be done return ZERO
	    thumb_req=0;
	 }
      }
   } else thumb_req=0;
   
   if (thumb_req) return thumb_req->data_pool;
   else return 0;
}

void
DjVuDocument::add_to_cache(const GP<DjVuFile> & f)
{
   if (services.cache)
     services.cache->add_file(f);
}

void
DjVuDocument::notify_file_flags_changed(const DjVuFile * source,
					long set_mask, long clr_mask)
{
      // Don't check here if the document is initialized or not.
      // This function may be called when it's not.
      // check();
   if (set_mask & DjVuFile::DECODE_OK)
   {
      set_file_aliases(source);
      if (services.cache) add_to_cache((DjVuFile *) source);
      if(!properties.needs_compression)
      {
        if(source->needs_compression())
        {
          properties.can_compress=true;
          properties.needs_compression=true;
        }else if(source->can_compress())
        {
          properties.can_compress=true;
        }
      }
   }
   process_threqs();
}

GP<DjVuFile>
DjVuDocument::id_to_file(const DjVuPort * source, const GUTF8String &id)
{
   return (DjVuFile *) get_djvu_file(id);
}

// The two directory formats use different records for the same byte range.
static GP<DataPool>
component_data(DjVmDir0 &directory, const GUTF8String &name, const GP<DataPool> &pool)
{
  const GP<DjVmDir0::FileRec> file=directory.get_file(name);
  if (!file)
    G_THROW( ERR_MSG("DjVuDocument.file_outside") "\t"+name);
  return DataPool::create(pool, file->offset, file->size);
}

static GP<DataPool>
component_data(DjVmDir &directory, const GUTF8String &name, const GP<DataPool> &pool)
{
  const GP<DjVmDir::File> file=directory.id_to_file(name);
  if (!file)
    G_THROW( ERR_MSG("DjVuDocument.file_outside") "\t"+name);
  return DataPool::create(pool, file->offset, file->size);
}

static void
check_indirect_component(const DjVmDir &directory, const GURL &url)
{
  if (!directory.id_to_file(url.fname()))
    G_THROW( ERR_MSG("DjVuDocument.URL_outside2") "\t"+url.get_string());
}

// A temporary URL belongs to an unresolved file. Keep its pool on the
// pending record until the initialization thread can connect it.
static GP<DataPool>
pending_file_pool(GPList<DjVuDocument::UnnamedFile> &files, const GURL &url)
{
  for (GPosition pos=files; pos; ++pos)
    {
      GP<DjVuDocument::UnnamedFile> file=files[pos];
      if (file->url==url)
        return file->data_pool;
    }
  return 0;
}

GP<DataPool>
DjVuDocument::request_data(const DjVuPort * source, const GURL & url)
{
   DEBUG_MSG("DjVuDocument::request_data(): seeing if we can do it\n");
   DEBUG_MAKE_INDENT(3);

   if (url==init_url)
     return init_data_pool;

   check();	// Don't put it before 'init_data_pool'

   {
      GCriticalSectionLock lock(&pending.files_lock);
      GP<DataPool> pool=pending_file_pool(pending.files, url);
      if (pool)
        return pool;
   }

   GP<DataPool> data_pool;
   if (flags & DOC_TYPE_KNOWN)
      switch(properties.type)
      {
         case OLD_BUNDLED:
         case BUNDLED:
            if (flags & DOC_DIR_KNOWN)
              {
                if (url.base()!=init_url)
                  G_THROW( ERR_MSG("DjVuDocument.URL_outside") "\t"+url.get_string());
                if (properties.type==OLD_BUNDLED)
                  data_pool=component_data(*legacy.directory, url.fname(), init_data_pool);
                else
                  data_pool=component_data(*djvm_dir, url.fname(), init_data_pool);
              }
            break;
         case SINGLE_PAGE:
         case OLD_INDEXED:
         case INDIRECT:
            if ((flags & DOC_DIR_KNOWN) && properties.type==INDIRECT)
              check_indirect_component(*djvm_dir, url);
            if (url.is_local_file_url())
              data_pool=DataPool::create(url);
            break;
      }
   return data_pool;
}


static void
add_file_to_djvm(const GP<DjVuFile> & file, bool page,
		 DjVmDoc & doc, GMap<GURL, void *> & map)
      // This function is used only for obsolete formats.
      // For new formats there is no need to process files recursively.
      // All information is already available from the DJVM chunk
{
   GURL url=file->get_url();

   if (!map.contains(url))
   {
      map[url]=0;

      if (file->get_chunks_number()>0 && !file->contains_chunk("NDIR"))
      {
	    // Get the data and unlink any file containing NDIR chunk.
	    // Yes. We're lazy. We don't check if those files contain
	    // anything else.
	 GPosition pos;
	 GPList<DjVuFile> files_list=file->get_included_files(false);
	 GP<DataPool> data=file->get_djvu_data(false);
	 for(pos=files_list;pos;++pos)
	 {
	    GP<DjVuFile> f=files_list[pos];
	    if (f->contains_chunk("NDIR"))
	       data=DjVuFile::unlink_file(data, f->get_url().fname());
	 }
	 
	    // Finally add it to the document
	 GUTF8String name=file->get_url().fname();
	 GP<DjVmDir::File> file_rec=DjVmDir::File::create(
           name, name, name,
           page ? DjVmDir::File::PAGE : DjVmDir::File::INCLUDE );
	 doc.insert_file(file_rec, data, -1);

	    // And repeat for all included files
	 for(pos=files_list;pos;++pos)
	    add_file_to_djvm(files_list[pos], false, doc, map);
      }
   }
}

static void
add_file_to_djvm(const GP<DjVuFile> & file, bool page,
		 DjVmDoc & doc, GMap<GURL, void *> & map, 
                 bool &needs_compression_flag, bool &can_compress_flag )
{
  if(!needs_compression_flag)
  {
    if(file->needs_compression())
    {
      can_compress_flag=true;
      needs_compression_flag=true;
    }else if(file->can_compress())
    {
      can_compress_flag=true;
    }
  }
  add_file_to_djvm(file,page,doc,map);
}

static void
local_get_url_names(DjVuFile * f,const GMap<GURL, void *> & map,GMap<GURL,void *> &tmpmap)
{
   GURL url=f->get_url();
   if (!map.contains(url) && !tmpmap.contains(url))
   {
      tmpmap[url]=0;
      f->process_incl_chunks();
      GPList<DjVuFile> files_list=f->get_included_files(false);
      for(GPosition pos=files_list;pos;++pos)
         local_get_url_names(files_list[pos], map, tmpmap);
   }
}

static void
local_get_url_names(DjVuFile * f, GMap<GURL, void *> & map)
{
   GMap<GURL,void *> tmpmap;
   local_get_url_names(f,map,tmpmap);
   for(GPosition pos=tmpmap;pos;++pos)
     map[tmpmap.key(pos)]=0;
}

static void
collect_directory_urls(const DjVuDocument &document, DjVmDir &directory,
                       GMap<GURL, void *> &urls)
{
  const GPList<DjVmDir::File> files=directory.get_files_list();
  for (GPosition pos=files; pos; ++pos)
    urls[document.id_to_url(files[pos]->get_load_name())]=0;
}

static void
append_local_urls(const GMap<GURL, void *> &urls, GList<GURL> &names)
{
  for (GPosition pos=urls; pos; ++pos)
    if (urls.key(pos).is_local_file_url())
      names.append(urls.key(pos));
}

static void
report_page_error(DjVuDocument &document, const GException &error,
                  const char *message, int page)
{
  DjVuPort::get_portcaster()->notify_error(&document, error.get_cause());
  const GUTF8String detail=message+GUTF8String(page+1);
  DjVuPort::get_portcaster()->notify_error(&document, detail);
}

// Build the complete set before filtering local names. For old documents
// only merge a page's temporary set after all its includes were visited.
static void
collect_document_urls(DjVuDocument &document, GList<GURL> &names)
{
  GMap<GURL, void *> urls;
  const int type=document.get_doc_type();
  if (type==DjVuDocument::BUNDLED || type==DjVuDocument::INDIRECT)
    collect_directory_urls(document, *document.get_djvm_dir(), urls);
  else
    {
      const int pages=document.get_pages_num();
      for (int page=0; page<pages; ++page)
        {
          G_TRY
          {
            local_get_url_names(document.get_djvu_file(page), urls);
          }
          G_CATCH(ex)
          {
            report_page_error(document, ex, ERR_MSG("DjVuDocument.exclude_page") "\t", page);
          }
          G_ENDCATCH;
        }
    }
  append_local_urls(urls, names);
}

GList<GURL>
DjVuDocument::get_url_names(void)
{
  check();
  GCriticalSectionLock lock(&properties.url_names_lock);
  if (!properties.has_url_names)
    {
      collect_document_urls(*this, properties.url_names);
      properties.has_url_names=true;
    }
  return properties.url_names;
}

// Saving needs the editor's virtual URL lookup, without installing new
// routes as get_djvu_file(url) would. Pass that protected operation from
// the document and keep the directory and legacy traversal independent.
typedef GP<DjVuFile> (DjVuDocument::*DocumentFileLookup)(const GURL &, bool) const;

static void
copy_directory_files(DjVuDocument &source, DocumentFileLookup lookup,
                     const DjVmDir &directory, DjVmDoc &output)
{
  const GPList<DjVmDir::File> files=directory.get_files_list();
  for (GPosition pos=files; pos; ++pos)
    {
      GP<DjVmDir::File> record=new DjVmDir::File(*files[pos]);
      const GURL url=source.id_to_url(record->get_load_name());
      GP<DjVuFile> file=(source.*lookup)(url, false);
      GP<DataPool> data=file->is_modified() ? file->get_djvu_data(false)
                                            : file->get_init_data_pool();
      output.insert_file(record, data);
    }
}

static void
copy_legacy_pages(DjVuDocument &source, DocumentFileLookup lookup,
                  DjVmDoc &output, bool abort_on_error,
                  bool &needs_compression, bool &can_compress)
{
  GMap<GURL, void *> included;
  if (source.get_doc_type()==DjVuDocument::SINGLE_PAGE)
    {
      add_file_to_djvm(source.get_djvu_file(0), true, output, included,
                       needs_compression, can_compress);
      return;
    }
  const GP<DjVuNavDir> navigation=source.get_nav_dir();
  for (int page=0; page<navigation->get_pages_num(); ++page)
    {
      G_TRY
      {
        GP<DjVuFile> file=(source.*lookup)(navigation->page_to_url(page), false);
        add_file_to_djvm(file, true, output, included, needs_compression, can_compress);
      }
      G_CATCH(ex)
      {
        if (abort_on_error)
          G_RETHROW;
        report_page_error(source, ex, ERR_MSG("DjVuDocument.skip_page") "\t", page);
      }
      G_ENDCATCH;
    }
}

GP<DjVmDoc>
DjVuDocument::get_djvm_doc()
      // This function may block for data
{
   check();
   DEBUG_MSG("DjVuDocument::get_djvm_doc(): creating the DjVmDoc\n");
   DEBUG_MAKE_INDENT(3);

   if (!is_init_complete())
     G_THROW( ERR_MSG("DjVuDocument.init_not_done") );

   GP<DjVmDoc> doc=DjVmDoc::create();

   if (properties.type==BUNDLED || properties.type==INDIRECT)
     {
       copy_directory_files(*this, &DjVuDocument::url_to_file, *djvm_dir, *doc);
       if (djvm_nav)
         doc->set_djvm_nav(djvm_nav);
     }
   else if (properties.type!=UNKNOWN_TYPE)
     copy_legacy_pages(*this, &DjVuDocument::url_to_file, *doc, recover_errors==ABORT,
                       properties.needs_compression, properties.can_compress);
   else
     G_THROW("Unrecognized document type (corrupted file)");
   return doc;
}

void
DjVuDocument::write( const GP<ByteStream> &gstr,
  const GMap<GUTF8String,void *> &reserved)
{
  DEBUG_MSG("DjVuDocument::write(): storing DjVmDoc into ByteStream\n");
  DEBUG_MAKE_INDENT(3);
  get_djvm_doc()->write(gstr,reserved); 
}

// Only drop the directory when the single page has no separate title.
// Resolve the name against the output directory before copying its bytes.
static bool
write_single_page(DjVmDoc &doc, const GP<ByteStream> &output)
{
  const GP<DjVmDir> directory=doc.get_djvm_dir();
  if (directory->get_files_num()!=1)
    return false;
  const GP<DjVmDir::File> file=directory->page_to_file(0);
  if (file->get_title()!=file->get_load_name())
    return false;
  const GPList<DjVmDir::File> files=directory->resolve_duplicates(false);
  const GP<DataPool> pool=doc.get_data(files[files]->get_load_name());
  const GP<ByteStream> stream=pool->get_stream();
  output->writall(octets, 4);
  output->copy(*stream);
  return true;
}

void
DjVuDocument::write(const GP<ByteStream> &gstr, bool force_djvm)
{
  DEBUG_MSG("DjVuDocument::write(): storing DjVmDoc into ByteStream\n");
  DEBUG_MAKE_INDENT(3);
  GP<DjVmDoc> doc=get_djvm_doc();
  if (force_djvm || djvm_nav || !write_single_page(*doc, gstr))
    doc->write(gstr);
}

void
DjVuDocument::expand(const GURL &codebase, const GUTF8String &idx_name)
{
   DEBUG_MSG("DjVuDocument::expand(): codebase='" << codebase << "'\n");
   DEBUG_MAKE_INDENT(3);
   
   GP<DjVmDoc> doc=get_djvm_doc();
   doc->expand(codebase, idx_name);
}

void
DjVuDocument::save_as(const GURL &where, bool bundled)
{
   DEBUG_MSG("DjVuDocument::save_as(): where='" << where <<
	     "', bundled=" << bundled << "\n");
   DEBUG_MAKE_INDENT(3);
   
   if (needs_compression())
   { 
     if(!djvu_compress_codec)
     {
       G_THROW( ERR_MSG("DjVuDocument.comp_codec") );
     }
     GP<ByteStream> gmbs=ByteStream::create();
     write(gmbs);
     ByteStream &mbs=*gmbs;
     mbs.flush();
     mbs.seek(0,SEEK_SET);
     (*djvu_compress_codec)(gmbs,where,bundled);
   }else if (bundled)
   {
      DataPool::load_file(where);
      write(ByteStream::create(where, "wb"));
   } else 
   {
     expand(where.base(), where.fname());
   }
}

static const char prolog[]="<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE DjVuXML PUBLIC \"-//W3C//DTD DjVuXML 1.1//EN\" \"pubtext/DjVuXML-s.dtd\">\n<DjVuXML>\n<HEAD>";
static const char start_xml[]="</HEAD>\n<BODY>\n";
static const char end_xml[]="</BODY>\n</DjVuXML>\n";

// The text, annotation and metadata readers can already read their chunks
// directly, including annotations from INCL files. Read the geometry without
// populating file->info, which belongs to the image decoder and may be shared.
static GP<DjVuInfo>
xml_page_info(const GP<DjVuFile> &file)
{
  const long ready=DjVuFile::DATA_PRESENT | DjVuFile::ALL_DATA_PRESENT |
                   DjVuFile::INCL_FILES_CREATED;
  const long compression=DjVuFile::CAN_COMPRESS | DjVuFile::NEEDS_COMPRESSION;
  if (!file || (file->get_flags() & ~compression) != ready)
    return 0;

  // Keep the normal decoder's recovery policy for nonstandard pages.
  G_TRY
  {
    const GP<IFFByteStream> iff=IFFByteStream::create(file->get_init_data_pool()->get_stream());
    GUTF8String id;
    if (!iff->get_chunk(id) || id != "FORM:DJVU" ||
        !iff->get_chunk(id) || id != "INFO")
      return 0;
    GP<DjVuInfo> info=DjVuInfo::create();
    info->decode(*iff->get_bytestream());
    if (info->width<=0 || info->height<=0 ||
        info->version<=DJVUVERSION_TOO_OLD || info->version>=DJVUVERSION_TOO_NEW)
      return 0;
    iff->close_chunk();
    while (iff->get_chunk(id))
      {
        if (id=="INFO" || id=="SINF" || id=="CELX")
          return 0;
        iff->close_chunk();
      }
    return info;
  }
  G_CATCH(ex)
  {
    return 0;
  }
  G_ENDCATCH;
}

// Keep the metadata-only path and its decoder fallback together. The
// document supplies the private page writer without exposing it as API.
template<class PageWriter>
static void
write_xml_page(const DjVuDocument &document, int page, ByteStream &out,
               int flags, PageWriter write)
{
  const GP<DjVuFile> file=document.get_djvu_file(page);
  const GP<DjVuInfo> info=xml_page_info(file);
  if (info)
    {
      const GP<DjVuImage> image=DjVuImage::create(file);
      ((*image).*write)(out, document.get_init_url(), flags, info,
                       info->orientation, "image/x.djvu");
      return;
    }
  const GP<DjVuImage> image=document.get_page(page, true);
  if (!image)
    G_THROW( ERR_MSG("DjVuToText.decode_failed") );
  image->writeXML(out, document.get_init_url(), flags);
}

void
DjVuDocument::writeDjVuXML(const GP<ByteStream> &gstr_out,
                           int flags, int page) const
{
  ByteStream &out=*gstr_out;
  out.writestring(prolog+get_init_url().get_string().toEscaped()+start_xml);
  const int pages=wait_get_pages_num();
  if (page>=0)
    write_xml_page(*this, page, out, flags, &DjVuImage::writeXMLPage);
  else
    for (int i=0; i<pages; ++i)
      write_xml_page(*this, i, out, flags, &DjVuImage::writeXMLPage);
  out.writestring(GUTF8String(end_xml));
}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

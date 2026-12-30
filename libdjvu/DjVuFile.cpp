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

#include "DjVuFile.h"
#include "IFFByteStream.h"
#include "GOS.h"
#include "MMRDecoder.h"
#ifdef NEED_JPEG_DECODER
#include "JPEGDecoder.h"
#endif
#include "DjVuAnno.h"
#include "DjVuText.h"
#include "DataPool.h"
#include "JB2Image.h"
#include "IW44Image.h"
#include "DjVuNavDir.h"
#ifndef NEED_DECODER_ONLY
#include "BSByteStream.h"
#endif // NEED_DECODER_ONLY

#include "debug.h"


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif


#define STRINGIFY(x) STRINGIFY_(x)
#define STRINGIFY_(x) #x


#define REPORT_EOF(x) \
  {G_TRY{G_THROW( ByteStream::EndOfFile );}G_CATCH(ex){report_error(ex,(x));}G_ENDCATCH;}

static GP<GPixmap> (*djvu_decode_codec)(ByteStream &bs)=0;

#if HAVE_GCCTLS
// Nesting depth of INCL chunk processing in this thread
static __thread int incl_depth=0;
#endif

class ProgressByteStream : public ByteStream
{
public:
  ProgressByteStream(const GP<ByteStream> & xstr) : str(xstr),
    last_call_pos(0) {}
  ~ProgressByteStream() override {}

  size_t read(void *buffer, size_t size) override
  {
    int rc=0;
	   // G_TRY {} CATCH; block here is merely to avoid egcs internal error
    G_TRY {
      int cur_pos=str->tell();
      if (progress_cb && (last_call_pos/256!=cur_pos/256))
      {
        progress_cb(cur_pos, progress_cl_data);
        last_call_pos=cur_pos;
      }
      rc=str->read(buffer, size);
    } G_CATCH_ALL {
      G_RETHROW;
    } G_ENDCATCH;
    return rc;
  }
  size_t write(const void *buffer, size_t size) override
  {
    return str->write(buffer, size);
  }
  int seek(long offset, int whence = SEEK_SET, bool nothrow=false) override
  {
    return str->seek(offset, whence);
  }
  long tell(void ) const override { return str->tell(); }

  void		set_progress_cb(void (* xprogress_cb)(int, void *),
  void * xprogress_cl_data)
  {
    progress_cb=xprogress_cb;
    progress_cl_data=xprogress_cl_data;
  }
private:
  GP<ByteStream> str;
  void		* progress_cl_data;
  void		(* progress_cb)(int pos, void *);
  int		last_call_pos;
  
  // Cancel C++ default stuff
  ProgressByteStream & operator=(const ProgressByteStream &);
};


DjVuFile::DjVuFile()
  : file_size(0)
{
  state.recover_errors = ABORT;
  state.verbose_eof = false;
  state.chunks_number = -1;
  state.initialized = false;
  state.decoder.thread = 0;
}

void
DjVuFile::check() const
{
  if (!state.initialized)
    G_THROW( ERR_MSG("DjVuFile.not_init") );
}

GP<DjVuFile>
DjVuFile::create(
  const GP<ByteStream> & str, const ErrorRecoveryAction recover_errors,
  const bool verbose_eof )
{
  DjVuFile *file=new DjVuFile();
  GP<DjVuFile> retval=file;
  file->set_recover_errors(recover_errors);
  file->set_verbose_eof(verbose_eof);
  file->init(str);
  return retval;
}

void 
DjVuFile::init(const GP<ByteStream> & str)
{
  DEBUG_MSG("DjVuFile::DjVuFile(): ByteStream constructor\n");
  DEBUG_MAKE_INDENT(3);
  
  if (state.initialized)
    G_THROW( ERR_MSG("DjVuFile.2nd_init") );
  if (!get_count())
    G_THROW( ERR_MSG("DjVuFile.not_secured") );
  
  file_size=0;
  state.decoder.thread=0;
  
  // Read the data from the stream
  state.source.data_pool=DataPool::create(str);
  
  // Construct some dummy URL
  GUTF8String buffer;
  buffer.format("djvufile:/%p.djvu", this);
  DEBUG_MSG("DjVuFile::DjVuFile(): url is "<<(const char *)buffer<<"\n");
  state.source.url=GURL::UTF8(buffer);
  
  // Set it here because trigger will call other DjVuFile's functions
  state.initialized=true;
  
  // Add (basically - call) the trigger
  state.source.data_pool->add_trigger(-1, static_trigger_cb, this);
}

GP<DjVuFile>
DjVuFile::create(
  const GURL & xurl, GP<DjVuPort> port, 
  const ErrorRecoveryAction recover_errors, const bool verbose_eof ) 
{
  DjVuFile *file=new DjVuFile();
  GP<DjVuFile> retval=file;
  file->set_recover_errors(recover_errors);
  file->set_verbose_eof(verbose_eof);
  file->init(xurl,port);
  return retval;
}

// Set up the self-route before requesting data so termination notifications
// reach the file even when the caller supplied no port.
static void
install_file_routes(DjVuPortcaster &caster, DjVuFile *file, GP<DjVuPort> &port,
                    GP<DjVuPort> &fallback)
{
  caster.add_route(file, file);
  if (!port)
    port = fallback = new DjVuSimplePort();
  caster.add_route(file, port);
}

void
DjVuFile::init(const GURL & xurl, GP<DjVuPort> port) 
{
  DEBUG_MSG("DjVuFile::init(): url='" << xurl << "'\n");
  DEBUG_MAKE_INDENT(3);
  
  if (state.initialized)
    G_THROW( ERR_MSG("DjVuFile.2nd_init") );
  if (!get_count())
    G_THROW( ERR_MSG("DjVuFile.not_secured") );
  if (xurl.is_empty())
    G_THROW( ERR_MSG("DjVuFile.empty_URL") );
  
  state.source.url = xurl;
  DEBUG_MSG("DjVuFile::DjVuFile(): url is "<<(const char *)state.source.url<<"\n");
  file_size=0;
  state.decoder.thread=0;
  
  DjVuPortcaster * pcaster=get_portcaster();
  
  install_file_routes(*pcaster, this, port, state.events.simple_port);

  // Set it here because trigger will call other DjVuFile's functions
  state.initialized=true;
  
  if (!(state.source.data_pool=DataPool::create(pcaster->request_data(this, state.source.url))))
    G_THROW( ERR_MSG("DjVuFile.no_data") "\t"+state.source.url.get_string());
  state.source.data_pool->add_trigger(-1, static_trigger_cb, this);
}

DjVuFile::~DjVuFile(void)
{
  DEBUG_MSG("DjVuFile::~DjVuFile(): destroying...\n");
  DEBUG_MAKE_INDENT(3);
  
  // No more messages. They may result in adding this file to a cache
  // which will be very-very bad as we're being destroyed
  get_portcaster()->del_port(this);
  
  // Unregister the trigger (we don't want it to be called and attempt
  // to access the destroyed object)
  if (state.source.data_pool)
    state.source.data_pool->del_trigger(static_trigger_cb, this);
  
  // We don't have to wait for decoding to finish here. It's already
  // finished (we know it because there is a "life saver" in the
  // thread function)  -- but we need to delete it
  delete state.decoder.thread; state.decoder.thread=0;
}

void
DjVuFile::reset(void)
{
   state.flags.enter();
   info = 0; 
   anno = 0; 
   text = 0; 
   meta = 0; 
   bg44 = 0; 
   fgbc = 0;
   fgjb = 0; 
   fgjd = 0;
   fgpm = 0;
   dir  = 0; 
   description = ""; 
   mimetype = "";
   state.flags=(state.flags&(ALL_DATA_PRESENT|DECODE_STOPPED|DECODE_FAILED));
   state.flags.leave();
}

unsigned int
DjVuFile::get_memory_usage(void) const
{
   unsigned int size=sizeof(*this);
   if (info) size+=info->get_memory_usage();
   if (bg44) size+=bg44->get_memory_usage();
   if (fgjb) size+=fgjb->get_memory_usage();
   if (fgpm) size+=fgpm->get_memory_usage();
   if (fgbc) size+=fgbc->size()*sizeof(int);
   if (anno) size+=anno->size();
   if (meta) size+=meta->size();
   if (dir) size+=dir->get_memory_usage();
   return size;
}

GPList<DjVuFile>
DjVuFile::get_included_files(bool only_created)
{
  check();
  if (!only_created && !are_incl_files_created())
    process_incl_chunks();
  
  GCriticalSectionLock lock(&state.includes.lock);
  GPList<DjVuFile> list=state.includes.files;	// Get a copy when locked
  return list;
}

void
DjVuFile::wait_for_chunk(void)
// Will return after a chunk has been decoded
{
  check();
  DEBUG_MSG("DjVuFile::wait_for_chunk() called\n");
  DEBUG_MAKE_INDENT(3);
  state.events.chunk_mon.enter();
  state.events.chunk_mon.wait();
  state.events.chunk_mon.leave();
}

bool
DjVuFile::wait_for_finish(bool self)
// if self==TRUE, will block until decoding of this file is over
// if self==FALSE, will block until decoding of a child (direct
// or indirect) is over.
// Will return FALSE if there is nothing to wait for. TRUE otherwise
{
  DEBUG_MSG("DjVuFile::wait_for_finish():  self=" << self <<"\n");
  DEBUG_MAKE_INDENT(3);
  
  check();
  
  if (self)
  {
    // It's best to check for self termination using state.flags. The reason
    // is that state.events.finish_mon is updated in a DjVuPort function, which
    // will not be called if the object is being destroyed
    GMonitorLock lock(&state.flags);
    if (is_decoding())
    {
      while(is_decoding()) state.flags.wait();
      DEBUG_MSG("got it\n");
      return 1;
    }
  } else
  {
    // By locking the monitor, we guarantee that situation doesn't change
    // between the moments when we check for pending finish events
    // and when we actually run wait(). If we don't lock, the last child
    // may terminate in between, and we'll wait forever.
    //
    // Locking is required by GMonitor interface too, btw.
    GMonitorLock lock(&state.events.finish_mon);
    GP<DjVuFile> file;
    {
      GCriticalSectionLock lock(&state.includes.lock);
      for(GPosition pos=state.includes.files;pos;++pos)
      {
        GP<DjVuFile> & f=state.includes.files[pos];
        if (f->is_decoding())
        {
          file=f; break;
        }
      }
    }
    if (file)
    {
      state.events.finish_mon.wait();
      DEBUG_MSG("got it\n");
      return 1;
    }
  }
  DEBUG_MSG("nothing to wait for\n");
  return 0;
}

void
DjVuFile::notify_chunk_done(const DjVuPort *, const GUTF8String &)
{
  check();
  state.events.chunk_mon.enter();
  state.events.chunk_mon.broadcast();
  state.events.chunk_mon.leave();
}

void
DjVuFile::notify_file_flags_changed(const DjVuFile * src,
                                    long set_mask, long clr_mask)
{
  check();
  if (set_mask & (DECODE_OK | DECODE_FAILED | DECODE_STOPPED))
  {
    // Signal threads waiting for file termination
    state.events.finish_mon.enter();
    state.events.finish_mon.broadcast();
    state.events.finish_mon.leave();
    
    // In case a thread is still waiting for a chunk
    state.events.chunk_mon.enter();
    state.events.chunk_mon.broadcast();
    state.events.chunk_mon.leave();
  }
  
  if ((set_mask & ALL_DATA_PRESENT) && src!=this &&
    are_incl_files_created() && is_data_present())
  {
    if (src!=this && are_incl_files_created() && is_data_present())
    {
      // Check if all children have data
      bool all=true;
      {
        GCriticalSectionLock lock(&state.includes.lock);
        for(GPosition pos=state.includes.files;pos;++pos)
          if (!state.includes.files[pos]->is_all_data_present())
          {
            all=false;
            break;
          }
      }
      if (all)
      {
        DEBUG_MSG("Just got ALL data for '" << state.source.url << "'\n");
        state.flags|=ALL_DATA_PRESENT;
        get_portcaster()->notify_file_flags_changed(this, ALL_DATA_PRESENT, 0);
      }
    }
  }
}

void
DjVuFile::static_decode_func(void * cl_data)
{
  DjVuFile * th=(DjVuFile *) cl_data;
  
  /* Please do not undo this life saver. If you do then try to resolve the
  following conflict first:
  1. Decoding starts and there is only one external reference
  to the DjVuFile.
  2. Decoding proceeds and calls DjVuPortcaster::notify_error(),
  which creates inside a temporary GP<DjVuFile>.
  3. While notify_error() is running, the only external reference
  is lost, but the DjVuFile is still alive (remember the
  temporary GP<>?)
  4. The notify_error() returns, the temporary GP<> gets destroyed
  and the DjVuFile is attempting to destroy right in the middle
  of the decoding thread. This is either a dead block (waiting
  for the termination of the decoding from the ~DjVuFile() called
  from the decoding thread) or coredump. */
  GP<DjVuFile> life_saver=th;
  th->state.decoder.life_saver=0;
  G_TRY {
    th->decode_func();
  } G_CATCH_ALL {
  } G_ENDCATCH;
}

static GP<ByteStream>
progress_stream(const GP<ByteStream> &input, void (*notify)(int, void *), void *arg)
{
  ProgressByteStream *stream = new ProgressByteStream(input);
  const GP<ByteStream> result(stream);
  stream->set_progress_cb(notify, arg);
  return result;
}

void
DjVuFile::decode_func(void)
{
  check();
  DEBUG_MSG("DjVuFile::decode_func() called, url='" << state.source.url << "'\n");
  DEBUG_MAKE_INDENT(3);
  
  DjVuPortcaster * pcaster=get_portcaster();
  
  G_TRY {
    const GP<ByteStream> decode_stream(state.decoder.data_pool->get_stream());
    const GP<ByteStream> gpstr = progress_stream(decode_stream, progress_cb, this);
    decode(gpstr);
    
    // Wait for all child files to finish
    while(wait_for_finish(0))
    	continue;
    
    DEBUG_MSG("waiting for children termination\n");
    // Check for termination status
    GCriticalSectionLock lock(&state.includes.lock);
    for(GPosition pos=state.includes.files;pos;++pos)
    {
      GP<DjVuFile> & f=state.includes.files[pos];
      if (f->is_decode_failed())
	G_THROW( ERR_MSG("DjVuFile.decode_fail") );
      if (f->is_decode_stopped())
	G_THROW( DataPool::Stop );
      if (!f->is_decode_ok())
	{
	  DEBUG_MSG("this_url='" << state.source.url << "'\n");
	  DEBUG_MSG("incl_url='" << f->get_url() << "'\n");
	  DEBUG_MSG("decoding=" << f->is_decoding() << "\n");
	  DEBUG_MSG("status='" << f->get_flags() << "\n");
	  G_THROW( ERR_MSG("DjVuFile.not_finished") );
	}
    }
  } G_CATCH(exc) {
    G_TRY {
      if (!exc.cmp_cause(DataPool::Stop))
	{
	  state.flags.enter();
	  state.flags = (state.flags & ~DECODING) | DECODE_STOPPED;
	  state.flags.leave();
	  pcaster->notify_status(this, GUTF8String(ERR_MSG("DjVuFile.stopped"))
				 + GUTF8String("\t") + GUTF8String(state.source.url));
	  pcaster->notify_file_flags_changed(this, DECODE_STOPPED, DECODING);
	} else
	{
	  state.flags.enter();
	  state.flags = (state.flags & ~DECODING) | DECODE_FAILED;
	  state.flags.leave();
	  pcaster->notify_status(this, GUTF8String(ERR_MSG("DjVuFile.failed"))
				 + GUTF8String("\t") + GUTF8String(state.source.url));
	  pcaster->notify_error(this, exc.get_cause());
	  pcaster->notify_file_flags_changed(this, DECODE_FAILED, DECODING);
	}
    } G_CATCH_ALL
	{
	  DEBUG_MSG("******* Oops. Almost missed an exception\n");
	} G_ENDCATCH;
  } G_ENDCATCH;

  state.decoder.data_pool->clear_stream();
  G_TRY {
    if (state.flags.test_and_modify(DECODING, 0, DECODE_OK | INCL_FILES_CREATED, DECODING))
      pcaster->notify_file_flags_changed(this, DECODE_OK | INCL_FILES_CREATED, 
                                         DECODING);
  } G_CATCH_ALL {} G_ENDCATCH;
  DEBUG_MSG("decoding thread for url='" << state.source.url << "' ended\n");
}

// Decode and unlink must interpret the same INCL payload identically.
static GUTF8String
read_include_name(ByteStream &str)
{
  GUTF8String incl_str;
  char buffer[1024];
  int length;
  while((length=str.read(buffer, 1024)))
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
  return incl_str;
}

static GURL
resolve_include(DjVuFile &parent, DjVuPortcaster &ports, const GUTF8String &name)
{
  if (strpbrk(name, "/\\:"))
    G_THROW( ERR_MSG("DjVuFile.malformed") );
  GURL url = ports.id_to_url(&parent, name);
  if (url.is_empty())
    url = GURL::UTF8(name, parent.get_url().base());
  if (url == parent.get_url())
    G_THROW( ERR_MSG("DjVuFile.malformed") );
  return url;
}

// Both lookups run under the caller's include-list lock.
static GPosition
find_include(const GPList<DjVuFile> &files, const GURL &url)
{
  GPosition pos;
  for (pos = files; pos; ++pos)
    if (files[pos]->get_url().fname() == url.fname())
      break;
  return pos;
}

static void
inherit_recovery(DjVuFile &file, DjVuPort::ErrorRecoveryAction action, bool verbose)
{
  if (action != DjVuPort::ABORT)
    file.set_recover_errors(action);
  if (verbose)
    file.set_verbose_eof(verbose);
}

GP<DjVuFile>
DjVuFile::process_incl_chunk(ByteStream & str, int file_num)
{
  check();
  DEBUG_MSG("DjVuFile::process_incl_chunk(): processing INCL chunk...\n");
  DEBUG_MAKE_INDENT(3);

  DjVuPortcaster * pcaster=get_portcaster();

  const GUTF8String incl_str = read_include_name(str);
  if (incl_str.length()>0)
  {
    const GURL incl_url = resolve_include(*this, *pcaster, incl_str);

    // Now see if there is already a file with this *name* created
    {
      GCriticalSectionLock lock(&state.includes.lock);
      GPosition pos = find_include(state.includes.files, incl_url);
      if (pos)
        return state.includes.files[pos];
    }
    
    // No. We have to request a new file
    GP<DjVuFile> file;
    G_TRY
    {
#if HAVE_GCCTLS
      // Included files are created, and process their own INCL chunks,
      // before they can be found by name.  A cycle of INCL chunks would
      // thus recurse until the stack overflows.
      if (incl_depth >= 32)
        G_THROW("DjVuFile: INCL chunks nested too deeply (corrupted file?)");
      incl_depth++;
      G_TRY
      {
        file=pcaster->id_to_file(this, incl_str);
      }
      G_CATCH_ALL
      {
        incl_depth--;
        G_RETHROW;
      }
      G_ENDCATCH;
      incl_depth--;
#else
      file=pcaster->id_to_file(this, incl_str);
#endif
    }
    G_CATCH(ex)
    {
      unlink_file(incl_str);
      // In order to keep compatibility with the previous
      // release of the DjVu plugin, we will not interrupt
      // decoding here. We will just report the error.
      // NOTE, that it's now the responsibility of the
      // decoder to resolve all chunk dependencies, and
      // abort decoding if necessary.
      
      get_portcaster()->notify_error(this,ex.get_cause());
      return 0;
    }
    G_ENDCATCH;
    if (!file)
    {
      G_THROW( ERR_MSG("DjVuFile.no_create") "\t"+incl_str);
    }
    inherit_recovery(*file, state.recover_errors, state.verbose_eof);
    pcaster->add_route(file, this);
    
    // We may have been stopped. Make sure the child will be stopped too.
    if (state.flags & STOPPED)
      file->stop(false);
    if (state.flags & BLOCKED_STOPPED)
      file->stop(true);
    
    // Lock the list again and check if the file has already been
    // added by someone else
    {
      GCriticalSectionLock lock(&state.includes.lock);
      GPosition pos = find_include(state.includes.files, incl_url);
      if (pos)
      {
        file=state.includes.files[pos];
      } else if (file_num<0 || !(pos=state.includes.files.nth(file_num)))
      {
        state.includes.files.append(file);
      } else 
      {
        state.includes.files.insert_before(pos, file);
      }
    }
    return file;
  }
  return 0;
}


void
DjVuFile::report_error(const GException &ex,bool throw_errors)
{
  state.source.data_pool->clear_stream();
  if((!state.verbose_eof)|| (ex.cmp_cause(ByteStream::EndOfFile)))
    {
      if(throw_errors)
        G_RETHROW(ex);
      else
        get_portcaster()->notify_error(this,ex.get_cause());
    }
  else
    {
      GURL url=get_url();
      GUTF8String url_str=url.get_string();
      GUTF8String msg = GUTF8String( ERR_MSG("DjVuFile.EOF") "\t") + url;
      if(throw_errors)
        G_RETHROW(GException(msg,ex.get_file(),ex.get_line(),ex.get_function()));
      else
        get_portcaster()->notify_error(this,msg);
    }
}

void
DjVuFile::process_incl_chunks(void)
// This function may block for data
// NOTE: It may be called again when INCL_FILES_CREATED is set.
// It happens in insert_file() when it has modified the data
// and wants to create the actual file
{
  DEBUG_MSG("DjVuFile::process_incl_chunks(void)\n");
  DEBUG_MAKE_INDENT(3);
  check();
  
  int incl_cnt=0;
  
  const GP<ByteStream> str(state.source.data_pool->get_stream());
  GUTF8String chkid;
  const GP<IFFByteStream> giff(IFFByteStream::create(str));
  IFFByteStream &iff=*giff;
  if (iff.get_chunk(chkid))
  {
    int chunks=0;
    int last_chunk=0;
    G_TRY
    {
      int chunks_left=(state.recover_errors>SKIP_PAGES)?state.chunks_number:(-1);
      int chksize;
      for(;(chunks_left--)&&(chksize=iff.get_chunk(chkid));last_chunk=chunks)
      {
        chunks++;
        if (chkid=="INCL")
        {
          G_TRY
          {
            process_incl_chunk(*iff.get_bytestream(), incl_cnt++);
          }
          G_CATCH(ex);
          {
            report_error(ex,(state.recover_errors <= SKIP_PAGES));
          }
          G_ENDCATCH;
        }else if(chkid=="FAKE")
        {
          set_needs_compression(true);
          set_can_compress(true);
        }else if(chkid=="BGjp")
        {
          set_can_compress(true);
        }else if(chkid=="Smmr")
        {
          set_can_compress(true);
        }
        iff.seek_close_chunk();
      }
      if (state.chunks_number < 0) state.chunks_number=last_chunk;
    }
    G_CATCH(ex)
    {	
      if (state.chunks_number < 0)
        state.chunks_number=(state.recover_errors>SKIP_CHUNKS)?chunks:last_chunk;
      report_error(ex,(state.recover_errors <= SKIP_PAGES));
    }
    G_ENDCATCH;
  }
  state.flags|=INCL_FILES_CREATED;
  state.source.data_pool->clear_stream();
}

GP<JB2Dict>
DjVuFile::static_get_fgjd(void *arg)
{
  DjVuFile *file = (DjVuFile*)arg;
  return file->get_fgjd(1);
}

GP<JB2Dict>
DjVuFile::get_fgjd(int block)
{
  check();
  
  // Simplest case
  if (fgjd)
    return fgjd;
  // Check wether included files
  state.events.chunk_mon.enter();
  G_TRY {
    for(;;)
    {
      int active = 0;
      GPList<DjVuFile> incs = get_included_files();
      for (GPosition pos=incs.firstpos(); pos; ++pos)
      {
        GP<DjVuFile> file = incs[pos];
        if (file->is_decoding())
          active = 1;
        GP<JB2Dict> fgjd = file->get_fgjd();
        if (fgjd)
        {
          state.events.chunk_mon.leave();
          return fgjd;
        }
      }
      // Exit if non-blocking mode
      if (! block)
        break;
      // Exit if there is no decoding activity
      if (! active)
        break;
      // Wait until a new chunk gets decoded
      wait_for_chunk();
    }
  } G_CATCH_ALL {
    state.events.chunk_mon.leave();
    G_RETHROW;
  } G_ENDCATCH;
  state.events.chunk_mon.leave();
  if (is_decode_stopped()) G_THROW( DataPool::Stop );
  return 0;
}

static int
layer_dpi(const GP<DjVuInfo> &info, int w, int h)
{
  int dpi=0, red=1;
  if (info)
  {
    for(red=1; red<=12; red++)
      if ((info->width+red-1)/red==w)
        if ((info->height+red-1)/red==h)
          break;
    if (red>12)
      G_THROW( ERR_MSG("DjVuFile.corrupt_BG44") );
    dpi=info->dpi;
  }
  return (dpi ? dpi : 300)/red;
}

int
DjVuFile::get_dpi(int w, int h)
{
  return layer_dpi(info, w, h);
}

static inline bool
is_info(const GUTF8String &chkid)
{
  return (chkid=="INFO");
}

static inline bool
is_annotation(const GUTF8String &chkid)
{
  return (chkid=="ANTa" ||
    chkid=="ANTz" ||
    chkid=="FORM:ANNO" ); 
}

static inline bool
is_text(const GUTF8String &chkid)
{
  return (chkid=="TXTa" || chkid=="TXTz");
}

static inline bool
is_meta(const GUTF8String &chkid)
{
  return (chkid=="METa" || chkid=="METz");
}


static void
decode_mask(DjVuFile &page, const GP<ByteStream> &input, bool mmr,
            JB2DecoderCallback *dictionary, GUTF8String &description)
{
  if (page.fgjb)
    G_THROW( ERR_MSG("DjVuFile.dupl_Sxxx") );
  GP<JB2Image> mask;
  if (mmr)
    {
      page.set_can_compress(true);
      mask = MMRDecoder::decode(input);
    }
  else
    {
      mask = JB2Image::create();
      if (page.info && page.info->version <= 18)
        mask->reproduce_old_bug = true;
      mask->decode(input, dictionary, &page);
    }
  page.fgjb = mask;
  const int width = mask->get_width(), height = mask->get_height();
  description.format(mmr ? ERR_MSG("DjVuFile.G4_mask") "\t%d\t%d\t%d"
                         : ERR_MSG("DjVuFile.fg_mask") "\t%d\t%d\t%d",
                     width, height, layer_dpi(page.info, width, height));
}

static void
decode_jpeg_layer(ByteStream &input, GP<GPixmap> &layer, bool background,
                  const GP<DjVuInfo> &info, GUTF8String &description)
{
#ifdef NEED_JPEG_DECODER
  layer = JPEGDecoder::decode(input);
  const int width = layer->columns(), height = layer->rows();
  description.format(background ? ERR_MSG("DjVuFile.JPEG_bg1") "\t%d\t%d\t%d"
                                : ERR_MSG("DjVuFile.JPEG_fg1") "\t%d\t%d\t%d",
                     width, height, layer_dpi(info, width, height));
#else
  description.format(background ? ERR_MSG("DjVuFile.JPEG_bg2")
                                : ERR_MSG("DjVuFile.JPEG_fg2"));
#endif
}

static void
decode_palette(const GP<ByteStream> &input, GP<DjVuPalette> &layer, GUTF8String &description)
{
  GP<DjVuPalette> colors = DjVuPalette::create();
  colors->decode(input);
  layer = colors;
  description.format(ERR_MSG("DjVuFile.JB2_fg") "\t%d\t%d",
                     colors->size(), colors->colordata.size());
}

// Finish reading the input before taking the component lock. An obsolete
// FORM:ANNO already contains its own chunks. Only ANTa/ANTz use even-byte
// alignment here. Text, metadata and old forms keep the legacy separator.
static void
append_component(const GUTF8String &id, ByteStream &input,
                 GP<ByteStream> &component, GCriticalSection &guard)
{
  const GP<ByteStream> part = ByteStream::create();
  part->copy(input);
  part->seek(0);
  GCriticalSectionLock lock(&guard);
  if (!component)
    component = ByteStream::create();
  component->seek(0, SEEK_END);
  const long pos = component->tell();
  const bool form = id == "FORM:ANNO";
  if (form || !is_annotation(id) ? pos != 0 : (pos & 1) != 0)
    component->write("", 1);
  if (form)
    component->copy(*part);
  else
    {
      const GP<IFFByteStream> out = IFFByteStream::create(component);
      out->put_chunk(id);
      out->copy(*part);
      out->close_chunk();
    }
}

static void
decode_page_info(DjVuFile &page, ByteStream &input, bool shared, GUTF8String &desc)
{
  if (page.info)
    G_THROW( ERR_MSG("DjVuFile.corrupt_dupl") );
  if (shared)
    G_THROW( ERR_MSG("DjVuFile.corrupt_INFO") );
  GP<DjVuInfo> info = DjVuInfo::create();
  info->decode(input);
  page.info = info;
  desc.format(ERR_MSG("DjVuFile.page_info"));
  if (info->width < 0 || info->height < 0)
    G_THROW( ERR_MSG("DjVuFile.corrupt_zero") );
  if (info->version >= DJVUVERSION_TOO_NEW)
    G_THROW( ERR_MSG("DjVuFile.new_version") "\t" STRINGIFY(DJVUVERSION_TOO_NEW) );
}

static void
resume_inclusion(const GP<DjVuFile> &file, GUTF8String &desc)
{
  if (!file)
    {
      desc.format(ERR_MSG("DjVuFile.indir_chunk2"));
      return;
    }
  bool started;
  {
    GMonitorLock lock(&file->get_safe_flags());
    started = file->resume_decode();
  }
  // Replay completion outside the lock if decoding had already started.
  if (!started)
    {
      DjVuPortcaster *ports = DjVuPort::get_portcaster();
      if (file->is_decode_ok())
        ports->notify_file_flags_changed(file, DjVuFile::DECODE_OK, 0);
      else if (file->is_decode_failed())
        ports->notify_file_flags_changed(file, DjVuFile::DECODE_FAILED, 0);
    }
  desc.format(ERR_MSG("DjVuFile.indir_chunk1") "\t%s", (const char *)file->get_url().fname());
}

static void
decode_wavelet(DjVuFile &page, const GP<ByteStream> &input, bool standalone,
               GUTF8String &desc)
{
  GP<IW44Image> image = page.bg44;
  if (image)
    {
      image->decode_chunk(input);
      desc.format(standalone ? ERR_MSG("DjVuFile.IW44_data2") "\t%d\t%d"
                             : ERR_MSG("DjVuFile.IW44_bg2") "\t%d\t%d",
                  image->get_serial(), layer_dpi(page.info, image->get_width(), image->get_height()));
      return;
    }
  if (!standalone && page.bgpm)
    G_THROW( ERR_MSG("DjVuFile.dupl_backgrnd") );
  image = IW44Image::create_decode(IW44Image::COLOR);
  image->decode_chunk(input);
  const int width = image->get_width();
  const int height = image->get_height();
  // Standalone PM44 and BM44 have no INFO chunk.
  if (standalone)
    {
      GP<DjVuInfo> info = DjVuInfo::create();
      info->width = width;
      info->height = height;
      info->dpi = 100;
      page.bg44 = image;
      page.info = info;
    }
  else
    page.bg44 = image;
  desc.format(standalone ? ERR_MSG("DjVuFile.IW44_data1") "\t%d\t%d\t%d"
                         : ERR_MSG("DjVuFile.IW44_bg1") "\t%d\t%d\t%d",
              width, height, layer_dpi(page.info, width, height));
}

static bool
decode_background(DjVuFile &page, const GUTF8String &id,
                  const GP<ByteStream> &input, GUTF8String &desc)
{
  if (id == "BG44")
    decode_wavelet(page, input, false, desc);
  else if (id == "BG2k")
    {
      if (page.bg44)
        G_THROW( ERR_MSG("DjVuFile.dupl_backgrnd") );
      desc.format(ERR_MSG("DjVuFile.JPEG2K_bg"));
    }
  else if (id == "LINK" || id == "BGjp")
    {
      if (page.bg44 || page.bgpm)
        G_THROW( ERR_MSG("DjVuFile.dupl_backgrnd") );
      if (id == "BGjp")
        {
          page.set_can_compress(true);
          decode_jpeg_layer(*input, page.bgpm, true, page.info, desc);
        }
      else if (djvu_decode_codec)
        {
          page.set_modified(true);
          page.set_can_compress(true);
          page.set_needs_compression(true);
          page.bgpm = djvu_decode_codec(*input);
          const int width = page.bgpm->columns(), height = page.bgpm->rows();
          desc.format(ERR_MSG("DjVuFile.color_import1") "\t%d\t%d\t%d",
                      width, height, layer_dpi(page.info, width, height));
        }
      else
        desc.format(ERR_MSG("DjVuFile.color_import2"));
    }
  else
    return false;
  return true;
}

static bool
decode_foreground(DjVuFile &page, const GUTF8String &id,
                  const GP<ByteStream> &input, GUTF8String &desc)
{
  if (id != "FG44" && id != "FGjp" && id != "FGbz" && id != "FG2k")
    return false;
  if (page.fgpm || page.fgbc)
    G_THROW( ERR_MSG("DjVuFile.dupl_foregrnd") );
  if (id == "FG44")
    {
      GP<IW44Image> image = IW44Image::create_decode(IW44Image::COLOR);
      image->decode_chunk(input);
      page.fgpm = image->get_pixmap();
      const int width = image->get_width(), height = image->get_height();
      desc.format(ERR_MSG("DjVuFile.IW44_fg") "\t%d\t%d\t%d",
                  width, height, layer_dpi(page.info, width, height));
    }
  else if (id == "FGjp")
    decode_jpeg_layer(*input, page.fgpm, false, page.info, desc);
  else if (id == "FGbz")
    decode_palette(input, page.fgbc, desc);
  else
    desc.format(ERR_MSG("DjVuFile.JPEG2K_fg"));
  return true;
}

static bool
decode_page_layer(DjVuFile &page, const GUTF8String &id, const GP<ByteStream> &input,
                  bool shared, bool standalone, JB2DecoderCallback *dictionary,
                  GUTF8String &desc)
{
  if (standalone)
    {
      if (id != "PM44" && id != "BM44")
        return false;
      decode_wavelet(page, input, true, desc);
      return true;
    }
  if (is_info(id))
    decode_page_info(page, *input, shared, desc);
  else if (id == "Djbz")
    {
      if (page.fgjd)
        G_THROW( ERR_MSG("DjVuFile.dupl_Dxxx") );
      GP<JB2Dict> dict = JB2Dict::create();
      dict->decode(input);
      page.fgjd = dict;
      desc.format(ERR_MSG("DjVuFile.shape_dict") "\t%d", dict->get_shape_count());
    }
  else if (id == "Sjbz" || id == "Smmr")
    decode_mask(page, input, id == "Smmr", dictionary, desc);
  else
    return decode_background(page, id, input, desc) ||
           decode_foreground(page, id, input, desc);
  return true;
}

GUTF8String
DjVuFile::decode_chunk( const GUTF8String &id, const GP<ByteStream> &gbs,
  bool djvi, bool djvu, bool iw44)
{
  DEBUG_MSG("DjVuFile::decode_chunk()\n");
  ByteStream &bs=*gbs;
  check();
  
  // If this object is referenced by only one GP<> pointer, this
  // pointer should be the "life_saver" created by the decoding thread.
  // If it is the only GP<> pointer, then nobody is interested in the
  // results of the decoding and we can abort now with #DataPool::Stop#
  if (get_count()==1)
    G_THROW( DataPool::Stop );
  
  GUTF8String desc = ERR_MSG("DjVuFile.unrecog_chunk");
  DEBUG_MSG("DjVuFile::decode_chunk() : decoding " << id << "\n");
  
  const bool supported = djvi || djvu || iw44;
  if (supported && id == "INCL")
    resume_inclusion(process_incl_chunk(bs), desc);
  else if (supported && decode_page_layer(*this, id, gbs, djvi, iw44, static_get_fgjd, desc))
    return desc;
  else if (id == "NDIR")
    {
      GP<DjVuNavDir> nav = DjVuNavDir::create(state.source.url);
      nav->decode(bs);
      dir = nav;
      desc.format(ERR_MSG("DjVuFile.nav_dir"));
    }
  else if (is_annotation(id))
    {
      append_component(id, bs, anno, state.anno_lock);
      desc.format(id == "FORM:ANNO" ? ERR_MSG("DjVuFile.anno1")
                                    : ERR_MSG("DjVuFile.anno2"));
    }
  else if (is_text(id))
    {
      append_component(id, bs, text, state.text_lock);
      desc.format(ERR_MSG("DjVuFile.text"));
    }
  else if (is_meta(id))
    append_component(id, bs, meta, state.meta_lock);
  else if (id == "CELX" || id == "SINF")
    G_THROW( ERR_MSG("DjVuFile.securedjvu") );
  return desc;
}

void
DjVuFile::set_decode_codec(GP<GPixmap> (*codec)(ByteStream &bs))
{
  djvu_decode_codec=codec;
}

static void
report_chunk_error(DjVuFile &page, const GException &ex, int &count,
                   DjVuPort::ErrorRecoveryAction action, int chunks, int last_chunk)
{
  if (ex.cmp_cause(ByteStream::EndOfFile))
    {
      page.report_error(ex, true);
      return;
    }
  if (count < 0)
    count = action > DjVuPort::SKIP_CHUNKS ? chunks : last_chunk;
  page.report_error(ex, action <= DjVuPort::SKIP_PAGES);
}

static void
complete_description(DjVuFile &page, bool djvu, bool iw44)
{
  const GP<DjVuInfo> &info = page.info;
  GUTF8String &description = page.description;
  const int file_size = page.file_size;
  // Complete description
  if (djvu && !info)
    G_THROW( ERR_MSG("DjVuFile.corrupt_missing_info") );
  if (iw44 && !info)
    G_THROW( ERR_MSG("DjVuFile.corrupt_missing_IW44") );
  if (info)
  {
    GUTF8String desc;
    if (!iw44)
      desc.format( ERR_MSG("DjVuFile.djvu_header") "\t%d\t%d\t%d\t%d",
        info->width, info->height,
        info->dpi, info->version);
    else
      desc.format( ERR_MSG("DjVuFile.IW44_header") "\t%d\t%d\t%d",
        info->width, info->height, info->dpi);
    description=desc + "\n" + description;
    int rawsize=info->width*info->height*3;
    desc.format( ERR_MSG("DjVuFile.ratio") "\t%0.1f\t%0.1f",
      (double)rawsize/file_size, file_size/1024.0 );
    description=description+desc;
  }
}

void
DjVuFile::decode(const GP<ByteStream> &gbs)
{
  check();
  DEBUG_MSG("DjVuFile::decode(), url='" << state.source.url << "'\n");
  DEBUG_MAKE_INDENT(3);
  DjVuPortcaster * pcaster=get_portcaster();
  
  // Get form chunk
  GUTF8String chkid;
  const GP<IFFByteStream> giff(IFFByteStream::create(gbs));
  IFFByteStream &iff=*giff;
  if (!iff.get_chunk(chkid)) 
    REPORT_EOF(true)
    
    // Check file format
  bool djvi = (chkid=="FORM:DJVI")?true:false;
  bool djvu = (chkid=="FORM:DJVU")?true:false;
  bool iw44 = ((chkid=="FORM:PM44") || (chkid=="FORM:BM44"));
  if (djvi || djvu)
    mimetype = "image/x.djvu";
  else if (iw44)
    mimetype = "image/x-iw44";
  else
    G_THROW( ERR_MSG("DjVuFile.unexp_image") );
  
  // Process chunks
  int size_so_far=iff.tell();
  int chunks=0;
  int last_chunk=0;
  G_TRY
  {
    int chunks_left=(state.recover_errors>SKIP_PAGES)?state.chunks_number:(-1);
    int chksize;
    for(;(chunks_left--)&&(chksize = iff.get_chunk(chkid));last_chunk=chunks)
    {
      chunks++;

      // Decode and get chunk description
      GUTF8String str = decode_chunk(chkid, iff.get_bytestream(), djvi, djvu, iw44);
      // Add parameters to the chunk description to give the size and chunk id
      GUTF8String desc;
      desc.format("\t%5.1f\t%s", chksize/1024.0, (const char*)chkid);
      // Append the whole thing to the growing file description
      description = description + str + desc + "\n";

      pcaster->notify_chunk_done(this, chkid);
      // Close chunk
      iff.seek_close_chunk();
      // Record file size
      size_so_far=iff.tell();
    }
    if (state.chunks_number < 0) state.chunks_number=last_chunk;
  }
  G_CATCH(ex)
  {
    report_chunk_error(*this, ex, state.chunks_number, state.recover_errors, chunks, last_chunk);
  }
  G_ENDCATCH;
  
  // Record file size
  file_size=size_so_far;
  // Close form chunk
  iff.close_chunk();
  // Close BG44 codec
  if (bg44) 
    bg44->close_codec();
  
  complete_description(*this, djvu, iw44);
}

void
DjVuFile::start_decode(void)
{
  check();
  DEBUG_MSG("DjVuFile::start_decode(), url='" << state.source.url << "'\n");
  DEBUG_MAKE_INDENT(3);
  
  GThread * thread_to_delete=0;
  state.flags.enter();
  G_TRY {
    if (!(state.flags & DONT_START_DECODE) && !is_decoding())
    {
      if (state.flags & DECODE_STOPPED) reset();
      state.flags&=~(DECODE_OK | DECODE_STOPPED | DECODE_FAILED);
      state.flags|=DECODING;
      
      // Don't delete the thread while you're owning the state.flags lock
      // Beware of deadlock!
      thread_to_delete=state.decoder.thread; state.decoder.thread=0;
      
      // We want to create it right here to be able to stop the
      // decoding thread even before its function is called (it starts)
      state.decoder.data_pool=DataPool::create(state.source.data_pool);
      state.decoder.life_saver=this;
      
      state.decoder.thread=new GThread();
      // Otherwise DECODING stays set forever and waiters hang
      if (state.decoder.thread->create(static_decode_func, this) != 0)
        G_THROW("DjVuFile: cannot create decoding thread");
    }
  }
  G_CATCH_ALL
  {
    // No decoding thread will release the life saver
    GP<DjVuFile> life_saver=this;
    state.decoder.life_saver=0;
    state.flags&=~DECODING;
    state.flags|=DECODE_FAILED;
    state.flags.leave();
    get_portcaster()->notify_file_flags_changed(this, DECODE_FAILED, DECODING);
    delete thread_to_delete;
    G_RETHROW;
  }
  G_ENDCATCH;
  state.flags.leave();
  delete thread_to_delete;
}

bool
DjVuFile::resume_decode(const bool sync)
{
  bool retval=false;
  {
    GMonitorLock lock(&state.flags);
    if( !is_decoding() && !is_decode_ok() && !is_decode_failed() )
    {
      start_decode();
      retval=true;
    }
  }
  if(sync)
  {
    wait_for_finish();
  }
  return retval;
}

void
DjVuFile::stop_decode(bool sync)
{
  check();
  
  DEBUG_MSG("DjVuFile::stop_decode(), url='" << state.source.url <<
    "', sync=" << (int) sync << "\n");
  DEBUG_MAKE_INDENT(3);
  
  G_TRY
  {
    state.flags|=DONT_START_DECODE;
    
    // Don't stop SYNCHRONOUSLY from the thread where the decoding is going!!!
    {
      // First - ask every included child to stop in async mode
      GCriticalSectionLock lock(&state.includes.lock);
      for(GPosition pos=state.includes.files;pos;++pos)
        state.includes.files[pos]->stop_decode(0);
      
//      if (state.decoder.data_pool) state.decoder.data_pool->stop();
    }
    
    if (sync)
    {
      while(1)
      {
        GP<DjVuFile> file;
        {
          GCriticalSectionLock lock(&state.includes.lock);
          for(GPosition pos=state.includes.files;pos;++pos)
          {
            GP<DjVuFile> & f=state.includes.files[pos];
            if (f->is_decoding())
            {
              file=f; break;
            }
          }
        }
        if (!file) break;
        
        file->stop_decode(1);
      }
      
      wait_for_finish(1);	// Wait for self termination
      
      // Don't delete the thread here. Until GPBase::preserve() is
      // reimplemented somehow at the GThread level.
      // delete state.decoder.thread; state.decoder.thread=0;
    }
    state.flags&=~(DONT_START_DECODE);
  } G_CATCH_ALL {
    state.flags&=~(DONT_START_DECODE);
    G_RETHROW;
  } G_ENDCATCH;
}

void
DjVuFile::stop(bool only_blocked)
// This is a one-way function. There is no way to undo the stop()
// command.
{
  DEBUG_MSG("DjVuFile::stop(): Stopping everything\n");
  DEBUG_MAKE_INDENT(3);
  
  state.flags|=only_blocked ? BLOCKED_STOPPED : STOPPED;
  if (state.source.data_pool) state.source.data_pool->stop(only_blocked);
  GCriticalSectionLock lock(&state.includes.lock);
  for(GPosition pos=state.includes.files;pos;++pos)
    state.includes.files[pos]->stop(only_blocked);
}

// Navigation, relocation, annotation merging and serialization all follow
// INCL edges. Record a URL before descending, once per traversal.
namespace {
enum Visit { AlreadyVisited, RootFile, IncludedFile };
}

static Visit
visit_file(GMap<GURL, void *> &visited, const GURL &url)
{
  if (visited.contains(url))
    return AlreadyVisited;
  const Visit visit = visited.size() ? IncludedFile : RootFile;
  visited[url] = 0;
  return visit;
}

GP<DjVuNavDir>
DjVuFile::find_ndir(GMap<GURL, void *> & map)
{
  check();
  
  DEBUG_MSG("DjVuFile::find_ndir(): looking for NDIR in '" << state.source.url << "'\n");
  DEBUG_MAKE_INDENT(3);
  
  if (dir) return dir;
  
  if (visit_file(map, state.source.url) != AlreadyVisited)
  {
    GPList<DjVuFile> list=get_included_files(false);
    for(GPosition pos=list;pos;++pos)
    {
      GP<DjVuNavDir> d=list[pos]->find_ndir(map);
      if (d) return d;
    }
  }
  return 0;
}

GP<DjVuNavDir>
DjVuFile::find_ndir(void)
{
  GMap<GURL, void *> map;
  return find_ndir(map);
}

#ifndef SLOW_BUT_EXACT_DETECTION_OF_NDIR
// On a partial stream without inclusions, avoid blocking for the rest
// of the page after the first three chunks.
static bool
defer_navigation(int chunks, bool included, const GP<DataPool> &pool)
{
  return chunks > 2 && !included && !pool->is_eof();
}
#endif

GP<DjVuNavDir>
DjVuFile::decode_ndir(GMap<GURL, void *> & map)
{
  check();
  
  DEBUG_MSG("DjVuFile::decode_ndir(): decoding for NDIR in '" << state.source.url << "'\n");
  DEBUG_MAKE_INDENT(3);
  
  if (dir) return dir;
  
  if (visit_file(map, state.source.url) != AlreadyVisited)
  {
    const GP<ByteStream> str(state.source.data_pool->get_stream());
    
    GUTF8String chkid;
    const GP<IFFByteStream> giff(IFFByteStream::create(str));
    IFFByteStream &iff=*giff;
    if (!iff.get_chunk(chkid)) 
      REPORT_EOF(true)

    int chunks=0;
    int last_chunk=0;
#ifndef SLOW_BUT_EXACT_DETECTION_OF_NDIR
    int found_incl=0;
#endif
    G_TRY
    {
      int chunks_left=(state.recover_errors>SKIP_PAGES)?state.chunks_number:(-1);
      int chksize;
      for(;(chunks_left--)&&(chksize=iff.get_chunk(chkid));last_chunk=chunks)
      {
        chunks++;
        if (chkid=="NDIR")
        {
          GP<DjVuNavDir> d=DjVuNavDir::create(state.source.url);
          d->decode(*iff.get_bytestream());
          dir=d;
          break;
        }
#ifndef SLOW_BUT_EXACT_DETECTION_OF_NDIR
        if (chkid=="INCL")
          found_incl = 1;
        if (defer_navigation(chunks, found_incl, state.source.data_pool))
          return 0;
#endif
        iff.seek_close_chunk();
      }
      if ((!dir)&&(state.chunks_number < 0)) state.chunks_number=last_chunk;
    }
    G_CATCH(ex)
    {
      report_chunk_error(*this, ex, state.chunks_number, state.recover_errors, chunks, last_chunk);
    }
    G_ENDCATCH;
    
    state.source.data_pool->clear_stream();
    if (dir) return dir;
    
    GPList<DjVuFile> list=get_included_files(false);
    for(GPosition pos=list;pos;++pos)
    {
      GP<DjVuNavDir> d=list[pos]->decode_ndir(map);
      if (d) return d;
    }
    state.source.data_pool->clear_stream();
  }
  return 0;
}

GP<DjVuNavDir>
DjVuFile::decode_ndir(void)
{
  GMap<GURL, void *> map;
  return decode_ndir(map);
}

static void
copy_buffered_component(const GP<ByteStream> &out, const GP<ByteStream> &component,
                        GCriticalSection &guard)
{
  GCriticalSectionLock lock(&guard);
  if (component && component->size())
    {
      if (out->tell())
        out->write("", 1);
      component->seek(0);
      out->copy(*component);
    }
}

// Merging has different framing from get_anno(). Old FORM:ANNO already
// wraps its own chunks. Compressed ANTz needs no separator before it.
static void
merge_annotation_chunks(const GP<DataPool> &pool, const GP<ByteStream> &out,
                        int level, int &max_level)
{
  const GP<ByteStream> stream = pool->get_stream();
  const GP<IFFByteStream> input = IFFByteStream::create(stream);
  GUTF8String id;
  if (input->get_chunk(id))
    while (input->get_chunk(id))
      {
        if (is_annotation(id))
          {
            if (max_level < level)
              max_level = level;
            if (out->tell() && id != "ANTz")
              out->write("", 1);
            if (id == "FORM:ANNO")
              out->copy(*input->get_bytestream());
            else
              {
                const GP<IFFByteStream> chunk = IFFByteStream::create(out);
                chunk->put_chunk(id);
                chunk->copy(*input->get_bytestream());
                chunk->close_chunk();
              }
          }
        input->close_chunk();
      }
  pool->clear_stream();
}

// Filtering a page only suppresses its local annotations. Its includes
// have already been visited and may have contributed annotations.
static void
merge_local_annotations(DjVuFile &file, GCriticalSection &guard,
                        const GList<GURL> &ignore, const GP<ByteStream> &out,
                        int level, int &max_level)
{
  if (ignore.contains(file.get_url()))
    return;
  if (!file.is_data_present() || (file.is_modified() && file.anno))
    copy_buffered_component(out, file.anno, guard);
  else if (file.is_data_present())
    merge_annotation_chunks(file.get_init_data_pool(), out, level, max_level);
}

void
DjVuFile::get_merged_anno(const GP<DjVuFile> & file,
  const GP<ByteStream> &gstr_out, const GList<GURL> & ignore_list,
  int level, int & max_level, GMap<GURL, void *> & map)
{
  DEBUG_MSG("DjVuFile::get_merged_anno()\n");
  GURL url=file->get_url();
  if (visit_file(map, url) != AlreadyVisited)
  {
    // Do the included files first (To make sure that they have
    // less precedence)
    // Depending on if we have all data present, we will
    // either create all included files or will use only
    // those that have already been created
    GPList<DjVuFile> list=file->get_included_files(!file->is_data_present());
    for(GPosition pos=list;pos;++pos)
      get_merged_anno(list[pos], gstr_out, ignore_list, level+1, max_level, map);

    merge_local_annotations(*file, file->state.anno_lock, ignore_list,
                            gstr_out, level, max_level);
  }
}

GP<ByteStream>
DjVuFile::get_merged_anno(const GList<GURL> & ignore_list,
                          int * max_level_ptr)
                          // Will do the same thing as get_merged_anno(int *), but will
                          // ignore DjVuFiles with URLs from the ignore_list
{
  DEBUG_MSG("DjVuFile::get_merged_anno()\n");
  GP<ByteStream> gstr(ByteStream::create());
  GMap<GURL, void *> map;
  int max_level=0;
  get_merged_anno(this, gstr, ignore_list, 0, max_level, map);
  if (max_level_ptr)
    *max_level_ptr=max_level;
  ByteStream &str=*gstr;
  if (!str.tell()) 
  {
    gstr=0;
  }else
  {
    str.seek(0);
  }
  return gstr;
}

GP<ByteStream>
DjVuFile::get_merged_anno(int * max_level_ptr)
// Will go down the DjVuFile's hierarchy and decode all DjVuAnno even
// when the DjVuFile is not fully decoded yet. To avoid correlations
// with DjVuFile::decode(), we do not modify DjVuFile::anno data.
//
// Files deeper in the hierarchy have less influence on the
// results. It means, for example, that the if annotations are
// specified in the top level page file and in a shared file,
// the top level page file settings will take precedence.
//
// NOTE! This function guarantees correct results only if the
// DjVuFile has all data
{
  GList<GURL> ignore_list;
  return get_merged_anno(ignore_list, max_level_ptr);
}


typedef bool (*ChunkFilter)(const GUTF8String &);

// Prefer the in-memory component if the file is incomplete or modified.
// Otherwise read directly from the source without disturbing the decoder.
static void
copy_component(const GP<DjVuFile> &file, const GP<ByteStream> &out,
               const GP<ByteStream> &component, GCriticalSection &guard,
               const GP<DataPool> &pool, ChunkFilter matches)
{
  if (!file->is_data_present() || (file->is_modified() && component))
    copy_buffered_component(out, component, guard);
  else if (file->is_data_present())
    {
      const GP<ByteStream> stream = pool->get_stream();
      const GP<IFFByteStream> input = IFFByteStream::create(stream);
      GUTF8String id;
      if (input->get_chunk(id))
        while (input->get_chunk(id))
          {
            if (matches(id))
              {
                if (out->tell())
                  out->write("", 1);
                const GP<IFFByteStream> chunk = IFFByteStream::create(out);
                chunk->put_chunk(id);
                chunk->copy(*input->get_bytestream());
                chunk->close_chunk();
              }
            input->close_chunk();
          }
      pool->clear_stream();
    }
}

void
DjVuFile::get_anno(const GP<DjVuFile> &file, const GP<ByteStream> &out)
{
  DEBUG_MSG("DjVuFile::get_anno()\n");
  copy_component(file, out, file->anno, file->state.anno_lock,
                 file->state.source.data_pool, is_annotation);
}

void
DjVuFile::get_text(const GP<DjVuFile> &file, const GP<ByteStream> &out)
{
  DEBUG_MSG("DjVuFile::get_text()\n");
  copy_component(file, out, file->text, file->state.text_lock,
                 file->state.source.data_pool, is_text);
}

void
DjVuFile::get_meta(const GP<DjVuFile> &file, const GP<ByteStream> &out)
{
  DEBUG_MSG("DjVuFile::get_meta()\n");
  copy_component(file, out, file->meta, file->state.meta_lock,
                 file->state.source.data_pool, is_meta);
}

static GP<ByteStream>
rewind_component(const GP<ByteStream> &stream)
{
  if (!stream->tell())
    return 0;
  stream->seek(0);
  return stream;
}

GP<ByteStream>
DjVuFile::get_anno(void)
{
  DEBUG_MSG("DjVuFile::get_anno(void)\n");
  GP<ByteStream> out = ByteStream::create();
  get_anno(this, out);
  return rewind_component(out);
}

GP<ByteStream>
DjVuFile::get_text(void)
{
  DEBUG_MSG("DjVuFile::get_text(void)\n");
  GP<ByteStream> out = ByteStream::create();
  get_text(this, out);
  return rewind_component(out);
}

GP<ByteStream>
DjVuFile::get_meta(void)
{
  DEBUG_MSG("DjVuFile::get_meta(void)\n");
  GP<ByteStream> out = ByteStream::create();
  get_meta(this, out);
  return rewind_component(out);
}

void
DjVuFile::static_trigger_cb(void * cl_data)
{
  DjVuFile * th=(DjVuFile *) cl_data;
  G_TRY {
    GP<DjVuPort> port=DjVuPort::get_portcaster()->is_port_alive(th);
    if (port && port->inherits("DjVuFile"))
      ((DjVuFile *) (DjVuPort *) port)->trigger_cb();
  } G_CATCH(exc) {
    G_TRY {
      get_portcaster()->notify_error(th, exc.get_cause());
    } G_CATCH_ALL {} G_ENDCATCH;
  } G_ENDCATCH;
}

void
DjVuFile::trigger_cb(void)
{
  GP<DjVuFile> life_saver=this;
  
  DEBUG_MSG("DjVuFile::trigger_cb(): got data for '" << state.source.url << "'\n");
  DEBUG_MAKE_INDENT(3);
  
  file_size=state.source.data_pool->get_length();
  state.flags|=DATA_PRESENT;
  get_portcaster()->notify_file_flags_changed(this, DATA_PRESENT, 0);
  
  if (!are_incl_files_created())
    process_incl_chunks();
  
  bool all=true;
  GPList<DjVuFile> files_list;
  {
    GCriticalSectionLock lock(&state.includes.lock);
    files_list = state.includes.files;
  }
  for(GPosition pos=files_list;pos&&(all=files_list[pos]->is_all_data_present());++pos)
    EMPTY_LOOP;
  if (all)
  {
    DEBUG_MSG("DjVuFile::trigger_cb(): We have ALL data for '" << state.source.url << "'\n");
    state.flags|=ALL_DATA_PRESENT;
    get_portcaster()->notify_file_flags_changed(this, ALL_DATA_PRESENT, 0);
  }
}

void
DjVuFile::progress_cb(int pos, void * cl_data)
{
  DEBUG_MSG("DjVuFile::progress_cb() called\n");
  DEBUG_MAKE_INDENT(3);
  
  DjVuFile * th=(DjVuFile *) cl_data;
  
  int length=th->state.decoder.data_pool->get_length();
  if (length>0)
  {
    float progress=(float) pos/length;
    DEBUG_MSG("progress=" << progress << "\n");
    get_portcaster()->notify_decode_progress(th, progress);
  } else
  {
    DEBUG_MSG("DataPool size is still unknown => ignoring\n");
  }
}

//*****************************************************************************
//******************************** Utilities **********************************
//*****************************************************************************

void
DjVuFile::move(GMap<GURL, void *> & map, const GURL & dir_url)
// This function may block for data.
{
  if (visit_file(map, state.source.url) != AlreadyVisited)
  {
    state.source.url=GURL::UTF8(state.source.url.name(),dir_url);
    
    
    // Leave the lock here!
    GCriticalSectionLock lock(&state.includes.lock);
    for(GPosition pos=state.includes.files;pos;++pos)
      state.includes.files[pos]->move(map, dir_url);
  }
}

void
DjVuFile::move(const GURL & dir_url)
// This function may block for data.
{
  check();
  DEBUG_MSG("DjVuFile::move(): dir_url='" << dir_url << "'\n");
  DEBUG_MAKE_INDENT(3);
  
  GMap<GURL, void *> map;
  move(map, dir_url);
}

void
DjVuFile::set_name(const GUTF8String &name)
{
  DEBUG_MSG("DjVuFile::set_name(): name='" << name << "'\n");
  DEBUG_MAKE_INDENT(3);
  state.source.url=GURL::UTF8(name,state.source.url.base());
}

//*****************************************************************************
//****************************** Data routines ********************************
//*****************************************************************************

// A failed seek can leave one more chunk header than complete payloads.
// KEEP_ALL counts the header, SKIP_CHUNKS counts only completed chunks.
// Early matches must never publish a partial count as the size of the file.
static GUTF8String
scan_chunks(DjVuFile &file, const GP<DataPool> &pool, int &known_count,
            const DjVuPort::ErrorRecoveryAction &recovery,
            int index, const GUTF8String *wanted)
{
  const bool by_index = index >= 0;
  const GP<ByteStream> stream = pool->get_stream();
  const GP<IFFByteStream> input = IFFByteStream::create(stream);
  GUTF8String id, match;
  if (!input->get_chunk(id))
    {
      G_TRY { G_THROW(ByteStream::EndOfFile); }
      G_CATCH(ex) { file.report_error(ex, !wanted || recovery <= DjVuPort::SKIP_PAGES); }
      G_ENDCATCH;
    }
  int headers = 0, complete = 0;
  G_TRY
    {
      const int limit = recovery > DjVuPort::SKIP_PAGES ? known_count : -1;
      while ((limit < 0 || headers < limit) && input->get_chunk(id))
        {
          ++headers;
          if (headers-1 == index || (wanted && id == *wanted))
            {
              match = id;
              break;
            }
          input->seek_close_chunk();
          complete = headers;
        }
      if (!match.length() && known_count < 0)
        known_count = complete;
    }
  G_CATCH(ex)
    {
      if (known_count < 0)
        known_count = recovery > DjVuPort::SKIP_CHUNKS ? headers : complete;
      file.report_error(ex, recovery <= DjVuPort::SKIP_PAGES);
    }
  G_ENDCATCH;
  // Preserve the indexed reader's stream for subsequent access.
  if (!by_index)
    pool->clear_stream();
  return match;
}

int
DjVuFile::get_chunks_number(void)
{
  if (state.chunks_number < 0)
    scan_chunks(*this, state.source.data_pool, state.chunks_number,
                state.recover_errors, -1, 0);
  return state.chunks_number;
}

GUTF8String
DjVuFile::get_chunk_name(int chunk_num)
{
  if (chunk_num < 0)
    G_THROW( ERR_MSG("DjVuFile.illegal_chunk") );
  if (state.chunks_number >= 0 && chunk_num > state.chunks_number)
    G_THROW( ERR_MSG("DjVuFile.missing_chunk") );
  check();
  const GUTF8String name = scan_chunks(*this, state.source.data_pool, state.chunks_number,
                                      state.recover_errors, chunk_num, 0);
  if (!name.length())
    G_THROW( ERR_MSG("DjVuFile.missing_chunk") );
  return name;
}

bool
DjVuFile::contains_chunk(const GUTF8String &chunk_name)
{
  check();
  DEBUG_MSG("DjVuFile::contains_chunk(): url='" << state.source.url << "', chunk_name='" <<
            chunk_name << "'\n");
  DEBUG_MAKE_INDENT(3);
  return scan_chunks(*this, state.source.data_pool, state.chunks_number,
                     state.recover_errors, -1, &chunk_name).length() != 0;
}

static bool
contains_component(const GP<DataPool> &pool, ChunkFilter matches)
{
  const GP<ByteStream> str(pool->get_stream());

  GUTF8String chkid;
  const GP<IFFByteStream> giff(IFFByteStream::create(str));
  IFFByteStream &iff=*giff;
  if (!iff.get_chunk(chkid))
    G_THROW( ByteStream::EndOfFile );

  while(iff.get_chunk(chkid))
  {
    if (matches(chkid))
      return true;
    iff.close_chunk();
  }

  pool->clear_stream();
  return false;
}

bool
DjVuFile::contains_anno(void)
{
  return contains_component(state.source.data_pool, is_annotation);
}

bool
DjVuFile::contains_text(void)
{
  return contains_component(state.source.data_pool, is_text);
}

bool
DjVuFile::contains_meta(void)
{
  return contains_component(state.source.data_pool, is_meta);
}

//*****************************************************************************
//****************************** Save routines ********************************
//*****************************************************************************

static void
copy_chunks(const GP<ByteStream> &from, IFFByteStream &ostr)
{
  from->seek(0);
  const GP<IFFByteStream> giff(IFFByteStream::create(from));
  IFFByteStream &iff=*giff;
  GUTF8String chkid;
  int chksize;
  while ((chksize=iff.get_chunk(chkid)))
  {
    ostr.put_chunk(chkid);
    int ochksize=ostr.copy(*iff.get_bytestream());
    ostr.close_chunk();
    iff.seek_close_chunk();
    if(ochksize != chksize)
    {
      G_THROW( ByteStream::EndOfFile );
    }
  }
}


namespace {
// A merged component replaces the first matching chunk. If there is no
// original chunk, append it after the rest of the form.
struct SavedComponent
{
  const GP<ByteStream> &data;
  GCriticalSection &mutex;
  bool written;

  bool emit(IFFByteStream &out)
  {
    if (!data || !data->size())
      return false;
    if (!written)
      {
        written = true;
        GCriticalSectionLock lock(&mutex);
        copy_chunks(data, out);
      }
    return true;
  }
};

struct PageComponents
{
  SavedComponent annotations, text, metadata;

  bool replace(const GUTF8String &id, IFFByteStream &out)
  {
    if (is_annotation(id))
      return annotations.emit(out);
    if (is_text(id))
      return text.emit(out);
    if (is_meta(id))
      return metadata.emit(out);
    return false;
  }

  void finish(IFFByteStream &out)
  {
    if (!annotations.written)
      annotations.emit(out);
    if (!text.written)
      text.emit(out);
    if (!metadata.written)
      metadata.emit(out);
  }
};
}

static void
save_page_chunk(IFFByteStream &out, IFFByteStream &input, const GUTF8String &id,
                const GP<DjVuInfo> &info, PageComponents &components, bool skip_ndir)
{
  if (components.replace(id, out) || (id == "NDIR" && skip_ndir))
    return;
  out.put_chunk(id);
  if (is_info(id) && info)
    info->encode(*out.get_bytestream());
  else
    out.copy(*input.get_bytestream());
  out.close_chunk();
}

void
DjVuFile::add_djvu_data(IFFByteStream &ostr, GMap<GURL, void *> &map,
                        const bool included_too, const bool no_ndir)
{
  check();
  const Visit visit = visit_file(map, state.source.url);
  if (visit == AlreadyVisited)
    return;
  const bool top_level = visit == RootFile;
  PageComponents components = {{anno, state.anno_lock, false},
                               {text, state.text_lock, false},
                               {meta, state.meta_lock, false}};
  const GP<ByteStream> str(state.source.data_pool->get_stream());
  const GP<IFFByteStream> giff(IFFByteStream::create(str));
  IFFByteStream &iff = *giff;
  GUTF8String id;
  if (!iff.get_chunk(id))
    REPORT_EOF(true)
  if (top_level)
    ostr.put_chunk(id);

  int chunks = 0, last_chunk = 0;
  G_TRY
  {
    int left = state.recover_errors > SKIP_PAGES ? state.chunks_number : -1;
    while (left-- && iff.get_chunk(id))
      {
        ++chunks;
        if (included_too && id == "INCL")
          {
            GP<DjVuFile> file = process_incl_chunk(*iff.get_bytestream());
            if (file)
              {
                inherit_recovery(*file, state.recover_errors, state.verbose_eof);
                file->add_djvu_data(ostr, map, included_too, no_ndir);
              }
          }
        else
          save_page_chunk(ostr, iff, id, info, components, no_ndir || dir);
        iff.seek_close_chunk();
        last_chunk = chunks;
      }
    if (state.chunks_number < 0)
      state.chunks_number = last_chunk;
  }
  G_CATCH(ex)
  {
    report_chunk_error(*this, ex, state.chunks_number, state.recover_errors, chunks, last_chunk);
  }
  G_ENDCATCH;
  components.finish(ostr);
  if (top_level)
    ostr.close_chunk();
  state.source.data_pool->clear_stream();
}

GP<ByteStream>  
DjVuFile::get_djvu_bytestream(const bool included_too, const bool no_ndir)
{
   check();
   DEBUG_MSG("DjVuFile::get_djvu_bytestream(): creating DjVu raw file\n");
   DEBUG_MAKE_INDENT(3);
   const GP<ByteStream> pbs(ByteStream::create());
   const GP<IFFByteStream> giff=IFFByteStream::create(pbs);
   IFFByteStream &iff=*giff;
   GMap<GURL, void *> map;
   add_djvu_data(iff, map, included_too, no_ndir);
   iff.flush();
   pbs->seek(0, SEEK_SET);
   return pbs;
}

GP<DataPool>
DjVuFile::get_djvu_data(const bool included_too, const bool no_ndir)
{
  const GP<ByteStream> pbs = get_djvu_bytestream(included_too, no_ndir);
  return DataPool::create(pbs);
}

void
DjVuFile::merge_anno(ByteStream &out)
{
  // Reuse get_merged_anno(), which is better than the previous
  // implementation due to three things:
  //  1. It works even before the file is completely decoded
  //  2. It merges annotations taking into account where a child DjVuFile
  //     is included.
  //  3. It handles loops in DjVuFile's hierarchy
  
  const GP<ByteStream> str(get_merged_anno());
  if (str)
  {
    str->seek(0);
    if (out.tell())
    {
      out.write((void *) "", 1);
    }
    out.copy(*str);
  }
}

void
DjVuFile::get_text(ByteStream &out)
{
  const GP<ByteStream> str(get_text());
  if (str)
  {
    str->seek(0);
    if (out.tell())
    {
      out.write((void *) "", 1);
    }
    out.copy(*str);
  }
}

void
DjVuFile::get_meta(ByteStream &out)
{
  const GP<ByteStream> str(get_meta());
  if (str)
  {
    str->seek(0);
    if (out.tell())
    {
      out.write((void *) "", 1);
    }
    out.copy(*str);
  }
}



//****************************************************************************
//******************************* Modifying **********************************
//****************************************************************************

static GP<DataPool>
without_component(const GP<DataPool> &pool, ChunkFilter matches)
{
  const GP<ByteStream> str_in(pool->get_stream());
  const GP<ByteStream> gstr_out(ByteStream::create());

  GUTF8String chkid;
  const GP<IFFByteStream> giff_in(IFFByteStream::create(str_in));
  IFFByteStream &iff_in=*giff_in;
  if (!iff_in.get_chunk(chkid))
    G_THROW( ByteStream::EndOfFile );

  const GP<IFFByteStream> giff_out(IFFByteStream::create(gstr_out));
  IFFByteStream &iff_out=*giff_out;
  iff_out.put_chunk(chkid);

  while(iff_in.get_chunk(chkid))
  {
    if (!matches(chkid))
    {
      iff_out.put_chunk(chkid);
      iff_out.copy(*iff_in.get_bytestream());
      iff_out.close_chunk();
    }
    iff_in.close_chunk();
  }

  iff_out.close_chunk();

  gstr_out->seek(0, SEEK_SET);
  return DataPool::create(gstr_out);
}

void
DjVuFile::remove_anno(void)
{
  DEBUG_MSG("DjVuFile::remove_anno()\n");
  state.source.data_pool = without_component(state.source.data_pool, is_annotation);
  state.chunks_number = -1;
  anno = 0;
  state.flags |= MODIFIED;
  state.source.data_pool->clear_stream();
}

void
DjVuFile::remove_text(void)
{
  DEBUG_MSG("DjVuFile::remove_text()\n");
  state.source.data_pool = without_component(state.source.data_pool, is_text);
  state.chunks_number = -1;
  text = 0;
  state.flags |= MODIFIED;
  state.source.data_pool->clear_stream();
}

void
DjVuFile::remove_meta(void)
{
  DEBUG_MSG("DjVuFile::remove_meta()\n");
  state.source.data_pool = without_component(state.source.data_pool, is_meta);
  state.chunks_number = -1;
  meta = 0;
  state.flags |= MODIFIED;
  state.source.data_pool->clear_stream();
}

void
DjVuFile::rebuild_data_pool(void)
{
  state.source.data_pool=get_djvu_data(false,false);
  state.chunks_number=1;
  state.flags|=MODIFIED;
}

// Do NOT comment this function out. It's used by DjVuDocEditor to convert
// old-style DjVu documents to BUNDLED format.

GP<DataPool>
DjVuFile::unlink_file(const GP<DataPool> & data, const GUTF8String &name)
// Will process contents of data[] and remove any INCL chunk
// containing 'name'
{
  DEBUG_MSG("DjVuFile::unlink_file()\n");
  const GP<ByteStream> gstr_out(ByteStream::create());
  const GP<IFFByteStream> giff_out(IFFByteStream::create(gstr_out));
  IFFByteStream &iff_out=*giff_out;
  
  const GP<ByteStream> str_in(data->get_stream());
  const GP<IFFByteStream> giff_in(IFFByteStream::create(str_in));
  IFFByteStream &iff_in=*giff_in;
  
  int chksize;
  GUTF8String chkid;
  if (!iff_in.get_chunk(chkid)) return data;
  
  iff_out.put_chunk(chkid);
  
  while((chksize=iff_in.get_chunk(chkid)))
  {
    if (chkid=="INCL")
    {
      const GUTF8String incl_str = read_include_name(*iff_in.get_bytestream());
      if (incl_str!=name)
      {
        iff_out.put_chunk(chkid);
        iff_out.get_bytestream()->writestring(incl_str);
        iff_out.close_chunk();
      }
    } else
    {
      iff_out.put_chunk(chkid);
      char buffer[1024];
      int length;
      for(const GP<ByteStream> gbs(iff_out.get_bytestream());
        (length=iff_in.read(buffer, 1024));)
      {
        gbs->writall(buffer, length);
      }
      iff_out.close_chunk();
    }
    iff_in.close_chunk();
  }
  iff_out.close_chunk();
  iff_out.flush();
  gstr_out->seek(0, SEEK_SET);
  data->clear_stream();
  return DataPool::create(gstr_out);
}

#ifndef NEED_DECODER_ONLY
void
DjVuFile::insert_file(const GUTF8String &id, int chunk_num)
{
  DEBUG_MSG("DjVuFile::insert_file(): id='" << id << "', chunk_num="
    << chunk_num << "\n");
  DEBUG_MAKE_INDENT(3);
  
  // First: create new data
  const GP<ByteStream> str_in(state.source.data_pool->get_stream());
  const GP<IFFByteStream> giff_in(IFFByteStream::create(str_in));
  IFFByteStream &iff_in=*giff_in;
  
  const GP<ByteStream> gstr_out(ByteStream::create());
  const GP<IFFByteStream> giff_out(IFFByteStream::create(gstr_out));
  IFFByteStream &iff_out=*giff_out;
  
  int chunk_cnt=0;
  bool done=false;
  GUTF8String chkid;
  if (iff_in.get_chunk(chkid))
  {
    iff_out.put_chunk(chkid);
    int chksize;
    while((chksize=iff_in.get_chunk(chkid)))
    {
      if (chunk_cnt++==chunk_num)
      {
        iff_out.put_chunk("INCL");
        iff_out.get_bytestream()->writestring(id);
        iff_out.close_chunk();
        done=true;
      }
      iff_out.put_chunk(chkid);
      iff_out.copy(*iff_in.get_bytestream());
      iff_out.close_chunk();
      iff_in.close_chunk();
    }
    if (!done)
    {
      iff_out.put_chunk("INCL");
      iff_out.get_bytestream()->writestring(id);
      iff_out.close_chunk();
    }
    iff_out.close_chunk();
  }
  gstr_out->seek(0, SEEK_SET);
  state.source.data_pool=DataPool::create(gstr_out);
  state.chunks_number=-1;
  
  // Second: create missing DjVuFiles
  process_incl_chunks();
  
  state.flags|=MODIFIED;
  state.source.data_pool->clear_stream();
}
#endif

void
DjVuFile::unlink_file(const GUTF8String &id)
{
  DEBUG_MSG("DjVuFile::insert_file(): id='" << id << "'\n");
  DEBUG_MAKE_INDENT(3);
  
  // Remove the file from the list of included files
  {
    GURL url=DjVuPort::get_portcaster()->id_to_url(this, id);
    if (url.is_empty()) url=GURL::UTF8(id,this->state.source.url.base());
    GCriticalSectionLock lock(&state.includes.lock);
    for(GPosition pos=state.includes.files;pos;)
      if (state.includes.files[pos]->get_url()==url)
      {
        GPosition this_pos=pos;
        ++pos;
        state.includes.files.del(this_pos);
      } else ++pos;
  }
  
  // And update the data.
  const GP<ByteStream> str_in(state.source.data_pool->get_stream());
  const GP<IFFByteStream> giff_in(IFFByteStream::create(str_in));
  IFFByteStream &iff_in=*giff_in;
  
  const GP<ByteStream> gstr_out(ByteStream::create());
  const GP<IFFByteStream> giff_out(IFFByteStream::create(gstr_out));
  IFFByteStream &iff_out=*giff_out;
  
  GUTF8String chkid;
  if (iff_in.get_chunk(chkid))
  {
    iff_out.put_chunk(chkid);
    int chksize;
    while((chksize=iff_in.get_chunk(chkid)))
    {
      if (chkid!="INCL")
      {
        iff_out.put_chunk(chkid);
        iff_out.copy(*iff_in.get_bytestream());
        iff_out.close_chunk();
      } else
      {
        const GUTF8String incl_str = read_include_name(*iff_in.get_bytestream());
        if (incl_str!=id)
        {
          iff_out.put_chunk("INCL");
          iff_out.get_bytestream()->writestring(incl_str);
          iff_out.close_chunk();
        }
      }
      iff_in.close_chunk();
    }
    iff_out.close_chunk();
  }
  
  gstr_out->seek(0, SEEK_SET);
  state.source.data_pool=DataPool::create(gstr_out);
  state.chunks_number=-1;
  
  state.flags|=MODIFIED;
}

void
DjVuFile::change_info(GP<DjVuInfo> xinfo,const bool do_reset)
{
  DEBUG_MSG("DjVuFile::change_text()\n");
  // Mark this as modified
  set_modified(true);
  if(do_reset)
    reset();
  info=xinfo;
}

#ifndef NEED_DECODER_ONLY
static void
replace_text(DjVuFile &file, const GP<DjVuTXT> &txt, bool do_reset, GCriticalSection &guard)
{
  GP<DjVuText> content = DjVuText::create();
  if (file.contains_text())
    {
      const GP<ByteStream> existing = file.get_text();
      if (existing)
        content->decode(existing);
    }
  GCriticalSectionLock lock(&guard);
  file.set_modified(true);
  if (do_reset)
    file.reset();
  content->txt = txt;
  file.text = ByteStream::create();
  content->encode(file.text);
}

void
DjVuFile::change_text(GP<DjVuTXT> txt,const bool do_reset)
{
  DEBUG_MSG("DjVuFile::change_text()\n");
  replace_text(*this, txt, do_reset, state.text_lock);
}

static void
write_metadata(const GP<ByteStream> &stream, const GUTF8String &value)
{
  if (!value.length())
    return;
  const GP<IFFByteStream> iff = IFFByteStream::create(stream);
  iff->put_chunk("METz");
  {
    GP<ByteStream> compressed = BSByteStream::create(iff->get_bytestream(), 50);
    compressed->writestring(value);
  }
  iff->close_chunk();
}

void
DjVuFile::change_meta(const GUTF8String &xmeta,const bool do_reset)
{
  DEBUG_MSG("DjVuFile::change_meta()\n");
  // Mark this as modified
  set_modified(true);
  if(contains_meta())
  {
    (void)get_meta();
  }
  if(do_reset)
    reset();
  GCriticalSectionLock lock(&state.meta_lock);
  meta=ByteStream::create();
  write_metadata(meta, xmeta);
}
#endif


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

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
# pragma implementation "ddjvuapi.h"
#endif

#include <stddef.h>
#include <limits.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <locale.h>

#ifdef HAVE_NAMESPACES
namespace DJVU {
  struct ddjvu_context_s;
  struct ddjvu_job_s;
  struct ddjvu_document_s;
  struct ddjvu_page_s;
  struct ddjvu_format_s;
  struct ddjvu_message_p;
  struct ddjvu_thumbnail_p;
  struct ddjvu_runnablejob_s;
  struct ddjvu_printjob_s;
  struct ddjvu_savejob_s;
}
using namespace DJVU;
# define DJVUNS DJVU::
#else
# define DJVUNS /**/
#endif

#include "GException.h"
#include "GSmartPointer.h"
#include "GThreads.h"
#include "GContainer.h"
#include "ByteStream.h"
#include "IFFByteStream.h"
#include "BSByteStream.h"
#include "GString.h"
#include "GBitmap.h"
#include "GPixmap.h"
#include "GScaler.h"
#include "DjVuPort.h"
#include "DataPool.h"
#include "DjVuInfo.h"
#include "IW44Image.h"
#include "DjVuImage.h"
#include "DjVuFileCache.h"
#include "DjVuDocument.h"
#include "DjVuDumpHelper.h"
#include "DjVuMessageLite.h"
#include "DjVuMessage.h"
#include "DjVmNav.h"
#include "DjVuText.h"
#include "DjVuAnno.h"
#include "TextCodec.h"
#include "DjVuToPS.h"
#include "PageRange.h"
#include "DjVmDir.h"
#include "DjVmDir0.h"
#include "DjVuNavDir.h"
#include "DjVmDoc.h"


#include "miniexp.h"
#include "ddjvuapi.h"


// ----------------------------------------
// Private structures


struct DJVUNS ddjvu_message_p : public GPEnabled
{
  GNativeString tmp1;
  GNativeString tmp2;
  ddjvu_message_t p;
  ddjvu_message_p() { memset(&p, 0, sizeof(p)); }
};

struct DJVUNS ddjvu_thumbnail_p : public GPEnabled
{
  ddjvu_document_t *document;
  int pagenum;
  GTArray<char> data;
  GP<DataPool> pool;
  static void callback(void *);
}; 


// ----------------------------------------
// Context, Jobs, Document, Pages


struct DJVUNS ddjvu_context_s : public GPEnabled
{
  GMonitor monitor;
  GP<DjVuFileCache> cache;
  GPList<ddjvu_message_p> mlist;
  GP<ddjvu_message_p> mpeeked;
  int uniqueid;
  ddjvu_message_callback_t callbackfun;
  void *callbackarg;
};

struct DJVUNS ddjvu_job_s : public DjVuPort
{
  GMonitor monitor;
  void *userdata;
  GP<ddjvu_context_s> myctx;
  GP<ddjvu_document_s> mydoc;
  bool released;
  ddjvu_job_s();
  // virtual port functions:
  bool inherits(const GUTF8String&) const override;
  bool notify_error(const DjVuPort*, const GUTF8String&) override;
  bool notify_status(const DjVuPort*, const GUTF8String&) override;
  // default implementation of virtual job functions:
  virtual ddjvu_status_t status() {return DDJVU_JOB_NOTSTARTED;}
  virtual void release() {}
  virtual void stop() {}
};

// Both indexes refer to the same set of streams. Stream zero can be
// written by the caller before the decoder requests its URL.
struct DocumentStreams
{
  GPMap<int,DataPool> pools;
  GMap<GUTF8String,int> names;
};

// Preserve the original storage order, including the lifetime of the
// protected expressions. The job still owns the monitor guarding this state.
struct DocumentState
{
#if defined(__MINGW32__) && defined(__clang__)
  // Keep the original DLL constructor on ddjvu_document_s. Without
  // inlining, LLVM-MinGW emits the constructor of its private state instead.
  __attribute__((always_inline)) DocumentState() = default;
#endif
  GP<DjVuDocument> doc;
  DocumentStreams input;
  GPMap<int,ddjvu_thumbnail_p> thumbnails;
  int streamid = -1;
  bool fileflag = false;
  bool urlflag = false;
  bool docinfoflag = false;
  bool pageinfoflag = false;
  minivar_t protect;

  bool active() const { return doc != 0; }
};

struct DJVUNS ddjvu_document_s : public ddjvu_job_s
{
  DocumentState state;
  // virtual job functions:
  ddjvu_status_t status() override;
  void release() override;
  // virtual port functions:
  bool inherits(const GUTF8String&) const override;
  bool notify_error(const DjVuPort*, const GUTF8String&) override;
  bool notify_status(const DjVuPort*, const GUTF8String&) override;
  void notify_doc_flags_changed(const DjVuDocument*, long, long) override;
  GP<DataPool> request_data(const DjVuPort*, const GURL&) override;
  static void callback(void *);
  bool want_pageinfo(void);
};

struct DJVUNS ddjvu_page_s : public ddjvu_job_s
{
  GP<DjVuImage> img;
  ddjvu_job_t *job;
  bool pageinfoflag;            // was the first m_pageinfo sent?
  bool pagedoneflag;            // was the final m_pageinfo sent?
  // virtual job functions:
  ddjvu_status_t status() override;
  void release() override;
  // virtual port functions:
  bool inherits(const GUTF8String&) const override;
  bool notify_error(const DjVuPort*, const GUTF8String&) override;
  bool notify_status(const DjVuPort*, const GUTF8String&) override;
  void notify_file_flags_changed(const DjVuFile*, long, long) override;
  void notify_relayout(const class DjVuImage*) override;
  void notify_redisplay(const class DjVuImage*) override;
  void notify_chunk_done(const DjVuPort*, const GUTF8String &) override;
  void sendmessages();
};


// ----------------------------------------
// Helpers


// Hack to increment counter
static void 
ref(GPEnabled *p)
{
  GPBase n(p);
  char *gn = (char*)&n;
  *(GPEnabled**)gn = 0;
  n.assign(0);
}

// Hack to decrement counter
static void 
unref(GPEnabled *p)
{
  GPBase n;
  char *gn = (char*)&n;
  *(GPEnabled**)gn = p;
  n.assign(0);
}

// Allocate strings
static char *
xstr(const char *s)
{
  int l = strlen(s);
  char *p = (char*)malloc(l + 1);
  if (p) 
    {
      strcpy(p, s);
      p[l] = 0;
    }
  return p;
}

// Allocate strings
static char *
xstr(const GNativeString &n)
{
  return xstr( (const char*) n );
}

// Allocate strings
static char *
xstr(const GUTF8String &u)
{
  GNativeString n(u);
  return xstr( n );
}

// Fill a message head
static ddjvu_message_any_t 
xhead(ddjvu_message_tag_t tag,
      ddjvu_context_t *context)
{
  ddjvu_message_any_t any;
  any.tag = tag;
  any.context = context;
  any.document = 0;
  any.page = 0;
  any.job = 0;
  return any;
}
static ddjvu_message_any_t 
xhead(ddjvu_message_tag_t tag,
      ddjvu_job_t *job)
{
  ddjvu_message_any_t any;
  any.tag = tag;
  any.context = job->myctx;
  any.document = job->mydoc;
  any.page = 0;
  any.job = job;
  return any;
}
static ddjvu_message_any_t 
xhead(ddjvu_message_tag_t tag,
      ddjvu_document_t *document)
{
  ddjvu_message_any_t any;
  any.tag = tag;
  any.context = document->myctx;
  any.document = document;
  any.page = 0;
  any.job = document;
  return any;
}
static ddjvu_message_any_t 
xhead(ddjvu_message_tag_t tag,
      ddjvu_page_t *page)
{
  ddjvu_message_any_t any;
  any.tag = tag;
  any.context = page->myctx;
  any.document = page->mydoc;
  any.page = page;
  any.job = page->job;
  return any;
}


// ----------------------------------------
// Version

const char*
ddjvu_get_version_string(void)
{
#ifdef DJVULIBRE_VERSION
  return "DjVuLibre-" DJVULIBRE_VERSION;
#else
  return "DjVuLibre";
#endif
}

int
ddjvu_code_get_version(void)
{
  return DJVUVERSION;
}




// ----------------------------------------
// Context


ddjvu_context_t *
ddjvu_context_create(const char *programname)
{
  ddjvu_context_t *ctx = 0;
  G_TRY
    {
#ifdef LC_ALL
      setlocale(LC_ALL,"");
# ifdef LC_NUMERIC
      setlocale(LC_NUMERIC, "C");
# endif
#endif
      if (programname)
        djvu_programname(programname);
      DjVuMessage::use_language();
      DjVuMessageLite::create();
      ctx = new ddjvu_context_s;
      ref(ctx);
      ctx->uniqueid = 0;
      ctx->callbackfun = 0;
      ctx->callbackarg = 0;
      ctx->cache = DjVuFileCache::create();
    }
  G_CATCH_ALL
    {
      if (ctx)
        unref(ctx);
      ctx = 0;
    }
  G_ENDCATCH;
  return ctx;
}

void 
ddjvu_context_release(ddjvu_context_t *ctx)
{
  G_TRY
    {
      if (ctx)
        unref(ctx);
    }
  G_CATCH_ALL
    {
    }
  G_ENDCATCH;
}


// ----------------------------------------
// Message helpers


// post a new message
static void
msg_push(const ddjvu_message_any_t &head,
         GP<ddjvu_message_p> msg = 0)
{
  ddjvu_context_t *ctx = head.context;
  if (! msg) 
    msg = new ddjvu_message_p;
  msg->p.m_any = head; 
  GMonitorLock lock(&ctx->monitor);
  if ((head.document && head.document->released) ||
      (head.page && head.page->released) ||
      (head.job && head.job->released) )
    return;
  if (ctx->callbackfun) 
    (*ctx->callbackfun)(ctx, ctx->callbackarg);
  ctx->mlist.append(msg);
  ctx->monitor.broadcast();
}

static void
msg_push_nothrow(const ddjvu_message_any_t &head,
                 GP<ddjvu_message_p> msg = 0)
{
  G_TRY
    {
      msg_push(head, msg);
    }
  G_CATCH_ALL
    {
    }
  G_ENDCATCH;
}

// prepare error message from string
static GP<ddjvu_message_p>
msg_prep_error(GUTF8String message,
               const char *function=0, 
               const char *filename=0, 
               int lineno=0)
{
  GP<ddjvu_message_p> p = new ddjvu_message_p;
  p->p.m_error.message = 0;
  p->p.m_error.function = function;
  p->p.m_error.filename = filename;
  p->p.m_error.lineno = lineno;
  G_TRY 
    { 
      p->tmp1 = DjVuMessageLite::LookUpUTF8(message);
      p->p.m_error.message = (const char*)(p->tmp1);
    }
  G_CATCH_ALL 
    {
    } 
  G_ENDCATCH;
  return p;
}

// prepare error message from exception
static GP<ddjvu_message_p>
msg_prep_error(const GException &ex,
               const char *function=0, 
               const char *filename=0, 
               int lineno=0)
{
  GP<ddjvu_message_p> p = new ddjvu_message_p;
  p->p.m_error.message = 0;
  p->p.m_error.function = function;
  p->p.m_error.filename = filename;
  p->p.m_error.lineno = lineno;
  G_TRY 
    { 
      p->tmp1 = DjVuMessageLite::LookUpUTF8(ex.get_cause());
      p->p.m_error.message = (const char*)(p->tmp1);
      p->p.m_error.function = ex.get_function();
      p->p.m_error.filename = ex.get_file();
      p->p.m_error.lineno = ex.get_line();
    }
  G_CATCH_ALL 
    {
    } 
  G_ENDCATCH;
  return p;
}

// prepare status message
static GP<ddjvu_message_p>
msg_prep_info(GUTF8String message)
{
  GP<ddjvu_message_p> p = new ddjvu_message_p;
  p->tmp1 = DjVuMessageLite::LookUpUTF8(message); // i18n nonsense!
  p->p.m_info.message = (const char*)(p->tmp1);
  return p;
}

// ----------------------------------------


#ifdef __GNUG__
# define ERROR1(x, m) \
    msg_push_nothrow(xhead(DDJVU_ERROR,x),\
                     msg_prep_error(m,__func__,__FILE__,__LINE__))
#else
# define ERROR1(x, m) \
    msg_push_nothrow(xhead(DDJVU_ERROR,x),\
                     msg_prep_error(m,0,__FILE__,__LINE__))
#endif


// ----------------------------------------
// Cache

void
ddjvu_cache_set_size(ddjvu_context_t *ctx,
                     unsigned long cachesize)
{
  G_TRY
    {
      GMonitorLock lock(&ctx->monitor);
      if (ctx->cache && cachesize>0)
        ctx->cache->set_max_size(cachesize);
    }
  G_CATCH(ex) 
    {
      ERROR1(ctx, ex);
    }
  G_ENDCATCH;
}

DDJVUAPI unsigned long
ddjvu_cache_get_size(ddjvu_context_t *ctx)
{
  G_TRY
    {
      GMonitorLock lock(&ctx->monitor);
      if (ctx->cache)
        return ctx->cache->get_max_size();
    }
  G_CATCH(ex) 
    { 
      ERROR1(ctx, ex);
    }
  G_ENDCATCH;
  return 0;
}

void
ddjvu_cache_clear(ddjvu_context_t *ctx)
{
  G_TRY
    {
      GMonitorLock lock(&ctx->monitor);
      DataPool::close_all();
      if (ctx->cache)
      {
        ctx->cache->clear();
        return;
      }
    }
  G_CATCH(ex)
    {
      ERROR1(ctx, ex);
    }
  G_ENDCATCH;
 }


// Keep the concrete source type until xhead selects the document, page
// or job header. Converting a page to a job here would lose m_any.page.
template<class Source>
static bool
post_error(Source *source, const GUTF8String &message)
{
  msg_push(xhead(DDJVU_ERROR, source), msg_prep_error(message));
  return true;
}

template<class Source>
static bool
post_info(Source *source, const GUTF8String &message)
{
  msg_push(xhead(DDJVU_INFO, source), msg_prep_info(message));
  return true;
}


// ----------------------------------------
// Jobs

ddjvu_job_s::ddjvu_job_s()
  : userdata(0), released(false)
{
}

bool
ddjvu_job_s::inherits(const GUTF8String &classname) const
{
  return (classname == "ddjvu_job_s") 
    || DjVuPort::inherits(classname);
}

bool 
ddjvu_job_s::notify_error(const DjVuPort *, const GUTF8String &m)
{
  return post_error(this, m);
}

bool 
ddjvu_job_s::notify_status(const DjVuPort *p, const GUTF8String &m)
{
  return post_info(this, m);
}

void
ddjvu_job_release(ddjvu_job_t *job)
{
  G_TRY
    {
      if (!job)
        return;
      job->release();
      job->userdata = 0;
      job->released = true;
      // clean all messages
      ddjvu_context_t *ctx = job->myctx;
      if (ctx)
        {
          GMonitorLock lock(&ctx->monitor);
          GPosition p = ctx->mlist;
          while (p) 
            {
              GPosition s = p; ++p;
              if (ctx->mlist[s]->p.m_any.job == job ||
                  ctx->mlist[s]->p.m_any.document == job ||
                  ctx->mlist[s]->p.m_any.page == job )
                ctx->mlist.del(s);
            }
          // cleanup pointers in current message as well.
          if (ctx->mpeeked)
            {
              ddjvu_message_t *m = &ctx->mpeeked->p;
              if (m->m_any.job == job)       
                m->m_any.job = 0;
              if (m->m_any.document == job)
                m->m_any.document = 0;
              if (m->m_any.page == job)
                m->m_any.page = 0;
            }
        }
      // decrement reference counter
      unref(job);
    }
  G_CATCH_ALL
    {
    }
  G_ENDCATCH;
}

ddjvu_status_t
ddjvu_job_status(ddjvu_job_t *job)
{
  G_TRY
    {
      if (! job)
        return DDJVU_JOB_NOTSTARTED;
      return job->status();
    }
  G_CATCH(ex)
    {
      ERROR1(job, ex);
    }
  G_ENDCATCH;
  return DDJVU_JOB_FAILED;
}

void
ddjvu_job_stop(ddjvu_job_t *job)
{
  G_TRY
    {
      if (job)
        job->stop();
    }
  G_CATCH(ex)
    {
      ERROR1(job, ex);
    }
  G_ENDCATCH;
}

void
ddjvu_job_set_user_data(ddjvu_job_t *job, void *userdata)
{
  if (job)
    job->userdata = userdata;
}

void *
ddjvu_job_get_user_data(ddjvu_job_t *job)
{
  if (job)
    return job->userdata;
  return 0;
}


// ----------------------------------------
// Message queue


ddjvu_message_t *
ddjvu_message_peek(ddjvu_context_t *ctx)
{
  G_TRY
    {
      GMonitorLock lock(&ctx->monitor);
      if (ctx->mpeeked)
        return &ctx->mpeeked->p;        
      if (! ctx->mlist.size())
        ctx->monitor.wait(0);
      GPosition p = ctx->mlist;
      if (! p)
        return 0;
      ctx->mpeeked = ctx->mlist[p];
      ctx->mlist.del(p);
      return &ctx->mpeeked->p;
    }
  G_CATCH_ALL
    {
    }
  G_ENDCATCH;
  return 0;
}

ddjvu_message_t *
ddjvu_message_wait(ddjvu_context_t *ctx)
{
  G_TRY
    {
      GMonitorLock lock(&ctx->monitor);
      if (ctx->mpeeked)
        return &ctx->mpeeked->p;        
      while (! ctx->mlist.size())
        ctx->monitor.wait();
      GPosition p = ctx->mlist;
      if (! p)
        return 0;
      ctx->mpeeked = ctx->mlist[p];
      ctx->mlist.del(p);
      return &ctx->mpeeked->p;        
    }
  G_CATCH_ALL
    {
    }
  G_ENDCATCH;
  return 0;
}

void
ddjvu_message_pop(ddjvu_context_t *ctx)
{
  G_TRY
    {
      GMonitorLock lock(&ctx->monitor);
      ctx->mpeeked = 0;
    }
  G_CATCH_ALL
    {
    }
  G_ENDCATCH;
}

void
ddjvu_message_set_callback(ddjvu_context_t *ctx,
                           ddjvu_message_callback_t callback,
                           void *closure)
{
  GMonitorLock lock(&ctx->monitor);
  ctx->callbackfun = callback;
  ctx->callbackarg = closure;
}


// ----------------------------------------
// Document callbacks


static void
detach_thumbnails(GPMap<int,ddjvu_thumbnail_p> &thumbnails)
{
  for (GPosition p=thumbnails; p; ++p)
    {
      ddjvu_thumbnail_p *thumb = thumbnails[p];
      if (thumb->pool)
        thumb->pool->del_trigger(ddjvu_thumbnail_p::callback, thumb);
    }
}

static void
detach_streams(DocumentStreams &input, ddjvu_document_t *owner)
{
  for (GPosition p=input.pools; p; ++p)
    {
      GP<DataPool> pool = input.pools[p];
      if (pool)
        pool->del_trigger(ddjvu_document_s::callback, owner);
      if (pool && !pool->is_eof())
        pool->stop();
    }
}

static void
close_document(ddjvu_document_t &job, DocumentState &state)
{
  GMonitorLock lock(&job.monitor);
  state.doc = 0;
  detach_thumbnails(state.thumbnails);
  detach_streams(state.input, &job);
}

void
ddjvu_document_s::release()
{
  close_document(*this, state);
}

static ddjvu_status_t
document_status(const DocumentState &state)
{
  if (!state.doc)
    return DDJVU_JOB_NOTSTARTED;
  long flags = state.doc->get_doc_flags();
  if (flags & DjVuDocument::DOC_INIT_OK)
    return DDJVU_JOB_OK;
  else if (flags & DjVuDocument::DOC_INIT_FAILED)
    return DDJVU_JOB_FAILED;
  return DDJVU_JOB_STARTED;
}

ddjvu_status_t
ddjvu_document_s::status()
{
  return document_status(state);
}

// A direct job subclass adds its own port name before asking the base
// class. Qualify the base call to avoid virtual dispatch back to the job.
static bool
matches_job(const ddjvu_job_s &job, const GUTF8String &name, const char *type)
{
  return name == type || job.ddjvu_job_s::inherits(name);
}

bool
ddjvu_document_s::inherits(const GUTF8String &classname) const
{
  return matches_job(*this, classname, "ddjvu_document_s");
}

bool 
ddjvu_document_s::notify_error(const DjVuPort *, const GUTF8String &m)
{
  if (!state.active()) return false;
  return post_error(this, m);
}
 
bool 
ddjvu_document_s::notify_status(const DjVuPort *p, const GUTF8String &m)
{
  if (!state.active()) return false;
  return post_info(this, m);
}

static void
post_document_event(ddjvu_document_t *owner, ddjvu_message_tag_t event)
{
  msg_push(xhead(event, owner));
}

static void
publish_document_status(ddjvu_document_t &owner, DocumentState &state)
{
  GMonitorLock lock(&owner.monitor);
  if (state.docinfoflag || !state.active())
    return;
  const ddjvu_status_t status = document_status(state);
  if (status == DDJVU_JOB_OK || status == DDJVU_JOB_FAILED)
    {
      post_document_event(&owner, DDJVU_DOCINFO);
      state.docinfoflag = true;
    }
}

void
ddjvu_document_s::notify_doc_flags_changed(const DjVuDocument *, long, long)
{
  publish_document_status(*this, state);
}

void
ddjvu_document_s::callback(void *arg)
{
  ddjvu_document_t *owner = static_cast<ddjvu_document_t *>(arg);
  if (owner && owner->state.pageinfoflag && !owner->state.fileflag)
    post_document_event(owner, DDJVU_PAGEINFO);
}

static void
post_stream_request(ddjvu_document_t *owner, int id,
                    const GUTF8String &name, const GURL *url)
{
  GP<ddjvu_message_p> message = new ddjvu_message_p;
  auto &request = message->p.m_newstream;
  request.streamid = id;
  message->tmp1 = name;
  request.name = (const char*)message->tmp1;
  request.url = 0;
  if (url)
    {
      message->tmp2 = (const char*)url->get_string();
      request.url = (const char*)message->tmp2;
    }
  msg_push(xhead(DDJVU_NEWSTREAM, owner), message);
}

// Check for an existing stream and register a new one under the same lock.
// A local file never sends a stream request to the C caller.
static GP<DataPool>
open_document_stream(ddjvu_document_t &owner, DocumentState &state, const GURL &url)
{
  // Preserve the original bytes of the component name.
  GUTF8String name = (const char*)url.fname();
  GMonitorLock lock(&owner.monitor);
  DocumentStreams &input = state.input;
  if (input.names.contains(name))
    return input.pools[input.names[name]];
  if (!state.active())
    return 0;
  if (state.fileflag)
    return url.is_local_file_url() ? DataPool::create(url) : GP<DataPool>();

  const int id = ++state.streamid;
  if (id > 0)
    input.pools[id] = DataPool::create();
  GP<DataPool> pool = input.pools[id];
  input.names[name] = id;
  pool->add_trigger(-1, ddjvu_document_s::callback, &owner);
  post_stream_request(&owner, id, name, state.urlflag ? &url : 0);
  return pool;
}

GP<DataPool>
ddjvu_document_s::request_data(const DjVuPort *, const GURL &url)
{
  return open_document_stream(*this, state, url);
}

// Hold a reference across I/O but never hold the job lock while writing.
static GP<DataPool>
find_document_stream(ddjvu_document_t *owner, int id)
{
  GMonitorLock lock(&owner->monitor);
  GPMap<int,DataPool> &pools = owner->state.input.pools;
  GPosition p = pools.contains(id);
  return p ? pools[p] : GP<DataPool>();
}


// Both DIRM and DIR0 describe byte ranges within stream zero. Avoid
// callbacks for components that have already arrived.
template<class Directory, class Lookup>
static void
watch_components(DataPool &pool, ddjvu_document_t *document,
                 const GP<Directory> &dir, Lookup lookup)
{
  if (dir)
    for (int i=0; i<dir->get_files_num(); ++i)
      {
        const auto file=lookup(*dir, i);
        if (!pool.has_data(file->offset, file->size))
          pool.add_trigger(file->offset, file->size, ddjvu_document_s::callback, document);
      }
}

static void
watch_document_pages(ddjvu_document_t *owner, DocumentState &state)
{
  DjVuDocument &doc = *state.doc;
  const int type = doc.get_doc_type();
  if (type != DjVuDocument::BUNDLED && type != DjVuDocument::OLD_BUNDLED)
    return;
  GP<DataPool> pool = find_document_stream(owner, 0);
  if (!pool)
    return;
  if (type == DjVuDocument::BUNDLED)
    watch_components(*pool, owner, doc.get_djvm_dir(),
                     [](DjVmDir &dir, int i) { return dir.pos_to_file(i); });
  else
    watch_components(*pool, owner, doc.get_djvm_dir0(),
                     [](DjVmDir0 &dir, int i) { return dir.get_file(i); });
}

bool
ddjvu_document_s::want_pageinfo()
{
  if (state.active() && state.docinfoflag && !state.pageinfoflag)
    {
      state.pageinfoflag = true;
      watch_document_pages(this, state);
    }
  return state.pageinfoflag;
}


// ----------------------------------------
// Documents


ddjvu_document_t *
ddjvu_document_create(ddjvu_context_t *ctx,
                      const char *url,
                      int cache)
{
  ddjvu_document_t *d = 0;
  G_TRY
    {
      DjVuFileCache *xcache = ctx->cache;
      if (! cache) xcache = 0;
      d = new ddjvu_document_s;
      ref(d);
      GMonitorLock lock(&d->monitor);
      d->state.input.pools[0] = DataPool::create();
      d->myctx = ctx;
      d->mydoc = 0;
      d->state.doc = DjVuDocument::create_noinit();
      if (url)
        {
          GURL gurl = GUTF8String(url);
          gurl.clear_djvu_cgi_arguments();
          d->state.urlflag = true;
          d->state.doc->start_init(gurl, d, xcache);
        }
      else
        {
          GUTF8String s;
          s.format("ddjvu:///doc%d/index.djvu", ++(ctx->uniqueid));;
          GURL gurl = s;
          d->state.doc->start_init(gurl, d, xcache);
        }
    }
  G_CATCH(ex)
    {
      if (d) 
        unref(d);
      d = 0;
      ERROR1(ctx, ex);
    }
  G_ENDCATCH;
  return d;
}

static ddjvu_document_t *
ddjvu_document_create_by_filename_imp(ddjvu_context_t *ctx,
                                      const char *filename,
                                      int cache, int utf8)
{
  ddjvu_document_t *d = 0;
  G_TRY
    {
      DjVuFileCache *xcache = ctx->cache;
      if (! cache) xcache = 0;
      GURL gurl;
      if (utf8) 
        gurl = GURL::Filename::UTF8(filename);
      else
        gurl = GURL::Filename::Native(filename);
      d = new ddjvu_document_s;
      ref(d);
      GMonitorLock lock(&d->monitor);
      d->state.fileflag = true;
      d->myctx = ctx;
      d->mydoc = 0;
      d->state.doc = DjVuDocument::create_noinit();
      d->state.doc->start_init(gurl, d, xcache);
    }
  G_CATCH(ex)
    {
      if (d)
        unref(d);
      d = 0;
      ERROR1(ctx, ex);
    }
  G_ENDCATCH;
  return d;
}

ddjvu_document_t *
ddjvu_document_create_by_filename(ddjvu_context_t *ctx,
                                  const char *filename,
                                  int cache)
{
  return ddjvu_document_create_by_filename_imp(ctx,filename,cache,0);
}

ddjvu_document_t *
ddjvu_document_create_by_filename_utf8(ddjvu_context_t *ctx,
                                       const char *filename,
                                       int cache)
{
  return ddjvu_document_create_by_filename_imp(ctx,filename,cache,1);
}

ddjvu_job_t *
ddjvu_document_job(ddjvu_document_t *document)
{
  return document;
}


// ----------------------------------------
// Streams


void
ddjvu_stream_write(ddjvu_document_t *doc,
                   int streamid,
                   const char *data,
                   unsigned long datalen )
{
  G_TRY
    {
      GP<DataPool> pool = find_document_stream(doc, streamid);
      if (! pool)
        G_THROW("Unknown stream ID");
      if (datalen > 0)
        pool->add_data(data, datalen);
    }
  G_CATCH(ex)
    {
      ERROR1(doc,ex);
    }
  G_ENDCATCH;
}

void
ddjvu_stream_close(ddjvu_document_t *doc,
                   int streamid,
                   int stop )
{
  G_TRY
    {
      GP<DataPool> pool = find_document_stream(doc, streamid);
      if (! pool)
        G_THROW("Unknown stream ID");
      if (stop)
        pool->stop(true);
      pool->set_eof();
    }
  G_CATCH(ex)
    {
      ERROR1(doc, ex);
    }
  G_ENDCATCH;
}


// ----------------------------------------
// Document queries


ddjvu_document_type_t
ddjvu_document_get_type(ddjvu_document_t *document)
{
  G_TRY
    {
      DjVuDocument *doc = document->state.doc;
      if (doc)
        {
          switch (doc->get_doc_type())
            {
            case DjVuDocument::OLD_BUNDLED:
              return DDJVU_DOCTYPE_OLD_BUNDLED;
            case DjVuDocument::OLD_INDEXED:
              return DDJVU_DOCTYPE_OLD_INDEXED;
            case DjVuDocument::BUNDLED:
              return DDJVU_DOCTYPE_BUNDLED;
            case DjVuDocument::INDIRECT:
              return DDJVU_DOCTYPE_INDIRECT;
            case DjVuDocument::SINGLE_PAGE:
              return DDJVU_DOCTYPE_SINGLEPAGE;
            default:
              break;
            }
        }
    }
  G_CATCH(ex)
    {
      ERROR1(document,ex);
    }
  G_ENDCATCH;
  return DDJVU_DOCTYPE_UNKNOWN;
}


int
ddjvu_document_get_pagenum(ddjvu_document_t *document)
{
  G_TRY
    {
      DjVuDocument *doc = document->state.doc;
      if (doc)
        return doc->get_pages_num();
    }
  G_CATCH(ex)
    {
      ERROR1(document,ex);
    }
  G_ENDCATCH;
  return 1;
}


int
ddjvu_document_get_filenum(ddjvu_document_t *document)
{
  G_TRY
    {
      DjVuDocument *doc = document->state.doc;
      if (! (doc && doc->is_init_ok()))
        return 0;
      int doc_type = doc->get_doc_type();
      if (doc_type == DjVuDocument::BUNDLED ||
          doc_type == DjVuDocument::INDIRECT )
        {
          GP<DjVmDir> dir = doc->get_djvm_dir();
          return dir->get_files_num();
        }
      else if (doc_type == DjVuDocument::OLD_BUNDLED)
        {
          GP<DjVmDir0> dir0 = doc->get_djvm_dir0();
          return dir0->get_files_num();
        }
      else 
        return doc->get_pages_num();
    }
  G_CATCH(ex)
    {
      ERROR1(document,ex);
    }
  G_ENDCATCH;
  return 0;
}


#undef ddjvu_document_get_fileinfo

extern "C" DDJVUAPI ddjvu_status_t
ddjvu_document_get_fileinfo(ddjvu_document_t *d, int f, ddjvu_fileinfo_t *i);

ddjvu_status_t
ddjvu_document_get_fileinfo(ddjvu_document_t *d, int f, ddjvu_fileinfo_t *i)
{
  // for binary backward compatibility with ddjvuapi=17
  struct info17_s { char t; int p,s; const char *d, *n, *l; };
  return ddjvu_document_get_fileinfo_imp(d,f,i,sizeof(info17_s));
}

// Component names are borrowed from the document directory. Only pages
// have a logical page number, even when other entries precede them.
static void
directory_file_info(DjVmDir &dir, int fileno, ddjvu_fileinfo_t &info)
{
  GP<DjVmDir::File> file = dir.pos_to_file(fileno, &info.pageno);
  if (!file)
    G_THROW("Illegal file number");
  if (file->is_page())
    info.type = 'P';
  else
    {
      info.pageno = -1;
      info.type = file->is_thumbnails() ? 'T' : file->is_shared_anno() ? 'S' : 'I';
    }
  info.size = file->size;
  info.id = file->get_load_name();
  info.name = file->get_save_name();
  info.title = file->get_title();
}

ddjvu_status_t
ddjvu_document_get_fileinfo_imp(ddjvu_document_t *document, int fileno, 
                                ddjvu_fileinfo_t *info, 
                                unsigned int infosz )
{
  G_TRY
    {
      ddjvu_fileinfo_t myinfo;
      memset(info, 0, infosz);
      if (infosz > sizeof(myinfo))
        return DDJVU_JOB_FAILED;
      DjVuDocument *doc = document->state.doc;
      if (! doc)
        return DDJVU_JOB_NOTSTARTED;
      if (! doc->is_init_ok())
        return document->status();
      int type = doc->get_doc_type();
      if ( type == DjVuDocument::BUNDLED ||
           type == DjVuDocument::INDIRECT )
        {
          directory_file_info(*doc->get_djvm_dir(), fileno, myinfo);
          memcpy(info, &myinfo, infosz);
          return DDJVU_JOB_OK;
        }
      else if (type == DjVuDocument::OLD_BUNDLED)
        {
          GP<DjVmDir0> dir0 = doc->get_djvm_dir0();
          GP<DjVuNavDir> nav = doc->get_nav_dir();
          GP<DjVmDir0::FileRec> frec = dir0->get_file(fileno);
          if (! frec)
            G_THROW("Illegal file number");
          myinfo.size = frec->size;
          myinfo.id = (const char*) frec->name;
          myinfo.name = myinfo.title = myinfo.id;
          if (! nav)
            return DDJVU_JOB_STARTED;
          else if (nav->name_to_page(frec->name) >= 0)
            myinfo.type = 'P';
          else
            myinfo.type = 'I';
          memcpy(info, &myinfo, infosz);
          return DDJVU_JOB_OK;
        }
      else 
        {
          if (fileno<0 || fileno>=doc->get_pages_num())
            G_THROW("Illegal file number");
          myinfo.type = 'P';
          myinfo.pageno = fileno;
          myinfo.size = -1;
          GP<DjVuNavDir> nav = doc->get_nav_dir();
          myinfo.id = (nav) ? (const char *) nav->page_to_name(fileno) : 0;
          myinfo.name = myinfo.title = myinfo.id;
          GP<DjVuFile> file = doc->get_djvu_file(fileno, true);
          GP<DataPool> pool; 
          if (file) 
            pool = file->get_init_data_pool();
          if (pool)
            myinfo.size = pool->get_length();
          memcpy(info, &myinfo, infosz);
          return DDJVU_JOB_OK;
        }
    }
  G_CATCH(ex)
    {
      ERROR1(document,ex);
    }
  G_ENDCATCH;
  return DDJVU_JOB_FAILED;
}


int
ddjvu_document_search_pageno(ddjvu_document_t *document, const char *name)
{
  G_TRY
    {
      DjVuDocument *doc = document->state.doc;
      if (! (doc && doc->is_init_ok()))
        return -1;
      GP<DjVmDir> dir = doc->get_djvm_dir();
      if (! dir)
        return 0;
      GP<DjVmDir::File> file;
      if (! (file = dir->id_to_file(GUTF8String(name))))
        if (! (file = dir->name_to_file(GUTF8String(name))))
          if (! (file = dir->title_to_file(GUTF8String(name))))
            {
              char *edata=0;
              long int p = strtol(name, &edata, 10);
              if (edata!=name && !*edata && p>=1)
                file = dir->page_to_file(p-1);
            }
      if (file)
        {
          int pageno = -1;
          int fileno = dir->get_file_pos(file);
          if (dir->pos_to_file(fileno, &pageno))
            return pageno;
        }
    }
  G_CATCH(ex)
    {
      ERROR1(document,ex);
    }
  G_ENDCATCH;
  return -1;
}



int 
ddjvu_document_check_pagedata(ddjvu_document_t *document, int pageno)
{
  G_TRY
    {
      document->want_pageinfo();
      DjVuDocument *doc = document->state.doc;
      if (doc && doc->is_init_ok())
        {
          bool dontcreate = false;
          if (doc->get_doc_type() == DjVuDocument::INDIRECT ||
              doc->get_doc_type() == DjVuDocument::OLD_INDEXED )
            {
              dontcreate = true;
              GURL url = doc->page_to_url(pageno);
              if (! url.is_empty())
                {
                  GUTF8String name = (const char*)url.fname();
                  GMonitorLock lock(&document->monitor);
                  if (document->state.input.names.contains(name))
                    dontcreate = false;
                }
            }
          GP<DjVuFile> file = doc->get_djvu_file(pageno, dontcreate);
          if (file && file->is_data_present())
            return 1;
        }
    }
  G_CATCH(ex)
    {
      ERROR1(document,ex);
    }
  G_ENDCATCH;
  return 0;
}


#undef ddjvu_document_get_pageinfo

extern "C" DDJVUAPI ddjvu_status_t
ddjvu_document_get_pageinfo(ddjvu_document_t *d, int p, ddjvu_pageinfo_t *i);

ddjvu_status_t
ddjvu_document_get_pageinfo(ddjvu_document_t *d, int p, ddjvu_pageinfo_t *i)
{
  // for binary backward compatibility with ddjvuapi<=17
  struct info17_s { int w; int h; int d; };
  return ddjvu_document_get_pageinfo_imp(d,p,i,sizeof(struct info17_s));
}

static bool
read_djvu_info(IFFByteStream &iff, ddjvu_pageinfo_t &result)
{
  GUTF8String id;
  while (iff.get_chunk(id) && id != "INFO")
    iff.close_chunk();
  if (id != "INFO")
    return false;
  GP<ByteStream> bytes = iff.get_bytestream();
  GP<DjVuInfo> info = DjVuInfo::create();
  info->decode(*bytes);
  result.rotation = info->orientation;
  result.width = (result.rotation & 1) ? info->height : info->width;
  result.height = (result.rotation & 1) ? info->width : info->height;
  result.dpi = info->dpi;
  result.version = info->version;
  return true;
}

static bool
read_iw44_info(IFFByteStream &iff, ddjvu_pageinfo_t &result)
{
  GUTF8String id;
  while (iff.get_chunk(id) && id != "BM44" && id != "PM44")
    iff.close_chunk();
  if (id != "BM44" && id != "PM44")
    return false;
  GP<ByteStream> bytes = iff.get_bytestream();
  if (bytes->read8() != 0)
    return false;
  bytes->read8(); // Number of slices in the initial chunk.
  result.version = bytes->read16();
  result.width = bytes->read16();
  result.height = bytes->read16();
  result.dpi = 100;
  result.rotation = 0;
  return true;
}

static bool
read_page_header(DjVuFile &file, ddjvu_pageinfo_t &result)
{
  const GP<ByteStream> bytes = file.get_djvu_bytestream(false, false);
  const GP<IFFByteStream> iff = IFFByteStream::create(bytes);
  GUTF8String id;
  if (!iff->get_chunk(id))
    return false;
  if (id == "FORM:DJVU")
    return read_djvu_info(*iff, result);
  if (id == "FORM:BM44" || id == "FORM:PM44")
    return read_iw44_info(*iff, result);
  return false;
}

ddjvu_status_t
ddjvu_document_get_pageinfo_imp(ddjvu_document_t *document, int pageno, 
                                ddjvu_pageinfo_t *pageinfo, 
                                unsigned int infosz)
{
  G_TRY
    {
      ddjvu_pageinfo_t myinfo;
      memset(pageinfo, 0, infosz);
      if (infosz > sizeof(myinfo))
        return DDJVU_JOB_FAILED;
      DjVuDocument *doc = document->state.doc;
      if (doc)
        {
          document->want_pageinfo();
          GP<DjVuFile> file = doc->get_djvu_file(pageno);
          if (! file || ! file->is_data_present() )
            return DDJVU_JOB_STARTED;
          if (read_page_header(*file, myinfo))
            {
              memcpy(pageinfo, &myinfo, infosz);
              return DDJVU_JOB_OK;
            }
        }
    }
  G_CATCH(ex)
    {
      ERROR1(document, ex);
    }
  G_ENDCATCH;
  return DDJVU_JOB_FAILED;
}


static char *
get_file_dump(DjVuFile *file)
{
  DjVuDumpHelper dumper;
  GP<DataPool> pool = file->get_init_data_pool();
  GP<ByteStream> str = dumper.dump(pool);
  int size = str->size();
  char *buffer;
  if ((size = str->size()) > 0 && (buffer = (char*)malloc(size+1)))
    {
      str->seek(0);
      int len = str->readall(buffer, size);
      buffer[len] = 0;
      return buffer;
    }
  return 0;
}


char *
ddjvu_document_get_pagedump(ddjvu_document_t *document, int pageno)
{
  G_TRY
    {
      DjVuDocument *doc = document->state.doc;
      if (doc)
        {
          document->want_pageinfo();
          GP<DjVuFile> file = doc->get_djvu_file(pageno);
          if (file && file->is_data_present())
            return get_file_dump(file);
        }
    }
  G_CATCH(ex)
    {
      ERROR1(document, ex);
    }
  G_ENDCATCH;
  return 0;
}


char *
ddjvu_document_get_filedump(ddjvu_document_t *document, int fileno)
{
  G_TRY
    {
      DjVuDocument *doc = document->state.doc;
      document->want_pageinfo();
      if (doc)
        {
          GP<DjVuFile> file;
          int type = doc->get_doc_type();
          if ( type != DjVuDocument::BUNDLED &&
               type != DjVuDocument::INDIRECT )
            file = doc->get_djvu_file(fileno);
          else
            {
              GP<DjVmDir> dir = doc->get_djvm_dir();
              GP<DjVmDir::File> fdesc = dir->pos_to_file(fileno);
              if (fdesc)
                file = doc->get_djvu_file(fdesc->get_load_name());
            }
          if (file && file->is_data_present())
            return get_file_dump(file);
        }
    }
  G_CATCH(ex)
    {
      ERROR1(document, ex);
    }
  G_ENDCATCH;
  return 0;
}



// ----------------------------------------
// Page

static ddjvu_page_t *
ddjvu_page_create(ddjvu_document_t *document, ddjvu_job_t *job,
                  const char *pageid, int pageno)
{
  ddjvu_page_t *p = 0;
  G_TRY
    {
      DjVuDocument *doc = document->state.doc;
      if (! doc) return 0;
      p = new ddjvu_page_s;
      ref(p);
      GMonitorLock lock(&p->monitor);
      p->myctx = document->myctx;
      p->mydoc = document;
      p->pageinfoflag = false;
      p->pagedoneflag = false;
      if (! job)
        job = p;
      p->job = job;
      if (pageid)
        p->img = doc->get_page(GNativeString(pageid), false, job);
      else
        p->img = doc->get_page(pageno, false, job);
      // synthetize msgs for pages found in the cache
      ddjvu_status_t status = p->status();
      if (status == DDJVU_JOB_OK)
        p->notify_redisplay(p->img);
      if (status >= DDJVU_JOB_OK)
        p->notify_file_flags_changed(p->img->get_djvu_file(), 0, 0);
    }
  G_CATCH(ex)
    {
      if (p)
        unref(p);
      p = 0;
      ERROR1(document, ex);
    }
  G_ENDCATCH;
  return p;
}

ddjvu_page_t *
ddjvu_page_create_by_pageno(ddjvu_document_t *document, int pageno)
{
  return ddjvu_page_create(document, 0, 0, pageno);
}

ddjvu_page_t *
ddjvu_page_create_by_pageid(ddjvu_document_t *document, const char *pageid)
{
  return ddjvu_page_create(document, 0, pageid, 0);
}

ddjvu_job_t *
ddjvu_page_job(ddjvu_page_t *page)
{
  return page;
}


// ----------------------------------------
// Page callbacks

void
ddjvu_page_s::release()
{
  img = 0;
}

static ddjvu_status_t
page_decode_status(DjVuImage *img)
{
  if (!img)
    return DDJVU_JOB_NOTSTARTED;
  DjVuFile *file = img->get_djvu_file();
  DjVuInfo *info = img->get_info();
  if (! file)
    return DDJVU_JOB_NOTSTARTED;
  else if (file->is_decode_stopped())
    return DDJVU_JOB_STOPPED;
  else if (file->is_decode_failed())
    return DDJVU_JOB_FAILED;
  else if (file->is_decode_ok())
    return (info) ? DDJVU_JOB_OK : DDJVU_JOB_FAILED;
  else if (file->is_decoding())
    return DDJVU_JOB_STARTED;
  return DDJVU_JOB_NOTSTARTED;
}

ddjvu_status_t
ddjvu_page_s::status()
{
  return page_decode_status(img);
}

bool
ddjvu_page_s::inherits(const GUTF8String &classname) const
{
  return matches_job(*this, classname, "ddjvu_page_s");
}

bool 
ddjvu_page_s::notify_error(const DjVuPort *, const GUTF8String &m)
{
  if (!img) return false;
  return post_error(this, m);
}
 
bool 
ddjvu_page_s::notify_status(const DjVuPort *p, const GUTF8String &m)
{
  if (!img) return false;
  return post_info(this, m);
}

static bool
page_decode_finished(DjVuImage *image, const DjVuFile *sender)
{
  DjVuFile *file = image->get_djvu_file();
  if (!file || file != sender)
    return false;
  const long terminal = DjVuFile::DECODE_OK | DjVuFile::DECODE_FAILED |
                        DjVuFile::DECODE_STOPPED;
  return (file->get_flags() & terminal) != 0;
}

static void
post_page_event(ddjvu_page_t *page, ddjvu_message_tag_t tag)
{
  msg_push(xhead(tag, page));
}

// The caller holds the page monitor. A cached page may request a
// redisplay without having received an earlier layout notification.
static void
post_initial_layout(ddjvu_page_t *page)
{
  if (page->img && !page->pageinfoflag)
    {
      post_page_event(page, DDJVU_PAGEINFO);
      post_page_event(page, DDJVU_RELAYOUT);
      page->pageinfoflag = true;
    }
}

static void
post_chunk(ddjvu_page_t *page, const GUTF8String &name)
{
  GP<ddjvu_message_p> p = new ddjvu_message_p;
  p->tmp1 = name;
  p->p.m_chunk.chunkid = (const char*)(p->tmp1);
  msg_push(xhead(DDJVU_CHUNK, page), p);
}

void
ddjvu_page_s::notify_file_flags_changed(const DjVuFile *sender, long, long)
{
  GMonitorLock lock(&monitor);
  if (img && page_decode_finished(img, sender) && !pagedoneflag)
    {
      post_page_event(this, DDJVU_PAGEINFO);
      pageinfoflag = pagedoneflag = true;
    }
}

void
ddjvu_page_s::notify_relayout(const DjVuImage *)
{
  GMonitorLock lock(&monitor);
  post_initial_layout(this);
}

void
ddjvu_page_s::notify_redisplay(const DjVuImage *)
{
  GMonitorLock lock(&monitor);
  post_initial_layout(this);
  if (img && pageinfoflag)
    post_page_event(this, DDJVU_REDISPLAY);
}

void
ddjvu_page_s::notify_chunk_done(const DjVuPort*, const GUTF8String &name)
{
  GMonitorLock lock(&monitor);
  if (img)
    post_chunk(this, name);
}


// ----------------------------------------
// Page queries

int
ddjvu_page_get_width(ddjvu_page_t *page)
{
  G_TRY
    {
      if (page && page->img)
        return page->img->get_width();
    }
  G_CATCH(ex)
    {
      ERROR1(page, ex);
    }
  G_ENDCATCH;
  return 0;
}

int
ddjvu_page_get_height(ddjvu_page_t *page)
{
  G_TRY
    {
      if (page && page->img)
        return page->img->get_height();
    }
  G_CATCH(ex)
    {
      ERROR1(page, ex);
    }
  G_ENDCATCH;
  return 0;
}

int
ddjvu_page_get_resolution(ddjvu_page_t *page)
{
  G_TRY
    {
      if (page && page->img)
        return page->img->get_dpi();
    }
  G_CATCH(ex)
    {
      ERROR1(page, ex);
    }
  G_ENDCATCH;
  return 0;
}

double
ddjvu_page_get_gamma(ddjvu_page_t *page)
{
  G_TRY
    {
      if (page && page->img)
        return page->img->get_gamma();
    }
  G_CATCH(ex)
    {
      ERROR1(page, ex);
    }
  G_ENDCATCH;
  return 2.2;
}

int
ddjvu_page_get_version(ddjvu_page_t *page)
{
  G_TRY
    {
      if (page && page->img)
        return page->img->get_version();
    }
  G_CATCH(ex)
    {
      ERROR1(page, ex);
    }
  G_ENDCATCH;
  return DJVUVERSION;
}

ddjvu_page_type_t
ddjvu_page_get_type(ddjvu_page_t *page)
{
  G_TRY
    {
      if (! (page && page->img))
        return DDJVU_PAGETYPE_UNKNOWN;
      else if (page->img->is_legal_bilevel())
        return DDJVU_PAGETYPE_BITONAL;
      else if (page->img->is_legal_photo())
        return DDJVU_PAGETYPE_PHOTO;
      else if (page->img->is_legal_compound())
        return DDJVU_PAGETYPE_COMPOUND;
    }
  G_CATCH(ex)
    {
      ERROR1(page, ex);
    }
  G_ENDCATCH;
  return DDJVU_PAGETYPE_UNKNOWN;
}

char *
ddjvu_page_get_short_description(ddjvu_page_t *page)
{
  G_TRY
    {
      if (page && page->img)
        {
          const char *desc = page->img->get_short_description();
          return xstr(DjVuMessageLite::LookUpUTF8(desc));
        }
    }
  G_CATCH(ex)
    {
      ERROR1(page, ex);
    }
  G_ENDCATCH;
  return 0;
}

char *
ddjvu_page_get_long_description(ddjvu_page_t *page)
{
  G_TRY
    {
      if (page && page->img)
        {
          const char *desc = page->img->get_long_description();
          return xstr(DjVuMessageLite::LookUpUTF8(desc));
        }
    }
  G_CATCH(ex)
    {
      ERROR1(page, ex);
    }
  G_ENDCATCH;
  return 0;
}


// ----------------------------------------
// Rotations

void
ddjvu_page_set_rotation(ddjvu_page_t *page,
                        ddjvu_page_rotation_t rot)
{
  G_TRY
    {
      switch(rot)
        {
        case DDJVU_ROTATE_0:
        case DDJVU_ROTATE_90:
        case DDJVU_ROTATE_180:
        case DDJVU_ROTATE_270:
          if (page && page->img && page->img->get_info())
            page->img->set_rotate((int)rot);
          break;
        default:
          G_THROW("Illegal ddjvu rotation code");
          break;
        }
    }
  G_CATCH(ex)
    {
      ERROR1(page, ex);
    }
  G_ENDCATCH;
}

ddjvu_page_rotation_t
ddjvu_page_get_rotation(ddjvu_page_t *page)
{
  ddjvu_page_rotation_t rot = DDJVU_ROTATE_0;
  G_TRY
    {
      if (page && page->img)
        rot = (ddjvu_page_rotation_t)(page->img->get_rotate() & 3);
    }
  G_CATCH(ex)
    {
      ERROR1(page, ex);
    }
  G_ENDCATCH;
  return rot;
}

ddjvu_page_rotation_t
ddjvu_page_get_initial_rotation(ddjvu_page_t *page)
{
  ddjvu_page_rotation_t rot = DDJVU_ROTATE_0;
  G_TRY
    {
      GP<DjVuInfo> info;
      if (page && page->img)
        info = page->img->get_info();
      if (info)
        rot = (ddjvu_page_rotation_t)(info->orientation & 3);
    }
  G_CATCH(ex)
    {
      ERROR1(page, ex);
    }
  G_ENDCATCH;
  return rot;
}


// ----------------------------------------
// Rectangles

static void
rect2grect(const ddjvu_rect_t *r, GRect &g)
{
  g.xmin = r->x;
  g.ymin = r->y;
  g.xmax = r->x + r->w;
  g.ymax = r->y + r->h;
}

static void
grect2rect(const GRect &g, ddjvu_rect_t *r)
{
  if (g.isempty())
    {
      r->x = r->y = 0;
      r->w = r->h = 0;
    }
  else
    {
      r->x = g.xmin;
      r->y = g.ymin;
      r->w = g.width();
      r->h = g.height();
    }
}

ddjvu_rectmapper_t *
ddjvu_rectmapper_create(ddjvu_rect_t *input, ddjvu_rect_t *output)
{
  GRect ginput, goutput;
  rect2grect(input, ginput);
  rect2grect(output, goutput);
  GRectMapper *mapper = new GRectMapper;
  if (!ginput.isempty())
    mapper->set_input(ginput);
  if (!goutput.isempty())
    mapper->set_output(goutput);
  return (ddjvu_rectmapper_t*)mapper;
}

void
ddjvu_rectmapper_modify(ddjvu_rectmapper_t *mapper,
                        int rotation, int mirrorx, int mirrory)
{
  GRectMapper *gmapper = (GRectMapper*)mapper;
  if (! gmapper) return;
  gmapper->rotate(rotation);
  if (mirrorx & 1)
    gmapper->mirrorx();
  if (mirrory & 1)
    gmapper->mirrory();
}

void 
ddjvu_rectmapper_release(ddjvu_rectmapper_t *mapper)
{
  GRectMapper *gmapper = (GRectMapper*)mapper;
  if (! gmapper) return;
  delete gmapper;
}

void 
ddjvu_map_point(ddjvu_rectmapper_t *mapper, int *x, int *y)
{
  GRectMapper *gmapper = (GRectMapper*)mapper;
  if (! gmapper) return;
  gmapper->map(*x,*y);
}

void 
ddjvu_map_rect(ddjvu_rectmapper_t *mapper, ddjvu_rect_t *rect)
{
  GRectMapper *gmapper = (GRectMapper*)mapper;
  if (! gmapper) return;
  GRect grect;
  rect2grect(rect,grect);
  gmapper->map(grect);
  grect2rect(grect,rect);
}

void 
ddjvu_unmap_point(ddjvu_rectmapper_t *mapper, int *x, int *y)
{
  GRectMapper *gmapper = (GRectMapper*)mapper;
  if (! gmapper) return;
  gmapper->unmap(*x,*y);
}

void 
ddjvu_unmap_rect(ddjvu_rectmapper_t *mapper, ddjvu_rect_t *rect)
{
  GRectMapper *gmapper = (GRectMapper*)mapper;
  if (! gmapper) return;
  GRect grect;
  rect2grect(rect,grect);
  gmapper->unmap(grect);
  grect2rect(grect,rect);
}


// ----------------------------------------
// Render

struct DJVUNS ddjvu_format_s
{
  ddjvu_format_style_t style;
  uint32_t rgb[3][256];
  uint32_t palette[6*6*6];
  uint32_t xorval;
  double gamma;
  GPixel white;
  char ditherbits;
  bool rtoptobottom;
  bool ytoptobottom;
  ddjvu_subpixel_t subpixel;
};

static bool
fmt_set_masks(ddjvu_format_t *fmt, int nargs, const unsigned int *args)
{
  if (sizeof(uint16_t)!=2 || sizeof(uint32_t)!=4)
    return false;
  if (!args || nargs<3 || nargs>4)
    return false;
  for (int j=0; j<3; ++j)
    {
      uint32_t mask = args[j];
      if (!mask)
        return false;
      int shift = 0;
      while (!(mask & 1))
        {
          mask >>= 1;
          ++shift;
        }
      // A contiguous mask consists entirely of ones after this shift.
      if (mask & (mask+1))
        return false;
      for (int i=0; i<256; ++i)
        fmt->rgb[j][i] = (mask & ((int)((i*mask+127.0)/255.0))) << shift;
    }
  if (nargs == 4)
    fmt->xorval = args[3];
  return true;
}

static bool
fmt_set_palette(ddjvu_format_t *fmt, int nargs, const unsigned int *args)
{
  if (nargs!=6*6*6 || !args)
    return false;
  for (int k=0; k<6*6*6; ++k)
    fmt->palette[k] = args[k];
  // Round each channel to the nearest of the six levels, 51 apart.
  for (int j=0; j<256; ++j)
    {
      const int level = (j + 25) / 51;
      fmt->rgb[0][j] = level * 6 * 6;
      fmt->rgb[1][j] = level * 6;
      fmt->rgb[2][j] = level;
    }
  return true;
}

ddjvu_format_t *
ddjvu_format_create(ddjvu_format_style_t style,
                    int nargs, unsigned int *args)
{
  ddjvu_format_t *fmt = new ddjvu_format_s;
  memset(fmt, 0, sizeof(ddjvu_format_t));
  fmt->style = style;
  fmt->subpixel = DDJVU_SUBPIXEL_NONE;
  fmt->gamma = 2.2;
  fmt->white = GPixel::WHITE;
  fmt->ditherbits = 32;
  bool valid = false;
  switch (style)
    {
    case DDJVU_FORMAT_RGBMASK16:
    case DDJVU_FORMAT_RGBMASK32:
      fmt->ditherbits = style == DDJVU_FORMAT_RGBMASK16 ? 16 : 32;
      valid = fmt_set_masks(fmt, nargs, args);
      break;
    case DDJVU_FORMAT_PALETTE8:
      fmt->ditherbits = 8;
      valid = fmt_set_palette(fmt, nargs, args);
      break;
    case DDJVU_FORMAT_LSBTOMSB:
    case DDJVU_FORMAT_MSBTOLSB:
      fmt->ditherbits = 1;
      valid = (nargs == 0);
      break;
    case DDJVU_FORMAT_RGB24:
    case DDJVU_FORMAT_BGR24:
    case DDJVU_FORMAT_GREY8:
      valid = (nargs == 0);
      break;
    }
  if (!valid)
    {
      delete fmt;
      return 0;
    }
  return fmt;
}

void
ddjvu_format_set_row_order(ddjvu_format_t *format, int top_to_bottom)
{
  format->rtoptobottom = !! top_to_bottom;
}

void
ddjvu_format_set_y_direction(ddjvu_format_t *format, int top_to_bottom)
{
  format->ytoptobottom = !! top_to_bottom;
}

int
ddjvu_format_set_subpixel(ddjvu_format_t *format, ddjvu_subpixel_t order)
{
  if (!format)
    return FALSE;
  if (order != DDJVU_SUBPIXEL_NONE)
    {
      if (order != DDJVU_SUBPIXEL_RGB && order != DDJVU_SUBPIXEL_BGR)
        return FALSE;
      if (format->style != DDJVU_FORMAT_RGB24 && format->style != DDJVU_FORMAT_BGR24)
        return FALSE;
    }
  format->subpixel = order;
  return TRUE;
}

void
ddjvu_format_set_ditherbits(ddjvu_format_t *format, int bits)
{
  if (bits>0 && bits<=64)
    format->ditherbits = bits;
}

void
ddjvu_format_set_gamma(ddjvu_format_t *format, double gamma)
{
  if (gamma>=0.5 && gamma<=5.0)
    format->gamma = gamma;
}

void
ddjvu_format_set_white(ddjvu_format_t *format, 
                       unsigned char b, unsigned char g, unsigned char r)
{
  format->white.b = b;
  format->white.g = g;
  format->white.r = r;
}

void
ddjvu_format_release(ddjvu_format_t *format)
{
  delete format;
}

// Keep the full weighted sum for color pixels. Bitmap rows already
// contain grey levels in the range [0,255], a factor of 16 smaller.
static int
fmt_threshold(const GPixel &white)
{
  return (5*white.r + 9*white.g + 2*white.b + 16) * 12 / 16;
}

template<class IsDark>
static void
fmt_pack_bits(int width, bool msb_first, char *buf, IsDark is_dark)
{
  const unsigned char first = msb_first ? 0x80 : 1;
  unsigned char mask = first, packed = 0;
  for (int i=0; i<width; ++i)
    {
      if (is_dark(i))
        packed |= mask;
      mask = msb_first ? mask >> 1 : mask << 1;
      if (!mask)
        {
          *buf++ = packed;
          mask = first;
          packed = 0;
        }
    }
  if (mask != first)
    *buf = packed;
}

static void
fmt_convert_row(const GPixel *p, int w, 
                const ddjvu_format_t *fmt, char *buf)
{
  const uint32_t (&r)[3][256] = fmt->rgb;
  const uint32_t xorval = fmt->xorval;
  switch(fmt->style)
    {
    case DDJVU_FORMAT_BGR24:    /* truecolor 24 bits in BGR order */
      {
        memcpy(buf, (const char*)p, 3*w);
        break;
      }
    case DDJVU_FORMAT_RGB24:    /* truecolor 24 bits in RGB order */
      { 
        while (--w >= 0) { 
          buf[0]=p->r; buf[1]=p->g; buf[2]=p->b; 
          buf+=3; p+=1; 
        }
        break;
      }
    case DDJVU_FORMAT_RGBMASK16: /* truecolor 16 bits with masks */
      {
        uint16_t *b = (uint16_t*)buf;
        while (--w >= 0) {
          b[0]=(r[0][p->r]|r[1][p->g]|r[2][p->b])^xorval; 
          b+=1; p+=1; 
        }
        break;
      }
    case DDJVU_FORMAT_RGBMASK32: /* truecolor 32 bits with masks */
      {
        uint32_t *b = (uint32_t*)buf;
        while (--w >= 0) {
          b[0]=(r[0][p->r]|r[1][p->g]|r[2][p->b])^xorval; 
          b+=1; p+=1; 
        }
        break;
      }
    case DDJVU_FORMAT_GREY8:    /* greylevel 8 bits */
      {
        while (--w >= 0) { 
          buf[0]=(5*p->r + 9*p->g + 2*p->b)>>4; 
          buf+=1; p+=1; 
        }
        break;
      }
    case DDJVU_FORMAT_PALETTE8: /* paletized 8 bits (6x6x6 color cube) */
      {
        const uint32_t *u = fmt->palette;
        while (--w >= 0) {
          buf[0] = u[r[0][p->r]+r[1][p->g]+r[2][p->b]]; 
          buf+=1; p+=1; 
        }
        break;
      }
    case DDJVU_FORMAT_MSBTOLSB:
    case DDJVU_FORMAT_LSBTOMSB:
      {
        const int t = fmt_threshold(fmt->white);
        fmt_pack_bits(w, fmt->style == DDJVU_FORMAT_MSBTOLSB, buf,
                      [p,t](int i) {
                        return 5*p[i].r + 9*p[i].g + 2*p[i].b < t;
                      });
        break;
      }
    }
}

static void
fmt_convert(GPixmap *pm, const ddjvu_format_t *fmt, char *buffer, int rowsize)
{
  int w = pm->columns();
  int h = pm->rows();
  // Loop on rows
  if (fmt->rtoptobottom)
    {
      for(int r=h-1; r>=0; r--, buffer+=rowsize)
        fmt_convert_row((*pm)[r], w, fmt, buffer);
    }
  else
    {
      for(int r=0; r<h; r++, buffer+=rowsize)
        fmt_convert_row((*pm)[r], w, fmt, buffer);
    }
}

static void
fmt_convert_row(unsigned char *p, unsigned char g[256][4], int w, 
                const ddjvu_format_t *fmt, char *buf)
{
  const uint32_t (&r)[3][256] = fmt->rgb;
  const uint32_t xorval = fmt->xorval;
  switch(fmt->style)
    {
    case DDJVU_FORMAT_BGR24:    /* truecolor 24 bits in BGR order */
      { 
        while (--w >= 0) { 
          buf[0]=g[*p][0];
          buf[1]=g[*p][1];
          buf[2]=g[*p][2];
          buf+=3; p+=1; 
        }
        break;
      }
    case DDJVU_FORMAT_RGB24:    /* truecolor 24 bits in RGB order */
      { 
        while (--w >= 0) { 
          buf[0]=g[*p][2];
          buf[1]=g[*p][1];
          buf[2]=g[*p][0];
          buf+=3; p+=1; 
        }
        break;
      }
    case DDJVU_FORMAT_RGBMASK16: /* truecolor 16 bits with masks */
      {
        uint16_t *b = (uint16_t*)buf;
        while (--w >= 0) {
          unsigned char x = *p;
          b[0]=(r[0][g[x][2]]|r[1][g[x][1]]|r[2][g[x][0]])^xorval; 
          b+=1; p+=1; 
        }
        break;
      }
    case DDJVU_FORMAT_RGBMASK32: /* truecolor 32 bits with masks */
      {
        uint32_t *b = (uint32_t*)buf;
        while (--w >= 0) {
          unsigned char x = *p;
          b[0]=(r[0][g[x][2]]|r[1][g[x][1]]|r[2][g[x][0]])^xorval; 
          b+=1; p+=1; 
        }
        break;
      }
    case DDJVU_FORMAT_GREY8:    /* greylevel 8 bits */
      {
        while (--w >= 0) { 
          buf[0]=g[*p][3];
          buf+=1; p+=1; 
        }
        break;
      }
    case DDJVU_FORMAT_PALETTE8: /* paletized 8 bits (6x6x6 color cube) */
      {
        const uint32_t *u = fmt->palette;
        while (--w >= 0) {
          unsigned char x = *p;
          buf[0] = u[r[0][g[x][0]]+r[1][g[x][1]]+r[2][g[x][2]]]; 
          buf+=1; p+=1; 
        }
        break;
      }
    case DDJVU_FORMAT_MSBTOLSB:
    case DDJVU_FORMAT_LSBTOMSB:
      {
        const int t = fmt_threshold(fmt->white) / 16;
        fmt_pack_bits(w, fmt->style == DDJVU_FORMAT_MSBTOLSB, buf,
                      [p,g,t](int i) { return g[p[i]][3] < t; });
        break;
      }
    }
}

static void
fmt_convert(GBitmap *bm, const ddjvu_format_t *fmt, char *buffer, int rowsize)
{
  int w = bm->columns();
  int h = bm->rows();
  int m = bm->get_grays();
  // Gray levels
  int i;
  unsigned char g[256][4];
  const GPixel &wh = fmt->white;
  for (i=0; i<m; i++)
    {
      g[i][0] = wh.b - ( i * wh.b + (m - 1)/2 ) / (m - 1);
      g[i][1] = wh.g - ( i * wh.g + (m - 1)/2 ) / (m - 1);
      g[i][2] = wh.r - ( i * wh.r + (m - 1)/2 ) / (m - 1);
      g[i][3] = (5*g[i][2] + 9*g[i][1] + 2*g[i][0])>>4; 
    }
  for (i=m; i<256; i++)
    g[i][0] = g[i][1] = g[i][2] = g[i][3] = 0;
  
  // Loop on rows
  if (fmt->rtoptobottom)
    {
      for(int r=h-1; r>=0; r--, buffer+=rowsize)
        fmt_convert_row((*bm)[r], g, w, fmt, buffer);
    }
  else
    {
      for(int r=0; r<h; r++, buffer+=rowsize)
        fmt_convert_row((*bm)[r], g, w, fmt, buffer);
    }
}

// Work in display coordinates. DjVuImage maps the sampling grid back
// through the page rotation. Test the whole page limit, not the tile
// size, so a change of tile boundaries cannot change the render path.
static GP<GBitmap>
render_mask(DjVuImage *img, const GRect &rect, const GRect &all,
            const ddjvu_format_t *fmt, int &offset)
{
  const int w = all.width(), h = all.height();
  if (fmt->subpixel == DDJVU_SUBPIXEL_NONE ||
      w <= 0 || w > 65535/3 || h <= 0 || h > 65535 || h > INT_MAX/(3*w) ||
      rect.isempty() || !all.contains(rect))
    return img->get_bitmap(rect, all);

  // Fetch two extra samples at each interior tile edge for the filter.
  offset = rect.xmin == all.xmin ? 0 : 2;
  const int right = rect.xmax == all.xmax ? 0 : 2;
  const GRect samples(3*(rect.xmin-all.xmin)-offset, rect.ymin-all.ymin,
                      3*rect.width()+offset+right, rect.height());
  return img->get_bitmap(samples, GRect(0, 0, 3*w, h));
}

static void
fmt_subpixel(const GBitmap &bm, int offset, int width, const ddjvu_format_t *fmt,
             char *buffer, unsigned long rowsize)
{
  const int h = bm.rows(), last = bm.columns()-1;
  // Overlapping JB2 shapes can add more ink than one full sample.
  const int maxink = bm.get_grays()-1;
  const int scale = 9*maxink;
  unsigned char coverage[256];
  for (int i=0; i<256; ++i)
    coverage[i] = i < maxink ? i : maxink;
  const bool rgb = fmt->style == DDJVU_FORMAT_RGB24;
  const bool reverse = rgb != (fmt->subpixel == DDJVU_SUBPIXEL_RGB);
  const GPixel &white = fmt->white;
  const int paper[3] = { rgb ? white.r : white.b, white.g, rgb ? white.b : white.r };
  for (int y=0; y<h; ++y)
    {
      const unsigned char *p = bm[fmt->rtoptobottom ? h-1-y : y];
      unsigned char *dst = (unsigned char *)buffer + (size_t)y*rowsize;
      // Two cascaded three-sample boxes give each color equal
      // weight over the footprint. Replicate the outer page samples.
      int a = coverage[p[0]], b = coverage[p[offset ? 1 : 0]];
      int c = coverage[p[offset]], d = coverage[p[offset+1]];
      for (int x=0; x<3*width; ++x)
        {
          const int i = x+offset+2;
          const int e = coverage[p[i < last ? i : last]];
          const int ink = a + 2*b + 3*c + 2*d + e;
          const int channel = reverse ? 2-x%3 : x%3;
          const int v = paper[channel];
          dst[x-x%3+channel] = v - (ink*v + scale/2)/scale;
          a = b; b = c; c = d; d = e;
        }
    }
}

static void
fmt_dither(GPixmap *pm, const ddjvu_format_t *fmt, int x, int y)
{
  if (fmt->ditherbits < 8)
    return;
  else if (fmt->ditherbits < 15)
    pm->ordered_666_dither(x, y);
  else if (fmt->ditherbits < 24)
    pm->ordered_32k_dither(x, y);
}


// ----------------------------------------

static void
render_rectangles(const ddjvu_rect_t *pagerect, const ddjvu_rect_t *renderrect,
                  const ddjvu_format_t *format, GRect &prect, GRect &rrect)
{
  rect2grect(pagerect, prect);
  rect2grect(renderrect, rrect);
  if (format && format->ytoptobottom)
    {
      prect.ymin = renderrect->y + renderrect->h;
      prect.ymax = prect.ymin + pagerect->h;
      rrect.ymin = pagerect->y + pagerect->h;
      rrect.ymax = rrect.ymin + renderrect->h;
    }
}

int
ddjvu_page_render(ddjvu_page_t *page,
                  const ddjvu_render_mode_t mode,
                  const ddjvu_rect_t *pagerect,
                  const ddjvu_rect_t *renderrect,
                  const ddjvu_format_t *format,
                  unsigned long rowsize,
                  char *imagebuffer )
{
  G_TRY
    {
      GP<GPixmap> pm;
      GP<GBitmap> bm;
      int subpixel_offset = -1;
      GRect prect, rrect;
      render_rectangles(pagerect, renderrect, format, prect, rrect);

      DjVuImage *img = page->img;
      if (img) 
        {
          switch (mode)
            {
            case DDJVU_RENDER_COLOR:
              pm = img->get_pixmap(rrect,prect, format->gamma,format->white);
              if (! pm) 
                bm = render_mask(img, rrect, prect, format, subpixel_offset);
              break;
            case DDJVU_RENDER_BLACK:
              bm = render_mask(img, rrect, prect, format, subpixel_offset);
              if (! bm)
                pm = img->get_pixmap(rrect,prect, format->gamma,format->white);
              break;
            case DDJVU_RENDER_MASKONLY:
              bm = render_mask(img, rrect, prect, format, subpixel_offset);
              break;
            case DDJVU_RENDER_COLORONLY:
              pm = img->get_pixmap(rrect,prect, format->gamma,format->white);
              break;
            case DDJVU_RENDER_BACKGROUND:
              pm = img->get_bg_pixmap(rrect,prect, format->gamma,format->white);
              break;
            case DDJVU_RENDER_FOREGROUND:
              pm = img->get_fg_pixmap(rrect,prect, format->gamma,format->white);
              if (! pm) 
                bm = render_mask(img, rrect, prect, format, subpixel_offset);
              break;
            }
        }
      if (pm)
        {
          int dx = rrect.xmin - prect.xmin;
          int dy = rrect.ymin - prect.xmin;
          fmt_dither(pm, format, dx, dy);
          fmt_convert(pm, format, imagebuffer, rowsize);
          return 2;
        }
      else if (bm)
        {
          if (subpixel_offset >= 0)
            fmt_subpixel(*bm, subpixel_offset, rrect.width(), format, imagebuffer, rowsize);
          else
            fmt_convert(bm, format, imagebuffer, rowsize);
          return 1;
        }
    }
  G_CATCH(ex)
    {
      ERROR1(page, ex);
    }
  G_ENDCATCH;
  return 0;
}


// ----------------------------------------
// Thumbnails

// Consume a finished pool once, even when reading the data fails. The
// empty buffer then tells the thumbnail queries that decoding failed.
static void
read_thumbnail(ddjvu_thumbnail_p &thumb, DataPool &pool)
{
  const int size = pool.get_size();
  thumb.pool = nullptr;
  G_TRY
    {
      thumb.data.resize(0, size-1);
      pool.get_data((char*)thumb.data, 0, size);
    }
  G_CATCH_ALL
    {
      thumb.data.empty();
    }
  G_ENDCATCH;
}

static void
post_thumbnail(ddjvu_document_t *document, int pagenum)
{
  if (!document->state.doc)
    return;
  GP<ddjvu_message_p> p = new ddjvu_message_p;
  p->p.m_thumbnail.pagenum = pagenum;
  msg_push(xhead(DDJVU_THUMBNAIL, document), p);
}

void
ddjvu_thumbnail_p::callback(void *cldata)
{
  auto *thumb = static_cast<ddjvu_thumbnail_p*>(cldata);
  if (!thumb->document)
    return;
  GMonitorLock lock(&thumb->document->monitor);
  if (thumb->pool && thumb->pool->is_eof())
    {
      // Keep the pool alive through notification, including client callbacks.
      GP<DataPool> pool = thumb->pool;
      read_thumbnail(*thumb, *pool);
      post_thumbnail(thumb->document, thumb->pagenum);
    }
}

ddjvu_status_t
ddjvu_thumbnail_status(ddjvu_document_t *document, int pagenum, int start)
{
  G_TRY
    {
      GP<ddjvu_thumbnail_p> thumb;
      DjVuDocument* doc = document->state.doc;
      if (doc)
        {
          GMonitorLock lock(&document->monitor);
          GPosition p = document->state.thumbnails.contains(pagenum);
          if (p)
            thumb = document->state.thumbnails[p];
        }
      if (!thumb && doc)
        {
          GP<DataPool> pool = doc->get_thumbnail(pagenum, !start);
          if (pool)
            {
              GMonitorLock lock(&document->monitor);
              thumb = new ddjvu_thumbnail_p;
              thumb->document = document;
              thumb->pagenum = pagenum;
              thumb->pool = pool;
              document->state.thumbnails[pagenum] = thumb;
            }
          if (thumb)
            pool->add_trigger(-1, ddjvu_thumbnail_p::callback, 
                              (void*)(ddjvu_thumbnail_p*)thumb);
        } 
      if (! thumb)
        return DDJVU_JOB_NOTSTARTED;        
      else if (thumb->pool)
        return DDJVU_JOB_STARTED;
      else if (thumb->data.size() > 0)
        return DDJVU_JOB_OK;
    }
  G_CATCH(ex)
    {
      ERROR1(document, ex);
    }
  G_ENDCATCH;
  return DDJVU_JOB_FAILED;
}
 
int
ddjvu_thumbnail_render(ddjvu_document_t *document, int pagenum, 
                       int *wptr, int *hptr,
                       const ddjvu_format_t *format,
                       unsigned long rowsize,
                       char *imagebuffer)
{
  G_TRY
    {
      GP<ddjvu_thumbnail_p> thumb;
      ddjvu_status_t status = ddjvu_thumbnail_status(document,pagenum,FALSE);
      if (status == DDJVU_JOB_OK)
        {
          GMonitorLock lock(&document->monitor);
          thumb = document->state.thumbnails[pagenum];
        }
      if (! (thumb && wptr && hptr))
        return FALSE;
      if (! (thumb->data.size() > 0))
        return FALSE;
      /* Decode wavelet data */
      int size = thumb->data.size();
      char *data = (char*)thumb->data;
      GP<IW44Image> iw = IW44Image::create_decode();
      iw->decode_chunk(ByteStream::create_static((void*)data, size));
      int w = iw->get_width();
      int h = iw->get_height();
      /* Restore aspect ratio */
      double dw = (double)w / *wptr;
      double dh = (double)h / *hptr;
      if (dw > dh) 
        *hptr = (int)(h / dw);
      else
        *wptr = (int)(w / dh);
      if (! imagebuffer)
        return TRUE;
      /* Render and scale image */
      GP<GPixmap> pm = iw->get_pixmap();
      double thumbgamma = document->state.doc->get_thumbnails_gamma();
      pm->color_correct(format->gamma/thumbgamma, format->white);
      GP<GPixmapScaler> scaler = GPixmapScaler::create(w, h, *wptr, *hptr);
      GP<GPixmap> scaledpm = GPixmap::create();
      GRect scaledrect(0, 0, *wptr, *hptr);
      scaler->scale(GRect(0, 0, w, h), *pm, scaledrect, *scaledpm);
      /* Convert */
      fmt_dither(scaledpm, format, 0, 0);
      fmt_convert(scaledpm, format, imagebuffer, rowsize);
      return TRUE;
    }
  G_CATCH(ex)
    {
      ERROR1(document, ex);
    }
  G_ENDCATCH;
  return FALSE;
}


// ----------------------------------------
// Threaded jobs

struct DJVUNS ddjvu_runnablejob_s : public ddjvu_job_s
{
  bool mystop;
  int  myprogress;
  ddjvu_status_t mystatus;
  // methods
  ddjvu_runnablejob_s();
  ddjvu_status_t start();
  void progress(int p);
  // thread function
  virtual ddjvu_status_t run() = 0;
  // virtual port functions:
  bool inherits(const GUTF8String&) const override;
  ddjvu_status_t status() override;
  void stop() override;
private:
  static void cbstart(void*);
};

ddjvu_runnablejob_s::ddjvu_runnablejob_s()
  : mystop(false), myprogress(-1),
    mystatus(DDJVU_JOB_NOTSTARTED) 
{
}

static void
post_progress(ddjvu_runnablejob_s &job, int percent)
{
  GP<ddjvu_message_p> p = new ddjvu_message_p;
  p->p.m_progress.status = job.mystatus;
  p->p.m_progress.percent = job.myprogress = percent;
  msg_push(xhead(DDJVU_PROGRESS, &job), p);
}

void
ddjvu_runnablejob_s::progress(int x)
{
  if (mystatus >= DDJVU_JOB_OK || (x > myprogress && x < 100))
    {
      GMonitorLock lock(&monitor);
      post_progress(*this, x);
    }
}

// Hold the monitor across the decision and the wait. The worker takes
// its own reference before it signals that the caller may proceed.
static ddjvu_status_t
start_worker(ddjvu_runnablejob_s &job, void (*entry)(void *))
{
  GMonitorLock lock(&job.monitor);
  if (job.mystatus == DDJVU_JOB_NOTSTARTED && job.myctx)
    {
      GThread thread;
      thread.create(entry, &job);
      job.monitor.wait();
    }
  return job.mystatus;
}

ddjvu_status_t
ddjvu_runnablejob_s::start()
{
  return start_worker(*this, cbstart);
}

void
ddjvu_runnablejob_s::cbstart(void *arg)
{
  GP<ddjvu_runnablejob_s> self = (ddjvu_runnablejob_s*)arg;
  {
    GMonitorLock lock(&self->monitor);
    self->mystatus = DDJVU_JOB_STARTED;
    self->monitor.signal();
  }
  ddjvu_status_t r;
  G_TRY
    {
      G_TRY
        {
          self->progress(0);
          r = self->run();
        }
      G_CATCH(ex)
        {
          ERROR1(self, ex);
          G_RETHROW;
        }
      G_ENDCATCH;
    }
  G_CATCH_ALL
    {
      r = DDJVU_JOB_FAILED;
      if (self && self->mystop)
        r = DDJVU_JOB_STOPPED;
    }
  G_ENDCATCH;
  {
    GMonitorLock lock(&self->monitor);
    self->mystatus = r;
  }
  if (self && self->mystatus> DDJVU_JOB_OK)
    self->progress(self->myprogress);
  else
    self->progress(100);
}

bool 
ddjvu_runnablejob_s::inherits(const GUTF8String &classname) const
{
  return matches_job(*this, classname, "ddjvu_runnablejob_s");
}

ddjvu_status_t 
ddjvu_runnablejob_s::status()
{
  return mystatus;
}

void
ddjvu_runnablejob_s::stop()
{
  mystop = true;
}


// ----------------------------------------
// Printing

struct DJVUNS ddjvu_printjob_s : public ddjvu_runnablejob_s
{
  DjVuToPS printer;
  GUTF8String pages;
  GP<ByteStream> obs;
  ddjvu_status_t run() override;
  // virtual port functions:
  bool inherits(const GUTF8String&) const override;
  // progress
  static void cbrefresh(void*);
  static void cbprogress(double, void*);
  static void cbinfo(int, int, int, DjVuToPS::Stage, void*);
  double progress_low;
  double progress_high;
};

bool 
ddjvu_printjob_s::inherits(const GUTF8String &classname) const
{
  return (classname == "ddjvu_printjob_s") 
    || ddjvu_runnablejob_s::inherits(classname);
}

static void
print_document(ddjvu_printjob_s &job)
{
  job.mydoc->state.doc->wait_for_complete_init();
  job.printer.print(*job.obs, job.mydoc->state.doc, job.pages);
}

ddjvu_status_t
ddjvu_printjob_s::run()
{
  progress_low = 0;
  progress_high = 1;
  printer.set_refresh_cb(cbrefresh, this);
  printer.set_dec_progress_cb(cbprogress, this);
  printer.set_prn_progress_cb(cbprogress, this);
  printer.set_info_cb(cbinfo, this);
  print_document(*this);
  return DDJVU_JOB_OK;
}

void
ddjvu_printjob_s::cbrefresh(void *data)
{
  ddjvu_printjob_s *self = (ddjvu_printjob_s*)data;
  if (self->mystop)
    {
      post_info(self, "Print job stopped");
      G_THROW(DataPool::Stop);
    }
}

void
ddjvu_printjob_s::cbprogress(double done, void *data)
{
  ddjvu_printjob_s *self = (ddjvu_printjob_s*)data;
  double &low = self->progress_low;
  double &high = self->progress_high;
  double progress = low;
  if (done >= 1)
    progress = high;
  else if (done >= 0)
    progress = low + done * (high-low);
  self->progress((int)(progress * 100));
  ddjvu_printjob_s::cbrefresh(data);
}

void
ddjvu_printjob_s::cbinfo(int pnum, int pcnt, int ptot,
                         DjVuToPS::Stage stage, void *data)
{
  ddjvu_printjob_s *self = (ddjvu_printjob_s*)data;
  double &low = self->progress_low;
  double &high = self->progress_high;
  low = 0;
  high = 1;
  if (ptot > 0) 
    {
      double step = 1.0 / (double)ptot;
      low = (double)pcnt * step;
      if (stage != DjVuToPS::DECODING) 
	low += step / 2.0;
      high = low  + step / 2.0;
    }
  if (low < 0)
    low = 0;
  if (low > 1) 
    low = 1;
  if (high < low) 
    high = low;
  if (high > 1)
    high = 1;
  self->progress((int)(low * 100));
  ddjvu_printjob_s::cbrefresh(data);
}

static void
complain(GUTF8String opt, const char *msg)
{
  GUTF8String message;
  if (opt.length() > 0)
    message = "Parsing \"" + opt + "\": " + msg;
  else
    message = msg;
  G_RETHROW(GException((const char*)message));
}

namespace {
using PrintOptions = DjVuToPS::Options;

// Keep the user's spelling for diagnostics. As in djvups, zero, one or
// two leading dashes are accepted and only the first '=' splits the value.
struct PrintArgument
{
  GUTF8String original;
  GUTF8String name;
  GUTF8String value;

  explicit PrintArgument(const char *text)
  {
    GNativeString native(text);
    original = native;
    const char *start = native;
    if (*start == '-') ++start;
    if (*start == '-') ++start;
    const char *end = start;
    while (*end && *end != '=') ++end;
    name = GUTF8String(start, end - start);
    value = *end ? end + 1 : "";
  }

  int number(int low, int high, const char *message = "Invalid argument.") const
  {
    int end;
    int n = value.toLong(0, end);
    if (end != (int)value.length() || n < low || n > high)
      complain(original, message);
    return n;
  }

  bool flag() const
  {
    if (value == "yes" || value == "")
      return true;
    if (value != "no")
      complain(original, "Invalid argument. Use \"yes\" or \"no\".");
    return false;
  }
};

static void
print_orientation(PrintOptions &options, const PrintArgument &arg)
{
  const GUTF8String &s = arg.value;
  if (s == "a" || s == "auto")
    options.set_orientation(PrintOptions::AUTO);
  else if (s == "l" || s == "landscape")
    options.set_orientation(PrintOptions::LANDSCAPE);
  else if (s == "p" || s == "portrait")
    options.set_orientation(PrintOptions::PORTRAIT);
  else
    complain(arg.original,"Invalid orientation. Use \"auto\", "
             "\"landscape\" or \"portrait\".");
}

static void
print_mode(PrintOptions &options, const PrintArgument &arg)
{
  const GUTF8String &s = arg.value;
  if (s == "c" || s == "color")
    options.set_mode(PrintOptions::COLOR);
  else if (s == "black" || s == "bw")
    options.set_mode(PrintOptions::BW);
  else if (s == "fore" || s == "foreground")
    options.set_mode(PrintOptions::FORE);
  else if (s == "back" || s == "background")
    options.set_mode(PrintOptions::BACK);
  else
    complain(arg.original,"Invalid mode. Use \"color\", \"bw\", "
             "\"foreground\", or \"background\".");
}

static void
print_zoom(PrintOptions &options, const PrintArgument &arg)
{
  const GUTF8String &s = arg.value;
  if (s == "auto" || s == "fit" || s == "fit_page")
    options.set_zoom(0);
  else if (s == "1to1" || s == "onetoone")
    options.set_zoom(100);
  else
    options.set_zoom(arg.number(25, 2400, "Invalid zoom factor."));
}

static void
print_booklet_mode(PrintOptions &options, const PrintArgument &arg)
{
  const GUTF8String &s = arg.value;
  if (s == "no")
    options.set_bookletmode(PrintOptions::OFF);
  else if (s == "recto")
    options.set_bookletmode(PrintOptions::RECTO);
  else if (s == "verso")
    options.set_bookletmode(PrintOptions::VERSO);
  else if (s == "rectoverso" || s == "yes" || s == "")
    options.set_bookletmode(PrintOptions::RECTOVERSO);
  else
    complain(arg.original,"Invalid argument."
             "Use \"no\", \"yes\", \"recto\", or \"verso\".");
}

static void
print_booklet_fold(PrintOptions &options, const PrintArgument &arg)
{
  const GUTF8String &s = arg.value;
  int end = 0;
  int step = 250;
  int fold = s.toLong(0, end);
  if (end > 0 && end < (int)s.length() && s[end] == '+')
    step = s.toLong(end + 1, end);
  if (end != (int)s.length() || step < 0 || step > 720 || fold < 0 || fold > 9999)
    complain(arg.original, "Invalid argument.");
  options.set_bookletfold(fold, step);
}

static bool
print_color_option(PrintOptions &options, const PrintArgument &arg)
{
  if (arg.name == "mode")
    print_mode(options, arg);
  else if (arg.name == "color")
    options.set_color(arg.flag());
  else if (arg.name == "gray" || arg.name == "grayscale")
    {
      if (arg.value.length())
        complain(arg.original, "No argument was expected.");
      options.set_color(false);
    }
  else if (arg.name == "srgb" || arg.name == "colormatch")
    options.set_sRGB(arg.flag());
  else if (arg.name == "gamma")
    {
      int end;
      double g = arg.value.toDouble(0, end);
      if (end != (int)arg.value.length() || g < 0.3 || g > 5.0)
        complain(arg.original,"Invalid gamma factor. "
                 "Use a number in range 0.3 ... 5.0.");
      options.set_gamma(g);
    }
  else
    return false;
  return true;
}

static bool
print_layout_option(PrintOptions &options, const PrintArgument &arg)
{
  if (arg.name == "orient" || arg.name == "orientation")
    print_orientation(options, arg);
  else if (arg.name == "zoom")
    print_zoom(options, arg);
  else if (arg.name == "frame")
    options.set_frame(arg.flag());
  else if (arg.name == "cropmarks")
    options.set_cropmarks(arg.flag());
  else if (arg.name == "booklet")
    print_booklet_mode(options, arg);
  else if (arg.name == "bookletmax")
    options.set_bookletmax(arg.number(0, 999999));
  else if (arg.name == "bookletalign")
    options.set_bookletalign(arg.number(-720, 720));
  else if (arg.name == "bookletfold")
    print_booklet_fold(options, arg);
  else
    return false;
  return true;
}

static void
parse_print_option(PrintOptions &options, GUTF8String &pages, const PrintArgument &arg)
{
  if (arg.name == "page" || arg.name == "pages")
    {
      if (pages.length())
        pages = pages + ",";
      pages = pages + arg.value;
    }
  else if (arg.name == "format")
    {
      if (arg.value == "ps")
        options.set_format(PrintOptions::PS);
      else if (arg.value == "eps")
        options.set_format(PrintOptions::EPS);
      else
        complain(arg.original, "Invalid format. Use \"ps\" or \"eps\".");
    }
  else if (arg.name == "level")
    options.set_level(arg.number(1, 4, "Invalid Postscript language level."));
  else if (arg.name == "copies")
    options.set_copies(arg.number(1, 999999, "Invalid number of copies."));
  else if (arg.name == "text")
    options.set_text(arg.flag());
  else if (!print_color_option(options, arg) && !print_layout_option(options, arg))
    complain(arg.original, "Unrecognized option.");
}
}

ddjvu_job_t *
ddjvu_document_print(ddjvu_document_t *document, FILE *output,
                     int optc, const char * const * optv)
{
  ddjvu_printjob_s *job = 0;
  G_TRY
    {
      job = new ddjvu_printjob_s;
      ref(job);
      job->myctx = document->myctx;
      job->mydoc = document;
      for (int i=0; i<optc; ++i)
        parse_print_option(job->printer.options, job->pages, PrintArgument(optv[i]));
      job->obs = ByteStream::create(output, "wb", false);
      job->start();
    }
  G_CATCH(ex)
    {
      if (job) 
        unref(job);
      job = 0;
      ERROR1(document, ex);
    }
  G_ENDCATCH;
  return job;
}



// ----------------------------------------
// Saving

namespace {
// The request is set up before the worker starts. Only the worker changes
// the component table, indexed in directory order (including non-page files).
struct SaveRequest
{
  GP<ByteStream> output;
  GURL directory;
  GUTF8String filename;
  GUTF8String pages;
  bool bookmarks;
};

struct SaveComponents
{
  enum State { skipped, wanted, requested, available };
  GTArray<char> state;
  GArray<GUTF8String> ids;
  GPArray<DjVuFile> files;
};
}

struct DJVUNS ddjvu_savejob_s : public ddjvu_runnablejob_s
{
  SaveRequest request;
  SaveComponents components;
  GMonitor monitor;
  // thread routine
  ddjvu_status_t run() override;
  // virtual port functions:
  bool inherits(const GUTF8String&) const override;
  void notify_file_flags_changed(const DjVuFile*, long, long) override;
  // helpers
  bool parse_pagespec(const char *s, int npages, bool *flags);
  void mark_included_files(DjVuFile *file);
};

bool 
ddjvu_savejob_s::inherits(const GUTF8String &classname) const
{
  return (classname == "ddjvu_savejob_s") 
    || ddjvu_runnablejob_s::inherits(classname);
}

void
ddjvu_savejob_s::notify_file_flags_changed(const DjVuFile *file, 
                                           long mask, long)
{
  if (mask & (DjVuFile::ALL_DATA_PRESENT | DjVuFile::DATA_PRESENT |
              DjVuFile::DECODE_FAILED | DjVuFile::DECODE_STOPPED | 
              DjVuFile::STOPPED ))
    {
      GMonitorLock lock(&monitor);
      monitor.signal();
    }
}

bool
ddjvu_savejob_s::parse_pagespec(const char *s, int npages, bool *flags)
{
  return !PageRange::parse(s, npages, PageRange::Save,
    [flags](int page) { flags[page - 1] = true; });
}

static void
include_dependencies(DjVuFile *file, SaveComponents &components)
{
  GP<DataPool> pool = file->get_init_data_pool();
  GP<ByteStream> str(pool->get_stream());
  GP<IFFByteStream> iff(IFFByteStream::create(str));
  GUTF8String chkid;
  if (!iff->get_chunk(chkid))
    return;
  while (iff->get_chunk(chkid))
    {
      if (chkid == "INCL")
        {
          GP<ByteStream> incl = iff->get_bytestream();
          GUTF8String fileid;
          char buffer[1024];
          int length;
          while((length=incl->read(buffer, 1024)))
            fileid += GUTF8String(buffer, length);
          for (int i=0; i<components.ids.size(); i++)
            if (fileid == components.ids[i] &&
                components.state[i] == SaveComponents::skipped)
              components.state[i] = SaveComponents::wanted;
        }
      iff->close_chunk();
    }
  iff->close_chunk();
  pool->clear_stream();
}

void
ddjvu_savejob_s::mark_included_files(DjVuFile *file)
{
  include_dependencies(file, components);
}

// Numeric destinations refer to the original page sequence.
static GUTF8String
remap_outline_url(const GUTF8String &url, const GP<DjVmDir> &dir,
                  const GTArray<int> &target, int pages)
{
  if (!url.length() || url[0] != '#')
    return url;
  const GUTF8String id=url.substr(1,url.length()-1);
  int end=0;
  long page=id.toLong(0,end,10);
  if (!id.length() || end!=(int)id.length() || id[0]<'0' || id[0]>'9')
    {
      GP<DjVmDir::File> file=dir->id_to_file(id);
      page=(file && file->is_page()) ? file->get_page_num()+1 : 0;
    }
  if (page>0 && page<=pages && target[(int)page-1])
    return GUTF8String("#")+GUTF8String(target[(int)page-1]);
  return GUTF8String();
}

// Walk backwards so each child's survival is known before its parent.
static GP<DjVmNav>
prune_outline(GPArray<DjVmNav::DjVuBookMark> &marks, const GTArray<int> &parent,
              const GTArray<int> &remaining, int count)
{
  for (int i=count-1; i>=0; --i)
    {
      if (remaining[i])
        G_THROW("Incomplete document outline");
      if (!marks[i]->url.length() && !marks[i]->count)
        marks[i]=0;
      else if (parent[i]>=0)
        ++marks[parent[i]]->count;
    }
  GP<DjVmNav> result=DjVmNav::create();
  for (int i=0; i<count; ++i)
    if (marks[i])
      result->append(marks[i]);
  if (!result->getBookMarkCount())
    return 0;
  return result;
}

// Copy in preorder. Retain a parent as a heading only when a child
// survives. Numeric local targets refer to the original page sequence.
static GP<DjVmNav>
subset_outline(DjVuDocument *doc, const bool *selected, int pages)
{
  GP<DjVmNav> src=doc->get_djvm_nav();
  if (!src || !src->getBookMarkCount())
    return 0;
  GP<DjVmDir> dir=doc->get_djvm_dir();
  GTArray<int> target(0,pages-1);
  int number=0;
  for (int i=0; i<pages; ++i)
    target[i]=selected[i] ? ++number : 0;
  const int count=src->getBookMarkCount();
  GPArray<DjVmNav::DjVuBookMark> marks(0,count-1);
  GTArray<int> parent(0,count-1), remaining(0,count-1);
  int top=-1;
  for (int i=0; i<count; ++i)
    {
      GP<DjVmNav::DjVuBookMark> mark;
      if (!src->getBookMark(mark,i))
        G_THROW("Cannot read document outline");
      while (top>=0 && !remaining[top])
        top=parent[top];
      parent[i]=top;
      if (top>=0)
        --remaining[top];
      remaining[i]=mark->count;
      top=i;
      const GUTF8String url=remap_outline_url(mark->url,dir,target,pages);
      marks[i]=DjVmNav::DjVuBookMark::create(0,mark->displayname,url);
    }
  return prune_outline(marks,parent,remaining,count);
}

namespace {
// Page numbers and component indexes are different in documents with
// shared dictionaries. Keep the page selection alive for outline remapping.
// The job retains mydoc throughout run(), so the document here is borrowed.
struct SavePlan
{
  DjVuDocument *doc;
  GTArray<bool> selected;
};
}

static void
select_save_pages(ddjvu_savejob_s &job, SavePlan &plan)
{
  DjVuDocument *doc = job.mydoc->state.doc;
  doc->wait_for_complete_init();
  plan.doc = doc;
  const int npages = doc->get_pages_num();
  plan.selected.resize(npages-1);
  const GUTF8String &pages = job.request.pages;
  if (!pages)
    {
      for (int pageno=0; pageno<npages; pageno++)
        plan.selected[pageno] = true;
    }
  else
    {
      const char *s = pages;
      while (*s && *s!='=')
        s += 1;
      for (int pageno=0; pageno<npages; pageno++)
        plan.selected[pageno] = false;
      if ((*s != '=') || !job.parse_pagespec(s+1, npages, (bool*)plan.selected))
        complain(pages,"Illegal page specification");
      if (doc->get_doc_type()==DjVuDocument::OLD_BUNDLED ||
          doc->get_doc_type()==DjVuDocument::OLD_INDEXED )
        complain(pages,"Saving subsets of obsolete formats is not supported");
    }
}

static void
select_save_components(const SavePlan &plan, SaveComponents &components)
{
  DjVuDocument *doc = plan.doc;
  int ncomps;
  if (doc->get_doc_type()==DjVuDocument::BUNDLED ||
      doc->get_doc_type()==DjVuDocument::INDIRECT)
    {
      GP<DjVmDir> dir = doc->get_djvm_dir();
      ncomps = dir->get_files_num();
      components.ids.resize(ncomps - 1);
      components.state.resize(ncomps - 1);
      components.files.resize(ncomps - 1);
      int pageno = 0;
      GPList<DjVmDir::File> flist = dir->get_files_list();
      GPosition pos=flist;
      for (int comp=0; comp<ncomps; ++pos, ++comp)
        {
          DjVmDir::File *file = flist[pos];
          components.ids[comp] = file->get_load_name();
          components.state[comp] = SaveComponents::skipped;
          if (file->is_page() && plan.selected[pageno++])
            components.state[comp] = SaveComponents::wanted;
        }
    }
  else
    {
      ncomps = plan.selected.size();
      components.state.resize(ncomps - 1);
      components.files.resize(ncomps - 1);
      for (int comp=0; comp<ncomps; ++comp)
        components.state[comp] = plan.selected[comp] ?
          SaveComponents::wanted : SaveComponents::skipped;
    }
}

// Count newly completed requests on the next pass. Scanning INCL chunks
// can grow the set of wanted components, even earlier in directory order.
static bool
request_save_components(ddjvu_savejob_s &job, DjVuDocument *doc)
{
  SaveComponents &components = job.components;
  const int count = components.state.size();
  int loaded = 0;
  int asked = 0;
  for (int i=0; i<count; ++i)
    {
      if (components.state[i] == SaveComponents::available)
        ++loaded;
      else if (components.state[i] == SaveComponents::requested)
        {
          if (!components.files[i]->is_data_present())
            ++asked;
          else
            {
              components.state[i] = SaveComponents::available;
              job.mark_included_files(components.files[i]);
            }
        }
    }
  int wanted = 0;
  for (int i=0; i<count; ++i)
    if (components.state[i] != SaveComponents::skipped)
      ++wanted;
  job.progress(loaded * 100 / wanted);
  if (wanted == loaded)
    return true;

  // Allow at most two outstanding downloads.
  for (int i=0; i<count && asked<2; ++i)
    if (components.state[i] == SaveComponents::wanted)
      {
        if (components.ids.size() > 0)
          components.files[i] = doc->get_djvu_file(components.ids[i]);
        else
          components.files[i] = doc->get_djvu_file(i);
        components.state[i] = SaveComponents::requested;
        if (!components.files[i]->is_data_present())
          ++asked;
      }
  return false;
}

static void
download_save_components(ddjvu_savejob_s &job, const SavePlan &plan)
{
  job.get_portcaster()->add_route(plan.doc, &job);
  SaveComponents &components = job.components;
  while (!job.mystop && !request_save_components(job, plan.doc))
    {
      // Recheck under the same monitor used by notify_file_flags_changed.
      GMonitorLock lock(&job.monitor);
      for (int i=0; i<components.state.size(); ++i)
        if (components.state[i] == SaveComponents::requested &&
            !components.files[i]->is_data_present())
          {
            job.monitor.wait();
            break;
          }
    }
  if (job.mystop)
    G_THROW(DataPool::Stop);
}

static GP<DjVmDoc>
assemble_save_subset(DjVuDocument *doc, SaveComponents &components)
{
  GP<DjVmDoc> djvm = DjVmDoc::create();
  GP<DjVmDir> dir = doc->get_djvm_dir();
  GPList<DjVmDir::File> flist = dir->get_files_list();
  GPosition pos=flist;
  int pageno = 0;
  for (int comp=0; comp<components.state.size(); ++pos, ++comp)
    {
      if (flist[pos]->is_page())
        pageno += 1;
      if (components.state[comp] != SaveComponents::skipped)
        {
          GP<DjVmDir::File> f = new DjVmDir::File(*flist[pos]);
          if (f->is_page() && f->get_save_name()==f->get_title())
            f->set_title(GUTF8String(pageno));
          GP<DjVuFile> file = components.files[comp];
          GP<DataPool> data = file->get_init_data_pool();
          djvm->insert_file(f, data);
        }
    }
  return djvm;
}

static void
write_save_document(SavePlan &plan, SaveComponents &components, SaveRequest &request)
{
  GP<DjVmDoc> djvm;
  if (!request.pages)
    djvm = plan.doc->get_djvm_doc();
  else
    djvm = assemble_save_subset(plan.doc, components);
  if (request.pages.length() && request.bookmarks)
    djvm->set_djvm_nav(subset_outline(plan.doc, (bool*)plan.selected, plan.selected.size()));
  if (request.output)
    djvm->write(request.output);
  else if (request.directory.is_valid() && request.filename.length() > 0)
    djvm->expand(request.directory, request.filename);
}

ddjvu_status_t
ddjvu_savejob_s::run()
{
  SavePlan plan;
  select_save_pages(*this, plan);
  select_save_components(plan, components);
  download_save_components(*this, plan);
  write_save_document(plan, components, request);
  return DDJVU_JOB_OK;
}


ddjvu_job_t *
ddjvu_document_save(ddjvu_document_t *document, FILE *output, 
                    int optc, const char * const * optv)
{
  ddjvu_savejob_s *job = 0;
  G_TRY
    {
      job = new ddjvu_savejob_s;
      job->request.bookmarks = false;
      ref(job);
      job->myctx = document->myctx;
      job->mydoc = document;
      bool indirect = false;
      // parse options
      while (optc>0)
        {
          GNativeString narg(optv[0]);
          GUTF8String uarg = narg;
          const char *s1 = (const char*)narg;
          if (s1[0] == '-') s1++;
          if (s1[0] == '-') s1++;
          // separate arguments
          if (!strncmp(s1, "page=", 5) ||
              !strncmp(s1, "pages=", 6) )
            {
              if (job->request.pages.length())
                complain(uarg,"multiple page specifications");
              job->request.pages = uarg;
            }
          else if (!strcmp(s1, "bookmarks"))
            job->request.bookmarks = true;
          else if (!strncmp(s1, "indirect=", 9))
            {
              GURL oname = GURL::Filename::UTF8(s1 + 9);
              job->request.directory = oname.base();
              job->request.filename = oname.fname();
              indirect = true;
            }
          else
            {
              complain(uarg, "Unrecognized option.");
            }
          // next option
          optc -= 1;
          optv += 1;
        }
      // go
      if (!indirect)
        job->request.output = ByteStream::create(output, "wb", false);
      else 
        job->request.output = 0;
      job->start();
    }
  G_CATCH(ex)
    {
      if (job) 
        unref(job);
      job = 0;
      ERROR1(document, ex);
    }
  G_ENDCATCH;
  return job;
}




// ----------------------------------------
// S-Expressions (generic)

static miniexp_t
miniexp_status(ddjvu_status_t status)
{
  if (status < DDJVU_JOB_OK)
    return miniexp_dummy;
  else if (status == DDJVU_JOB_STOPPED)
    return miniexp_symbol("stopped");
  else if (status > DDJVU_JOB_OK)
    return miniexp_symbol("failed");    
  return miniexp_nil;
}

static void
miniexp_protect(ddjvu_document_t *document, miniexp_t expr)
{
  GMonitorLock lock(&document->myctx->monitor);
  for(miniexp_t p=document->state.protect; miniexp_consp(p); p=miniexp_cdr(p))
    if (miniexp_car(p) == expr)
      return;
  if (miniexp_consp(expr) || miniexp_objectp(expr))
    document->state.protect = miniexp_cons(expr, document->state.protect);
}

void
ddjvu_miniexp_release(ddjvu_document_t *document, miniexp_t expr)
{
  GMonitorLock lock(&document->myctx->monitor);
  miniexp_t q = miniexp_nil;
  miniexp_t p = document->state.protect;
  while (miniexp_consp(p))
    {
      if (miniexp_car(p) != expr)
        q = p;
      else if (q)
        miniexp_rplacd(q, miniexp_cdr(p));
      else
        document->state.protect = miniexp_cdr(p);
      p = miniexp_cdr(p);
    }
}



// ----------------------------------------
// S-Expressions (outline)

static miniexp_t
outline_sub(const GP<DjVmNav> &nav, int &pos, int count)
{
  GP<DjVmNav::DjVuBookMark> entry;
  minivar_t p,q,s;
  while (count > 0 && pos < nav->getBookMarkCount())
    {
      nav->getBookMark(entry, pos++);
      q = outline_sub(nav, pos, entry->count);
      s = miniexp_string((const char*)(entry->url));
      q = miniexp_cons(s, q);
      s = miniexp_string((const char*)(entry->displayname));
      q = miniexp_cons(s, q);
      p = miniexp_cons(q, p);
      count--;
    }
  return miniexp_reverse(p);
}

miniexp_t
ddjvu_document_get_outline(ddjvu_document_t *document)
{
  G_TRY
    {
      ddjvu_status_t status = document->status();
      if (status != DDJVU_JOB_OK)
        return miniexp_status(status);
      DjVuDocument *doc = document->state.doc;
      if (doc)
        {
          GP<DjVmNav> nav = doc->get_djvm_nav();
          if (! nav) 
            return miniexp_nil;
          minivar_t result;
          int pos = 0;
          result = outline_sub(nav, pos, nav->getBookMarkCount());
          result = miniexp_cons(miniexp_symbol("bookmarks"), result);
          miniexp_protect(document, result);
          return result;
        }
    }
  G_CATCH(ex)
    {
      ERROR1(document, ex);
    }
  G_ENDCATCH;
  return miniexp_status(DDJVU_JOB_FAILED);
}




// ----------------------------------------
// S-Expressions (text)

static struct zone_names_s {
  const char *name;
  DjVuTXT::ZoneType ztype;
  char separator;
} zone_names[] = {
  { "page",   DjVuTXT::PAGE,      0 },
  { "column", DjVuTXT::COLUMN,    DjVuTXT::end_of_column },
  { "region", DjVuTXT::REGION,    DjVuTXT::end_of_region },
  { "para",   DjVuTXT::PARAGRAPH, DjVuTXT::end_of_paragraph },
  { "line",   DjVuTXT::LINE,      DjVuTXT::end_of_line },
  { "word",   DjVuTXT::WORD,      ' ' },
  { "char",   DjVuTXT::CHARACTER, 0 },
  { 0, (DjVuTXT::ZoneType)0 ,0 }
};

static miniexp_t
pagetext_sub(const GP<DjVuTXT> &txt, DjVuTXT::Zone &zone, 
             DjVuTXT::ZoneType detail)
{
  int zinfo;
  for (zinfo=0; zone_names[zinfo].name; zinfo++)
    if (zone.ztype == zone_names[zinfo].ztype)
      break;
  minivar_t p;
  minivar_t a;
  bool gather = zone.children.isempty();
  { // extra nesting for windows
    for (GPosition pos=zone.children; pos; ++pos)
      if (zone.children[pos].ztype > detail)
        gather = true;
  }
  if (gather)
    {
      const char *data = (const char*)(txt->textUTF8) + zone.text_start;
      int length = zone.text_length;
      if (length>0 && data[length-1]==zone_names[zinfo].separator)
        length -= 1;
      a = miniexp_substring(data, length);
      p = miniexp_cons(a, p);
    }
  else
    {
      for (GPosition pos=zone.children; pos; ++pos)
        {
          a = pagetext_sub(txt, zone.children[pos], detail);
          p = miniexp_cons(a, p);
        }
    }
  p = miniexp_reverse(p);
  const char *s = zone_names[zinfo].name;
  if (s)
    {
      p = miniexp_cons(miniexp_number(zone.rect.ymax), p);
      p = miniexp_cons(miniexp_number(zone.rect.xmax), p);
      p = miniexp_cons(miniexp_number(zone.rect.ymin), p);
      p = miniexp_cons(miniexp_number(zone.rect.xmin), p);
      p = miniexp_cons(miniexp_symbol(s), p);
      return p;
    }
  return miniexp_nil;
}

miniexp_t
ddjvu_document_get_pagetext(ddjvu_document_t *document, int pageno,
                            const char *maxdetail)
{
  G_TRY
    {
      ddjvu_status_t status = document->status();
      if (status != DDJVU_JOB_OK)
        return miniexp_status(status);
      DjVuDocument *doc = document->state.doc;
      if (doc)
        {
          document->state.pageinfoflag = true;
          GP<DjVuFile> file = doc->get_djvu_file(pageno);
          if (! file || ! file->is_data_present() )
            return miniexp_dummy;
          GP<ByteStream> bs = file->get_text();
          if (! bs)
            return miniexp_nil;
          GP<DjVuText> text = DjVuText::create();
          text->decode(bs);
          GP<DjVuTXT> txt = text->txt;
          if (! txt)
            return miniexp_nil;
          minivar_t result;
          DjVuTXT::ZoneType detail = DjVuTXT::CHARACTER;
          { // extra nesting for windows
            for (int i=0; zone_names[i].name; i++)
              if (maxdetail && !strcmp(maxdetail, zone_names[i].name))
                detail = zone_names[i].ztype;
          }
          result = pagetext_sub(txt, txt->page_zone, detail);
          miniexp_protect(document, result);
          return result;
        }
    }
  G_CATCH(ex)
    {
      ERROR1(document, ex);
    }
  G_ENDCATCH;
  return miniexp_status(DDJVU_JOB_FAILED);
}


// ----------------------------------------
// S-Expressions (annotations)

// The difficulty here lies with the syntax of strings in annotation chunks.
// - Early versions of djvu only had one possible escape 
//   sequence (\") in annotation strings. All other characters
//   are accepted literally until reaching the closing double quote.
// - Current versions of djvu understand the usual backslash escapes.
//   All non printable ascii characters must however be escaped.
//   This is a subset of the miniexp syntax.
// We first check if strings in the annotation chunk obey the modern syntax.
// The compatibility mode is turned on if they contain non printable ascii 
// characters or illegal backslash sequences. Function <anno_getc()> then 
// creates the proper escapes on the fly.


struct anno_dat_s {
  const char *s;
  char buf[8];
  int  blen;
  int  state;
  bool compat;
  bool eof;
};


static bool
anno_compat(const char *s)
{
  int state = 0;
  bool compat = false;
  while (s && *s && !compat)
    {
      int i = (int)(unsigned char)*s++;
      switch(state)
        {
        case 0:
          if (i == '\"')
            state = '\"';
          break;
        case '\"':
          if (i == '\"')
            state = 0;
          else if (i == '\\')
            state = '\\';
          else if (isascii(i) && !isprint(i))
            compat = true;
          break;
        case '\\':
          if (!strchr("01234567abtnvfr\"\\",i))
            compat = true;
          state = '\"';
          break;
        }
    }
  return compat;
}


// Compatibility reads return the leading backslash now and queue the
// rest of the escape for subsequent reads. Preserve a literal backslash
// before an unknown escape in the original annotation.
static int
anno_octal(anno_dat_s &data, int c, bool literal_backslash)
{
  char *digits = data.buf;
  if (literal_backslash)
    *digits++ = '\\';
  *digits++ = '0' + ((c >> 6) & 7);
  *digits++ = '0' + ((c >> 3) & 7);
  *digits++ = '0' + (c & 7);
  data.blen = digits - data.buf;
  return '\\';
}

static int
anno_fgetc(miniexp_io_t *io)
{
  struct anno_dat_s *anno_dat_p = (struct anno_dat_s*)(io->data[0]);
  struct anno_dat_s &anno_dat = *anno_dat_p;
  if (anno_dat.blen>0)
    {
      anno_dat.blen--;
      char c = anno_dat.buf[0];
      for (int i=0; i<anno_dat.blen; i++)
        anno_dat.buf[i] = anno_dat.buf[i+1];
      return c;
    }
  if (! *anno_dat.s)
    return EOF;
  int c = (int)(unsigned char)*anno_dat.s++;
  if (anno_dat.compat)
    {
      switch (anno_dat.state)
        {
        case 0:
          if (c == '\"') 
            anno_dat.state = '\"';
          break;
        case '\"':
          if (c == '\"') 
            anno_dat.state = 0;
          else if (c == '\\')
            anno_dat.state = '\\';
          else if (isascii(c) && !isprint(c))
            return anno_octal(anno_dat, c, false);
          break;
        case '\\':
          anno_dat.state = '\"';
          if (c != '\"')
            return anno_octal(anno_dat, c, true);
          break;
        }
    }
  return c;
}


static int
anno_ungetc(miniexp_io_t *io, int c)
{
  if (c == EOF)
    return EOF;
  struct anno_dat_s *anno_dat_p = (struct anno_dat_s*)(io->data[0]);
  struct anno_dat_s &anno_dat = *anno_dat_p;
  if (anno_dat.blen>=(int)sizeof(anno_dat.buf))
    return EOF;
  for (int i=anno_dat.blen; i>0; i--)
    anno_dat.buf[i] = anno_dat.buf[i-1];
  anno_dat.blen += 1;
  anno_dat.buf[0] = c;
  return c;
}


// MiniExp strings can contain arbitrary bytes, including those introduced
// by octal escapes. Normalize only the document reader's fresh expressions.
// Keep the public MiniExp input and binary string APIs byte-preserving.
static miniexp_t
anno_string(miniexp_t item)
{
  const char *s = 0;
  const size_t size = miniexp_to_lstr(item, &s);
  if (!s || TextCodec::valid(s, size)) return item;
  const GUTF8String clean = TextCodec::decode(s, size, TextCodec::IgnoreOffsets(), false);
  return miniexp_lstring(clean.length(), (const char *)clean);
}

static void
anno_strings(miniexp_t cell)
{
  // The caller roots the whole tree. Traverse nested and dotted pairs
  // without recursing on the nesting depth of the input.
  minivar_t pending;
  while (miniexp_consp(cell))
    {
      miniexp_t head = miniexp_car(cell);
      miniexp_t tail = miniexp_cdr(cell);
      if (miniexp_stringp(head)) miniexp_rplaca(cell, anno_string(head));
      if (miniexp_stringp(tail)) miniexp_rplacd(cell, anno_string(tail));
      if (miniexp_consp(head))
        {
          if (miniexp_consp(tail)) pending = miniexp_cons(tail, pending);
          cell = head;
        }
      else if (miniexp_consp(tail)) cell = tail;
      else
        {
          cell = miniexp_car(pending);
          pending = miniexp_cdr(pending);
        }
    }
}

static void
anno_sub(ByteStream *bs, miniexp_t &result)
{
  const GUTF8String raw = bs->getAsUTF8();
  // Prepare 
  miniexp_t a;
  struct anno_dat_s anno_dat;
  anno_dat.s = (const char*)raw;
  anno_dat.compat = anno_compat(anno_dat.s);
  anno_dat.blen = 0;
  anno_dat.state = 0;
  anno_dat.eof = false;
  miniexp_io_t io;
  miniexp_io_init(&io);
  io.data[0] = (void*)&anno_dat;
  io.fgetc = anno_fgetc;
  io.ungetc = anno_ungetc;
  io.p_macrochar = 0;
  io.p_diezechar = 0;
  io.p_macroqueue = 0;
  // Read
  while (* anno_dat.s )
    if ((a = miniexp_read_r(&io)) != miniexp_dummy)
      result = miniexp_cons(a, result);
}


static miniexp_t
get_bytestream_anno(GP<ByteStream> annobs)
{
  if (! (annobs && annobs->size()))
    return miniexp_nil;
  GP<IFFByteStream> iff = IFFByteStream::create(annobs);
  GUTF8String chkid;
  minivar_t result;
  while (iff->get_chunk(chkid))
    {
      GP<ByteStream> bs;
      if (chkid == "ANTa") 
        bs = iff->get_bytestream();
      else if (chkid == "ANTz")
        bs = BSByteStream::create(iff->get_bytestream());
      if (bs)
        anno_sub(bs, result);
      iff->close_chunk();
    }
  anno_strings(result);
  return miniexp_reverse(result);
}


static miniexp_t
get_file_anno(GP<DjVuFile> file)
{
  // Make sure all data is present
  if (! file || ! file->is_all_data_present())
    {
      if (file && file->is_data_present())
        {
          if (! file->are_incl_files_created())
            file->process_incl_chunks();
          if (! file->are_incl_files_created())
            {
              if (file->get_flags() & DjVuFile::STOPPED)
                return miniexp_status(DDJVU_JOB_STOPPED);
              return miniexp_status(DDJVU_JOB_FAILED);
            }
        }
      return miniexp_dummy;
    }
  // Access annotation data
  return get_bytestream_anno(file->get_merged_anno());
}


miniexp_t
ddjvu_document_get_pageanno(ddjvu_document_t *document, int pageno)
{
  G_TRY
    {
      ddjvu_status_t status = document->status();
      if (status != DDJVU_JOB_OK)
        return miniexp_status(status);
      DjVuDocument *doc = document->state.doc;
      if (doc)
        {
          document->state.pageinfoflag = true;
          minivar_t result = get_file_anno( doc->get_djvu_file(pageno) );
          if (miniexp_consp(result))
            miniexp_protect(document, result);
          return result;
        }
    }
  G_CATCH(ex)
    {
      ERROR1(document, ex);
    }
  G_ENDCATCH;
  return miniexp_status(DDJVU_JOB_FAILED);
}


miniexp_t
ddjvu_document_get_anno(ddjvu_document_t *document, int compat)
{
  G_TRY
    {
      ddjvu_status_t status = document->status();
      if (status != DDJVU_JOB_OK)
        return miniexp_status(status);
      DjVuDocument *doc = document->state.doc;
      if (doc)
        {
#if EXPERIMENTAL_DOCUMENT_ANNOTATIONS
          // not yet implemented
          GP<ByteStream> anno = doc->get_document_anno();
          if (anno)
            return get_bytestream_anno(anno);
#endif
          if (compat)
            {
              // look for shared annotations
              int doc_type = doc->get_doc_type();
              if (doc_type != DjVuDocument::BUNDLED &&
                  doc_type != DjVuDocument::INDIRECT )
                return miniexp_nil;
              GP<DjVmDir> dir = doc->get_djvm_dir();
              int filenum = dir->get_files_num();
              GP<DjVmDir::File> fdesc;
              for (int i=0; i<filenum; i++)
                {
                  GP<DjVmDir::File> f = dir->pos_to_file(i);
                  if (!f->is_shared_anno())
                    continue;
                  if (fdesc)
                    return miniexp_nil;
                  fdesc = f;
                }
              if (fdesc)
                {
                  GUTF8String id = fdesc->get_load_name();
                  return get_file_anno(doc->get_djvu_file(id));
                }
            }
          return miniexp_nil;
        }
    }
  G_CATCH(ex)
    {
      ERROR1(document, ex);
    }
  G_ENDCATCH;
  return miniexp_status(DDJVU_JOB_FAILED);
}




/* ------ helpers for annotations ---- */

static const char *
simple_anno_sub(miniexp_t p, miniexp_t s, int i)
{
  const char *result = 0;
  while (miniexp_consp(p))
    {
      miniexp_t a = miniexp_car(p);
      p = miniexp_cdr(p);
      if (miniexp_car(a) == s)
        {
          miniexp_t q = miniexp_nth(i, a);
          if (miniexp_symbolp(q))
            result = miniexp_to_name(q);
        }
    }
  return result;
}

const char *
ddjvu_anno_get_bgcolor(miniexp_t p)
{
  return simple_anno_sub(p, miniexp_symbol("background"), 1);
}

const char *
ddjvu_anno_get_zoom(miniexp_t p)
{
  return simple_anno_sub(p, miniexp_symbol("zoom"), 1);
}

const char *
ddjvu_anno_get_mode(miniexp_t p)
{
  return simple_anno_sub(p, miniexp_symbol("mode"), 1);
}

const char *
ddjvu_anno_get_horizalign(miniexp_t p)
{
  return simple_anno_sub(p, miniexp_symbol("align"), 1);
}

const char *
ddjvu_anno_get_vertalign(miniexp_t p)
{
  return simple_anno_sub(p, miniexp_symbol("align"), 2);
}

miniexp_t *
ddjvu_anno_get_hyperlinks(miniexp_t annotations)
{
  miniexp_t p;
  miniexp_t s_maparea = miniexp_symbol("maparea");
  int i = 0;
  for (p = annotations; miniexp_consp(p); p = miniexp_cdr(p))
    if (miniexp_caar(p) == s_maparea)
      i += 1;
  miniexp_t *k = (miniexp_t*)malloc((1+i)*sizeof(miniexp_t));
  if (! k) return 0;
  i = 0;
  for (p = annotations; miniexp_consp(p); p = miniexp_cdr(p))
    if (miniexp_caar(p) == s_maparea)
      k[i++] = miniexp_car(p);
  k[i] = 0;
  return k;
}

static void
metadata_sub(miniexp_t p, GMap<miniexp_t,miniexp_t> &m)
{
  miniexp_t s_metadata = miniexp_symbol("metadata");
  while (miniexp_consp(p))
    {
      if (miniexp_caar(p) == s_metadata)
        {
          miniexp_t q = miniexp_cdar(p);
          while (miniexp_consp(q))
            {
              miniexp_t a = miniexp_car(q);
              q = miniexp_cdr(q);
              if (miniexp_consp(a) && 
                  miniexp_symbolp(miniexp_car(a)) &&
                  miniexp_stringp(miniexp_cadr(a)) )
                {
                  m[miniexp_car(a)] = miniexp_cadr(a);
                }
            }
        }
      p = miniexp_cdr(p);
    }
}

miniexp_t *
ddjvu_anno_get_metadata_keys(miniexp_t p)
{
  minivar_t l;
  GMap<miniexp_t,miniexp_t> m;
  metadata_sub(p, m);
  int i = m.size();
  miniexp_t *k = (miniexp_t*)malloc((1+i)*sizeof(miniexp_t));
  if (! k) return 0;
  i = 0;
  for (GPosition p=m; p; ++p)
    k[i++] = m.key(p);
  k[i] = 0;
  return k;
}

const char *
ddjvu_anno_get_metadata(miniexp_t p, miniexp_t key)
{
  GMap<miniexp_t,miniexp_t> m;
  metadata_sub(p, m);
  if (m.contains(key))
    return miniexp_to_str(m[key]);
  return 0;
}

const char *
ddjvu_anno_get_xmp(miniexp_t p)
{
  miniexp_t s = miniexp_symbol("xmp");
  while (miniexp_consp(p))
    {
      miniexp_t a = miniexp_car(p);
      p = miniexp_cdr(p);
      if (miniexp_car(a) == s)
        {
          miniexp_t q = miniexp_nth(1, a);
          if (miniexp_stringp(q))
            return miniexp_to_str(q);
        }
    }
  return 0;
}


// ----------------------------------------
// Backdoors

GP<DjVuImage>
ddjvu_get_DjVuImage(ddjvu_page_t *page)
{
  return page->img;
}


GP<DjVuDocument>
ddjvu_get_DjVuDocument(ddjvu_document_t *document)
{
  return document->state.doc;
}

DDJVUAPI miniexp_t
 ddjvu_get_anno_from_ByteStream(GP<ByteStream> annobs)
{
  return get_bytestream_anno(annobs);
}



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

#include "DataPool.h"
#include "IFFByteStream.h"
#include "GString.h"
#include "GOS.h"
#include "GURL.h"
#include "debug.h"
#include <cstring>

#ifndef macintosh
# include <sys/types.h>
#endif

#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif

const char * DataPool::Stop = ERR_MSG("STOP");

static void
// call_callback(void (* callback)(GP<GPEnabled> &), GP<GPEnabled> cl_data)
call_callback(void (* callback)(void *), void *cl_data)
{
   G_TRY
   {
      if (callback)
        callback(cl_data);
   } G_CATCH_ALL {} G_ENDCATCH;
}


//****************************************************************************
//****************************** OpenFiles ***********************************
//****************************************************************************

#define MAX_OPEN_FILES	15

// A file has two independent lock domains. Reads and seeks must be
// serialized, whereas registering a pool does not touch the stream.
struct StreamClients
{
  GPList<DataPool> pools;
  GCriticalSection lock;
};

namespace {
void detach_clients(StreamClients &clients)
{
  GCriticalSectionLock lock(&clients.lock);
  GPList<DataPool> &pools = clients.pools;
  for (GPosition pos = pools; pos; ++pos)
    if (pools[pos])
      pools[pos]->clear_stream(false);
  pools.empty();
}

int attach_client(StreamClients &clients, const GP<DataPool> &pool)
{
  GCriticalSectionLock lock(&clients.lock);
  GPList<DataPool> &pools = clients.pools;
  if (!pools.contains(pool))
    pools.append(pool);
  return pools.size();
}

int detach_client(StreamClients &clients, const GP<DataPool> &pool)
{
  GCriticalSectionLock lock(&clients.lock);
  GPList<DataPool> &pools = clients.pools;
  GPosition pos;
  if (pools.search(pool, pos))
    pools.del(pos);
  return pools.size();
}
} // namespace

class DataPool::OpenFiles_File : public GPEnabled
{
public:
  GURL url;
  GP<ByteStream> stream;
  GCriticalSection stream_lock;
  StreamClients clients;
  unsigned long open_time;

  int	add_pool(GP<DataPool> &pool);
  int	del_pool(GP<DataPool> &pool);
  
  OpenFiles_File(const GURL &url, GP<DataPool> &pool);
  ~OpenFiles_File(void) override;
  void clear_stream(void);
};

// The registry limits the number of open streams. Eviction disconnects
// every pool using the oldest stream. The next read opens it again.
class DataPool::OpenFiles : public GPEnabled
{
private:
   static OpenFiles *global_ptr;
public:
   static OpenFiles	* get(void);
   void publish() { global_ptr = this; }
   ~OpenFiles() override { if (global_ptr == this) global_ptr = 0; }

      // Opens the specified file if necessary (or finds an already open one)
      // and returns it. The caller (pool) is stored in the list associated
      // with the stream. Whenever OpenFiles decides, that this stream
      // had better be closed, it will order every pool from the list to
      // ZERO their references to it
   GP<DataPool::OpenFiles_File> request_stream(const GURL &url, GP<DataPool> pool);
      // If there are more than MAX_OPEN_FILES open, close the oldest.
   void		prune(void);
      // Removes the pool from the list associated with the stream.
      // If there is nobody else using this stream, the stream will
      // be closed too.
   void		stream_released(GP<ByteStream> &stream, GP<DataPool> pool);

   void 	close_all(void);
};

DataPool::OpenFiles * DataPool::OpenFiles::global_ptr;

// Eviction uses the time the open started, not the last read time.
static GP<ByteStream>
open_cached_file(const GURL &url, unsigned long &opened)
{
  opened = GOS::ticks();
  return ByteStream::create(url, "rb");
}

DataPool::OpenFiles_File::OpenFiles_File(const GURL &xurl, GP<DataPool> &pool) : url(xurl)
{
   DEBUG_MSG("DataPool::OpenFiles_File::OpenFiles_File(): Opening file '" << url << "'\n");
   DEBUG_MAKE_INDENT(3);
   
   stream = open_cached_file(url, open_time);
   add_pool(pool);
}

DataPool::OpenFiles_File::~OpenFiles_File(void)
{
   DEBUG_MSG("DataPool::OpenFiles_File::~OpenFiles_File(): Closing file '" << url << "'\n");
   DEBUG_MAKE_INDENT(3);
   clear_stream();
}

void
DataPool::OpenFiles_File::clear_stream(void)
{
  detach_clients(clients);
}

int
DataPool::OpenFiles_File::add_pool(GP<DataPool> &pool)
{
  DEBUG_MSG("DataPool::OpenFiles_File::add_pool: pool=" << (void *) pool << "\n");
  DEBUG_MAKE_INDENT(3);
  return attach_client(clients, pool);
}

int
DataPool::OpenFiles_File::del_pool(GP<DataPool> &pool)
{
  DEBUG_MSG("DataPool::OpenFiles_File::del_pool: pool=" << (void *) pool << "\n");
  DEBUG_MAKE_INDENT(3);
  return detach_client(clients, pool);
}

namespace {
using OpenFile = DataPool::OpenFiles_File;

struct OpenFileRegistry
{
  DataPool::OpenFiles facade;
  GPList<OpenFile> files;
  GCriticalSection lock;

  // Publish only after the list and lock have been constructed.
  OpenFileRegistry() { facade.publish(); }
};

// Pools can release streams from static destructors. Keep the single
// allocation alive for the process. C++11 guards concurrent first use.
OpenFileRegistry &open_file_registry()
{
  static OpenFileRegistry *const registry = new OpenFileRegistry;
  return *registry;
}

// These operations run under the registry lock. Keep the first entry
// on a tie, including when several files open within one clock tick.
void prune_streams()
{
  GPList<OpenFile> &files = open_file_registry().files;
  while (files.size() > MAX_OPEN_FILES)
    {
      unsigned long oldest_time = GOS::ticks();
      GPosition oldest = files;
      for (GPosition pos = files; pos; ++pos)
        if (files[pos]->open_time < oldest_time)
          {
            oldest_time = files[pos]->open_time;
            oldest = pos;
          }
      files[oldest]->clear_stream();
      files.del(oldest);
    }
}

GP<OpenFile> acquire_stream(DataPool::OpenFiles &cache,
                            const GURL &url, GP<DataPool> &pool)
{
  OpenFileRegistry &registry = open_file_registry();
  GCriticalSectionLock lock(&registry.lock);
  GP<OpenFile> file;
  for (GPosition pos = registry.files; pos; ++pos)
    if (registry.files[pos]->url == url)
      {
        file = registry.files[pos];
        break;
      }
  if (!file)
    {
      file = new OpenFile(url, pool);
      registry.files.append(file);
      cache.prune();
    }
  file->add_pool(pool);
  return file;
}

void release_stream(const GP<ByteStream> &stream, GP<DataPool> &pool)
{
  OpenFileRegistry &registry = open_file_registry();
  GCriticalSectionLock lock(&registry.lock);
  for (GPosition pos = registry.files; pos; )
    {
      GPosition current = pos;
      ++pos;
      GP<OpenFile> file = registry.files[current];
      if (file->stream == stream && !file->del_pool(pool))
        registry.files.del(current);
    }
}

// Dropping the registry references leaves streams held elsewhere alive.
void release_all_streams()
{
  OpenFileRegistry &registry = open_file_registry();
  GCriticalSectionLock guard(&registry.lock);
  registry.files.empty();
}
} // namespace

inline DataPool::OpenFiles *
DataPool::OpenFiles::get(void)
{
   DEBUG_MSG("DataPool::OpenFiles::get()\n");
   DEBUG_MAKE_INDENT(3);
   open_file_registry();
   return global_ptr;
}

void
DataPool::OpenFiles::prune(void)
{
  prune_streams();
}

GP<DataPool::OpenFiles_File>
DataPool::OpenFiles::request_stream(const GURL &url, GP<DataPool> pool)
{
  DEBUG_MSG("DataPool::OpenFiles::request_stream(): url='" << url << "'\n");
  DEBUG_MAKE_INDENT(3);
  return acquire_stream(*this, url, pool);
}

void
DataPool::OpenFiles::stream_released(GP<ByteStream> &stream, GP<DataPool> pool)
{
  DEBUG_MSG("DataPool::OpenFiles::stream_release: stream="
            << (void *)stream << " pool=" << (void *)pool << "\n");
  DEBUG_MAKE_INDENT(3);
  release_stream(stream, pool);
}

void
DataPool::OpenFiles::close_all(void)
{
  DEBUG_MSG("DataPool::OpenFiles::close_all\n");
  DEBUG_MAKE_INDENT(3);
  release_all_streams();
}

//****************************************************************************
//******************************** FCPools ***********************************
//****************************************************************************

// Keep each URL's pools and their recursive lock together. Only FCPools
// controls the lock scope and inspects a DataPool's private byte range.
struct FilePoolRegistry
{
#if defined(__MINGW32__) && defined(__clang__)
  __attribute__((always_inline)) FilePoolRegistry() = default;
#endif
  GMap<GURL, GPList<DataPool> > files;
  GCriticalSection lock;
};

namespace {
// Releasing a reference can reenter the registry. Never carry a position
// across a deletion, even when removing just one pool from a list.
bool discard_unused_pool(FilePoolRegistry &registry)
{
  for (GPosition file = registry.files; file; ++file)
    {
      GPList<DataPool> &pools = registry.files[file];
      if (pools.isempty())
        {
          registry.files.del(file);
          return true;
        }
      for (GPosition pos = pools; pos; ++pos)
        if (pools[pos]->get_count() < 2)
          {
            pools.del(pos);
            return true;
          }
    }
  return false;
}

void register_pool(FilePoolRegistry &registry, const GURL &url, const GP<DataPool> &pool)
{
  GPList<DataPool> &pools = registry.files[url];
  if (!pools.contains(pool))
    pools.append(pool);
}

void unregister_pool(FilePoolRegistry &registry, const GURL &url, const GP<DataPool> &pool)
{
  GPosition file = registry.files.contains(url);
  if (!file)
    return;
  GPList<DataPool> &pools = registry.files[file];
  GPosition pos;
  while (pools.search(pool, pos))
    pools.del(pos);
  if (pools.isempty())
    registry.files.del(file);
}

template<class Matches>
GP<DataPool> find_pool(const FilePoolRegistry &registry, const GURL &url, Matches matches)
{
  const GPosition file = registry.files.contains(url);
  if (file)
    {
      const GPList<DataPool> &pools = registry.files[file];
      for (GPosition pos = pools; pos; ++pos)
        if (matches(*pools[pos]))
          return pools[pos];
    }
  return GP<DataPool>();
}

void load_registered_pools(const FilePoolRegistry &registry, const GURL &url)
{
  const GPosition file = registry.files.contains(url);
  if (file)
    {
      // load_file unregisters each pool, so iterate a snapshot.
      const GPList<DataPool> pools = registry.files[file];
      for (GPosition pos = pools; pos; ++pos)
        pools[pos]->load_file();
    }
}
} // namespace

/** This class is used to maintain a list of DataPools connected to a file.
    It's important to have this list if we want to do something with this file
    like to modify it or just erase. Since any modifications of the file
    will break DataPools directly connected to it, it would be nice to have
    a mechanism for signaling all the related DataPools to read data into
    memory. This is precisely the purpose of this class. */
class FCPools
{
private:
   FilePoolRegistry registry;

   static FCPools	* global_ptr;
public:
#if defined(__MINGW32__) && defined(__clang__)
   // Do not export the private registry constructor from LLVM-MinGW DLLs.
   __attribute__((always_inline)) FCPools() = default;
#endif
   static FCPools *	get(void);
      // Adds the <furl, pool> pair into the list
   void		add_pool(const GURL &furl, GP<DataPool> pool);
      // Removes the <furl, pool> pair from the list
   void		del_pool(const GURL &furl, GP<DataPool> pool);
      // Looks for the list of DataPools connected to 'furl' and makes
      // each of them load the contents of the file into memory
   void		load_file(const GURL &url);
      // Retrieve a local URL, if available.
   GP<DataPool> get_pool(const GURL &url, int start, int length);
   void clean(void);
};

void
FCPools::clean(void)
{
  GCriticalSectionLock lock(&registry.lock);
  static bool cleaning = false;
  if (cleaning)
    return;
  cleaning = true;
  while (discard_unused_pool(registry))
    continue;
  cleaning = false;
}

void
FCPools::add_pool(const GURL &url, GP<DataPool> pool)
{
  DEBUG_MSG("FCPools::add_pool: url='" << url << "' pool=" << (void *)pool << "\n");
  DEBUG_MAKE_INDENT(3);
  GCriticalSectionLock lock(&registry.lock);
  if (url.is_local_file_url())
    register_pool(registry, url, pool);
  clean();
}

GP<DataPool>
FCPools::get_pool(const GURL &url, int start, int length)
{
  DEBUG_MSG("FCPools::get_pool: url='" << url << "\n");
  DEBUG_MAKE_INDENT(3);
  if (!url.is_local_file_url())
    return GP<DataPool>();
  GCriticalSectionLock lock(&registry.lock);
  // Retain the match while cleaning up the other entries.
  GP<DataPool> result = find_pool(registry, url, [start, length](const DataPool &pool) {
    return start == pool.range.start && (length < 0 || length == pool.range.length);
  });
  clean();
  return result;
}

void
FCPools::del_pool(const GURL &url, GP<DataPool> pool)
{
  DEBUG_MSG("FCPools::del_pool: url='" << url << "' pool=" << (void *)pool << "\n");
  DEBUG_MAKE_INDENT(3);
  GCriticalSectionLock lock(&registry.lock);
  clean();
  if (url.is_local_file_url())
    unregister_pool(registry, url, pool);
}

void
FCPools::load_file(const GURL &url)
{
  DEBUG_MSG("FCPools::load_file: url='" << url << "'\n");
  DEBUG_MAKE_INDENT(3);
  GCriticalSectionLock lock(&registry.lock);
  clean();
  if (url.is_local_file_url())
    load_registered_pools(registry, url);
}

FCPools	* FCPools::global_ptr;

// close_all() uses both registries. Give the file-to-pool lookup the
// same first-use guarantee, without exporting a guard from inline get().
static FCPools *
file_pools(FCPools *&slot)
{
  static FCPools *const instance = (slot = new FCPools());
  return instance;
}

#if defined(__MINGW32__) && defined(__clang__)
__attribute__((always_inline))
#endif
inline FCPools *
FCPools::get(void)
{
  return file_pools(global_ptr);
}

//****************************************************************************
//****************************** BlockList ***********************************
//****************************************************************************

// Since data can be added to the DataPool at any offset now, there may
// be white spots, which contain illegal data. This class is to contain
// the list of valid and invalid regions.
// The class is basically a list of integers. Abs(integer)=size of the
// block. If the integer is positive, data for the block is known.
// Otherwise it's unkown.

class DataPool::BlockList
{
         // See comments in .cpp file.
private:
   GCriticalSection  lock;
   GList<int>        list;
public:
   BlockList() {};
   void              clear(void);
   void              add_range(int start, int length);
   int               get_bytes(int start, int length) const;
   int               get_range(int start, int length) const;
friend class DataPool;
};

void
DataPool::BlockList::clear(void)
{
  DEBUG_MSG("DataPool::BlockList::clear()\n");
  DEBUG_MAKE_INDENT(3);
   GCriticalSectionLock lk(&lock);
   list.empty();
}

// Split one missing block into an optional gap, known bytes and an
// optional trailing gap. Leave pos on the last piece of the old block.
static void
fill_gap(GList<int> &blocks, GPosition &pos, int begin, int end,
         int first, int limit)
{
  if (begin < first)
    {
      blocks[pos] = -(first - begin);
      blocks.insert_after(pos, 0);
      ++pos;
      begin = first;
    }
  if (end > limit)
    {
      blocks[pos] = limit - begin;
      blocks.insert_after(pos, -(end - limit));
      ++pos;
    }
  else
    blocks[pos] = end - begin;
}

static void
merge_blocks(GList<int> &blocks)
{
  for (GPosition pos=blocks; pos;)
    {
      GPosition next=pos;
      ++next;
      while (next && (blocks[pos] < 0) == (blocks[next] < 0))
        {
          blocks[pos] += blocks[next];
          GPosition old=next;
          ++next;
          blocks.del(old);
        }
      pos=next;
    }
}

void
DataPool::BlockList::add_range(int start, int length)
{
  DEBUG_MSG("DataPool::BlockList::add_range: start=" << start << " length=" << length << "\n");
  DEBUG_MAKE_INDENT(3);
  if (start<0)
    G_THROW( ERR_MSG("DataPool.neg_start") );
  if (length<=0)
    G_THROW( ERR_MSG("DataPool.bad_length") );
  GCriticalSectionLock lk(&lock);
  const int limit = start + length;
  int end = 0;
  for (GPosition pos=list; pos && end<limit; ++pos)
    {
      const int begin = end;
      const int size = list[pos];
      end += abs(size);
      if (size<0 && end>start)
        fill_gap(list, pos, begin, end, start, limit);
    }
  if (end < start)
    {
      list.append(-(start-end));
      list.append(length);
    }
  else if (end < limit)
    list.append(limit-end);
  merge_blocks(list);
}

int
DataPool::BlockList::get_bytes(int start, int length) const
      // Returns the number of bytes of data available in the range
      // [start, start+length[. There may be holes between data chunks
{
  DEBUG_MSG("DataPool::BlockList::get_bytes: start=" << start << " length=" << length << "\n");
  DEBUG_MAKE_INDENT(3);

   if (length<0)
     G_THROW( ERR_MSG("DataPool.bad_length") );

   GCriticalSectionLock lk((GCriticalSection *) &lock);
   int bytes=0;
   int block_start=0, block_end=0;
   for(GPosition pos=list;pos && block_start<start+length;++pos)
   {
      int size=list[pos];
      block_end=block_start+abs(size);
      if (size>0)
	{
	  if (block_start<start)
	    {
	      if (block_end>=start && block_end<start+length)
		bytes+=block_end-start;
	      else if (block_end>=start+length)
		bytes+=length;
	    }
	  else
	    {
	      if (block_end<=start+length)
		bytes+=block_end-block_start;
	      else bytes+=start+length-block_start;
	    }
	}
      block_start=block_end;
   }
   return bytes;
}

int
DataPool::BlockList::get_range(int start, int length) const
      // Finds a range covering offset=start and returns the length
      // of intersection of this range with [start, start+length[
      // 0 is returned if nothing can be found
{
  DEBUG_MSG("DataPool::BlockList::get_range: start=" << start << " length=" << length << "\n");
  DEBUG_MAKE_INDENT(3);
   if (start<0)
     G_THROW( ERR_MSG("DataPool.neg_start") );
   if (length<=0)
      G_THROW( ERR_MSG("DataPool.bad_length") );

   GCriticalSectionLock lk((GCriticalSection *) &lock);
   int block_start=0, block_end=0;
   for(GPosition pos=list;pos && block_start<start+length;++pos)
     {
       int size=list[pos];
       block_end=block_start+abs(size);
       if (block_start<=start && block_end>start)
	 {
	   if (size<0)
	     return -1;
	   else if (block_end>start+length)
	     return length;
	   else
	     return block_end-start;
	 }
       block_start=block_end;
     }
   return 0;
}

//****************************************************************************
//******************************* DataPool ***********************************
//****************************************************************************

class DataPool::Reader : public GPEnabled
{
public:
   GEvent event;
   bool reenter_flag;
   int  offset;
   int  size;
   Reader() : reenter_flag(false), offset(0), size(-1){};
   Reader(int offset_in, int size_in=-1) :
   reenter_flag(false), offset(offset_in), size(size_in) {};
   ~Reader() override {};
};

class DataPool::Trigger : public GPEnabled
{
public:
   GSafeFlags disabled;
   int  start, length;
//   void (* callback)(GP<GPEnabled> &);
   void (* callback)(void *);
//   GP<GPEnabled> cl_data;
   void *cl_data;

   Trigger() : start(0), length(-1), callback(0), cl_data(0) {};
   Trigger(int xstart, int xlength,
//   void (* xcallback)(GP<GPEnabled> &), GP<GPEnabled> xcl_data) :
   void (* xcallback)(void *), void *xcl_data) :
      start(xstart), length(xlength), callback(xcallback), cl_data(xcl_data) {};
   ~Trigger() override {};
};

namespace {
using Reader = DataPool::Reader;
using Trigger = DataPool::Trigger;
using Callback = void (*)(void *);

// Both queues keep a strong reference until the wait or callback is over.
template<class Queue, class T>
void enqueue(Queue &queue, const GP<T> &item)
{
  GCriticalSectionLock guard(&queue.lock);
  queue.list.append(item);
}

template<class Queue, class T>
void remove_pending(Queue &queue, const GP<T> &item)
{
  GCriticalSectionLock guard(&queue.lock);
  GPosition pos;
  if (queue.list.search(item, pos))
    queue.list.del(pos);
}

// Scope ends before get_data retries the read, including on an exception.
template<class Queue>
class WaitingReader
{
  Queue &queue;
  const GP<Reader> &reader;
public:
  WaitingReader(Queue &q, const GP<Reader> &r) : queue(q), reader(r)
  { enqueue(queue, reader); }
  ~WaitingReader() { remove_pending(queue, reader); }
};

// The caller holds the queue lock. A null filter wakes all readers,
// including those waiting for a change in EOF or stop state.
template<class Queue>
void signal_readers(const Queue &queue, const DataPool::BlockList *filter,
                    bool restart = false)
{
  for (GPosition pos = queue.list; pos; ++pos)
    {
      Reader &reader = *queue.list[pos];
      if (!filter || filter->get_bytes(reader.offset, 1))
        {
          if (restart)
            reader.reenter_flag = true;
          reader.event.set();
        }
    }
}

template<class State, class Queue>
void await_data(const DataPool &source, const State &state,
                const DataPool::BlockList &blocks, Queue &queue,
                const GP<Reader> &pending)
{
  WaitingReader<Queue> waiting(queue, pending);
  Reader &reader = *pending;
  for (;;)
    {
      if (state.stop)
        G_THROW(DataPool::Stop);
      if (reader.reenter_flag)
        G_THROW(ERR_MSG("DataPool.reenter"));
      if (state.eof || blocks.get_bytes(reader.offset, 1) || source.is_connected())
        return;
      if (state.stop_blocked)
        G_THROW(DataPool::Stop);
      reader.event.wait();
    }
}

template<class Queue, class Visit>
void visit_triggers(Queue &queue, Visit visit, bool clear_after = false)
{
  GCriticalSectionLock lock(&queue.lock);
  for (GPosition pos = queue.list; pos; )
    {
      GP<Trigger> trigger = queue.list[pos];
      ++pos;
      visit(*trigger);
    }
  if (clear_after)
    queue.list.empty();
}

int trigger_length(int start, int length, int extent)
{
  return length < 0 && extent > 0 ? extent - start : length;
}

// File-backed pools have all bytes ready as soon as the connection opens.
template<class Queue>
void complete_triggers(Queue &queue)
{
  visit_triggers(queue, [](const Trigger &trigger) {
    call_callback(trigger.callback, trigger.cl_data);
  }, true);
}

bool range_ready(const DataPool::BlockList &blocks, int start, int length)
{
  return length >= 0 && blocks.get_bytes(start, length) == length;
}

// Leave the selected entry visible to del_trigger until its callback
// finishes. Never acquire the callback monitor while holding the list lock.
template<class Queue>
GP<Trigger> next_trigger(Queue &queue, const DataPool &source,
                         const DataPool::BlockList &blocks)
{
  GCriticalSectionLock lock(&queue.lock);
  for (GPosition pos = queue.list; pos; ++pos)
    {
      GP<Trigger> trigger = queue.list[pos];
      if (source.is_eof() || range_ready(blocks, trigger->start, trigger->length))
        return trigger;
    }
  return 0;
}

template<class Queue>
void dispatch_ready(Queue &queue, const DataPool &source,
                    const DataPool::BlockList &blocks)
{
  while (GP<Trigger> trigger = next_trigger(queue, source, blocks))
    {
      {
        GMonitorLock lock(&trigger->disabled);
        if (!trigger->disabled)
          call_callback(trigger->callback, trigger->cl_data);
      }
      remove_pending(queue, trigger);
    }
}

template<class Queue>
void register_trigger(Queue &queue, const GP<DataPool> &master, int base,
                      int start, int length, Callback callback, void *data)
{
  GP<Trigger> trigger = new Trigger(start, length, callback, data);
  if (master)
    master->add_trigger(base + start, length, callback, data);
  enqueue(queue, trigger);
}

template<class Queue>
GP<Trigger> detach_trigger(Queue &queue, Callback callback, void *data)
{
  GCriticalSectionLock lock(&queue.lock);
  for (GPosition pos = queue.list; pos; ++pos)
    {
      GP<Trigger> trigger = queue.list[pos];
      if (trigger->callback == callback && trigger->cl_data == data)
        {
          queue.list.del(pos);
          return trigger;
        }
    }
  return 0;
}

template<class Queue>
void cancel_triggers(Queue &queue, Callback callback, void *data)
{
  // Disabling takes the monitor held during dispatch. Wait only after
  // releasing the list lock so a callback can unregister itself.
  while (GP<Trigger> trigger = detach_trigger(queue, callback, data))
    trigger->disabled = 1;
}
} // namespace

class DataPool::Counter
{
private:
   int               counter;
   GCriticalSection  lock;
public:
   Counter() : counter(0) {};
   operator int(void) const;
   void              inc(void);
   void              dec(void);
};

void
DataPool::init(void)
{
  DEBUG_MSG("DataPool::init(): Initializing\n");
  DEBUG_MAKE_INDENT(3);
  active_readers=new Counter;
  block_list=0;
  G_TRY
  {   
    block_list=new BlockList;
    data=ByteStream::create();
  }
  G_CATCH_ALL
  {
    delete block_list;
    block_list=0;
    delete active_readers;
    active_readers=0;
    G_RETHROW;
  }
  G_ENDCATCH;
}

DataPool::DataPool(void) {}

GP<DataPool>
DataPool::create(void)
{
  DEBUG_MSG("DataPool::DataPool()\n");
  DEBUG_MAKE_INDENT(3);
  DataPool *pool=new DataPool();

  GP<DataPool> retval=pool;
  pool->init();

      // If we maintain the data ourselves, we want to interpret its
      // IFF structure to predict its length
  pool->add_trigger(0, 32, static_trigger_cb, pool);
  return retval;
}

// A negative length consumes the input to EOF. A zero length is an
// empty window, even when the underlying file has more bytes.
static void
read_pool_bytes(DataPool &target, ByteStream &input, int remaining = -1)
{
  char buffer[1024];
  while (remaining)
    {
      const int count = remaining < 0 || remaining > int(sizeof(buffer))
                        ? int(sizeof(buffer)) : remaining;
      const int length = input.read(buffer, count);
      if (!length)
        break;
      target.add_data(buffer, length);
      if (remaining > 0)
        remaining -= length;
    }
  target.set_eof();
}

static bool
read_standard_input(DataPool &target, const GURL &url)
{
  if (url.name() != "-")
    return false;
  const GP<ByteStream> input = ByteStream::create(url, "rb");
  read_pool_bytes(target, *input);
  return true;
}

GP<DataPool> 
DataPool::create(const GP<ByteStream> &gstr)
{
  DEBUG_MSG("DataPool::create: str="<<(ByteStream *)gstr<<"\n");
  DEBUG_MAKE_INDENT(3);
  DataPool *pool=new DataPool();
  GP<DataPool> retval=pool;
  pool->init();

  // It's nice to have IFF data analyzed in this case too.
  pool->add_trigger(0, 32, static_trigger_cb, pool);

  read_pool_bytes(*pool, *gstr);
  return retval;
}

GP<DataPool>
DataPool::create(const GP<DataPool> & pool, int start, int length)
{
  DEBUG_MSG("DataPool::DataPool: pool=" << (void *)((DataPool *)pool) << " start=" << start << " length= " << length << "\n");
  DEBUG_MAKE_INDENT(3);
  if (!pool)
    G_THROW( ERR_MSG("DataPool.zero_DataPool") );
  DataPool *xpool=new DataPool();
  GP<DataPool> retval=xpool;
  xpool->init();
  xpool->connect(pool, start, length);
  return retval;
}

GP<DataPool>
DataPool::create(const GURL &furl, int start, int length)
{
  DEBUG_MSG("DataPool::DataPool: furl='" << furl << "' start=" << start << " length= " << length << "\n");
  DEBUG_MAKE_INDENT(3);

  GP<DataPool> retval=FCPools::get()->get_pool(furl,start,length);
  if(! retval)
  {
    DataPool *pool=new DataPool();
    retval=pool;
    pool->init();
    pool->connect(furl, start, length);
  }
  return retval;
}

void
DataPool::clear_stream(const bool release)
{
  DEBUG_MSG("DataPool::clear_stream()\n");
  DEBUG_MAKE_INDENT(3);
  if(fstream)
  {
    GCriticalSectionLock lock1(&class_stream_lock);
    GP<OpenFiles_File> f=fstream;
    if(f)
    {
      GCriticalSectionLock lock2(&(f->stream_lock));
      fstream=0;
      if(release)
        OpenFiles::get()->stream_released(f->stream, this);
    }
  }
}

DataPool::~DataPool(void)
{
  DEBUG_MSG("DataPool::~DataPool()\n");
  DEBUG_MAKE_INDENT(3);

  clear_stream(true);
  if (furl.is_local_file_url())
    if (this->get_count() > 1)
      FCPools::get()->del_pool(furl, this);
  
  GP<DataPool> pool = this->pool;
  {
	 // Wait until the static_trigger_cb() exits
      GCriticalSectionLock lock(&triggers.callback_lock);
      if (pool)
        pool->del_trigger(static_trigger_cb, this);
      del_trigger(static_trigger_cb, this);
  }
  if (pool)
    visit_triggers(triggers, [&](const Trigger &trigger) {
      pool->del_trigger(trigger.callback, trigger.cl_data);
    });
  delete block_list;
  delete active_readers;
}

void
DataPool::connect(const GP<DataPool> & pool_in, int start_in, int length_in)
{
   DEBUG_MSG("DataPool::connect(): connecting to another DataPool\n");
   DEBUG_MAKE_INDENT(3);
   
   if (pool) G_THROW( ERR_MSG("DataPool.connected1") );
   if (furl.is_local_file_url()) G_THROW( ERR_MSG("DataPool.connected2") );
   if (start_in<0) G_THROW( ERR_MSG("DataPool.neg_start") );

   pool=pool_in;
   range.start=start_in;
   range.length=length_in;

      // The following will work for length<0 too
   if (pool->has_data(range.start, range.length))
     read_state.eof=true;
   else
     pool->add_trigger(range.start, range.length, static_trigger_cb, this);

   data=0;

   wake_up_all_readers();
   
   visit_triggers(triggers, [&](const Trigger &trigger) {
     const int length = trigger_length(trigger.start, trigger.length, range.length);
     pool->add_trigger(range.start + trigger.start, length, trigger.callback, trigger.cl_data);
   });
}

// All queries use offsets relative to their pool. Only the seek needs
// the absolute file offset.
static int
bounded_read_size(int offset, int size, int length)
{
  if (length < 0)
    return size;
  if (offset >= length)
    return 0;
  if (offset < 0)
    G_THROW(ERR_MSG("DataPool.neg_start"));
  return size < 0 || size > length - offset ? length - offset : size;
}

void
DataPool::connect(const GURL &furl_in, int start_in, int length_in)
{
   DEBUG_MSG("DataPool::connect(): connecting to a file\n");
   DEBUG_MAKE_INDENT(3);
   
   if (pool)
     G_THROW( ERR_MSG("DataPool.connected1") );
   if (furl.is_local_file_url())
     G_THROW( ERR_MSG("DataPool.connected2") );
   if (start_in<0)
     G_THROW( ERR_MSG("DataPool.neg_start") );


   if (read_standard_input(*this, furl_in))
     return;
   if (furl_in.is_local_file_url())
   {
	 // Open the stream (just in this function) too see if
	 // the file is accessible. In future we will be using 'OpenFiles'
	 // to request and release streams
      GP<ByteStream> str=ByteStream::create(furl_in,"rb");
      str->seek(0, SEEK_END);
      int file_size=str->tell();

      furl=furl_in;
      range.start=start_in;
      range.length=bounded_read_size(start_in, length_in, file_size);

      read_state.eof=true;
      data=0;
      
      FCPools::get()->add_pool(furl, this);

      wake_up_all_readers();
   
      complete_triggers(triggers);
   }
}

int
DataPool::get_length(void) const
{
      // Not connected and length has been guessed
      // Or connected to a file
      // Or connected to a pool, but length was preset
   int retval=(-1);
   if (range.length>=0)
   {
     retval=range.length;
   }else if (pool)
   {
      int plength=pool->get_length();
      if (plength>=0)
        retval=plength-range.start;
   }
   return retval;
}

int
DataPool::get_size(int dstart, int dlength) const
{
   GP<DataPool> master = pool;
   if (master)
     {
       const int size=bounded_read_size(dstart, dlength, range.length);
       return size ? master->get_size(range.start+dstart, size) : 0;
     }
   if (furl.is_local_file_url())
     return bounded_read_size(dstart, dlength, range.length);

   if (dlength<0)
     {
       if (range.length>0)
         dlength=range.length-dstart;
       else
         {
           GCriticalSectionLock lock((GCriticalSection *) &data_lock);
           dlength=data->size()-dstart;
         }
     }
   return dlength<0 ? 0 : block_list->get_bytes(dstart, dlength);
}

void
DataPool::add_data(const void * buffer, int size)
      // This function adds data sequentially at 'range.add_at' position
{
   DEBUG_MSG("DataPool::add_data(): adding " << size << " bytes of data...\n");
   DEBUG_MAKE_INDENT(3);

   add_data(buffer, range.add_at, size);
   range.add_at+=size;
}

void
DataPool::add_data(const void * buffer, int offset, int size)
{
   DEBUG_MSG("DataPool::add_data(): adding " << size << " bytes at pos=" <<
	     offset << "...\n");
   DEBUG_MAKE_INDENT(3);

   if (furl.is_local_file_url() || pool)
      G_THROW( ERR_MSG("DataPool.add_data") );
   
      // Add data to the data storage
   {
      GCriticalSectionLock lock(&data_lock);
      if (offset>data->size())
      {
	 char ch=0;
	 data->seek(0, SEEK_END);
	 for(int i=data->size();i<offset;i++)
	    data->write(&ch, 1);
      } else
         data->seek(offset, SEEK_SET);

      // Store the block after any padding, before notifying readers.
      data->writall(buffer, size);
   }

   added_data(offset, size);
}

void
DataPool::added_data(const int offset, const int size)
{
     // Modify map of blocks
  block_list->add_range(offset, size);
   
  {
    GCriticalSectionLock lock(&readers.lock);
    signal_readers(readers, block_list);
  }
  check_triggers();

      // Do not undo the following two lines. The reason why we need them
      // here is the connected DataPools, which use 'length' (more exactly
      // has_data()) to see if they have all data required. So, right after
      // all data has been added to the master DataPool, but before EOF
      // is set, the master and slave DataPools disagree regarding if
      // all data is there or not. These two lines solve the problem
  GCriticalSectionLock lock(&data_lock);
  if (range.length>=0 && data->size()>=range.length)
    set_eof();
}

bool
DataPool::has_data(int dstart, int dlength)
{
   const bool file=furl.is_local_file_url();
   if (file || (pool && range.length>=0))
     {
       if (dstart<0 || dstart>range.length || dlength>range.length-dstart)
         return false;
       if (file || dstart==range.length)
         return true;
     }
   if (dlength<0 && range.length>0)
     dlength=range.length-dstart;
   if (pool)
     return pool->has_data(range.start+dstart, dlength);
   return dlength<0 ? is_eof() : block_list->get_bytes(dstart, dlength)==dlength;
}

int
DataPool::get_data(void * buffer, int offset, int sz)
{
   return get_data(buffer, offset, sz, 0);
}

class DataPool::Incrementor
{
private:
   Counter      & counter;
public:
   Incrementor(Counter & xcounter) : counter(xcounter) {counter.inc();}
#if defined(__ELF__) && defined(__GNUC__) && !defined(__clang__) && !defined(PIC)
   // Preserve the weak destructor symbols in the GCC static archive even
   // when get_data inlines every call. The libtool PIC build omits them.
   __attribute__((used))
#endif
   ~Incrementor() {counter.dec();}
};

static void
check_read_stop(DataPool &source, bool stop, bool blocked, int offset, int size)
{
  if (stop || (blocked && !source.is_eof() && !source.has_data(offset, size)))
    G_THROW(DataPool::Stop);
}

// The caller holds class_stream_lock. Detaching a file needs to retain
// that lock through the copy, while an ordinary read can release it early.
static GP<DataPool::OpenFiles_File>
ensure_pool_stream(DataPool &owner, const GURL &url,
                   GP<DataPool::OpenFiles_File> &cached)
{
  if (!cached)
    cached=DataPool::OpenFiles::get()->request_stream(url, &owner);
  return cached;
}

static GP<DataPool::OpenFiles_File>
open_pool_stream(DataPool &owner, const GURL &url,
                 GP<DataPool::OpenFiles_File> &cached, GCriticalSection &lock)
{
  GP<DataPool::OpenFiles_File> file=cached;
  if (file)
    return file;
  GCriticalSectionLock guard(&lock);
  return ensure_pool_stream(owner, url, cached);
}

int
DataPool::get_data(void *buffer, int offset, int sz, int level)
{
  DEBUG_MSG("DataPool::get_data()\n");
  DEBUG_MAKE_INDENT(3);
  Incrementor inc(*active_readers);
  check_read_stop(*this, read_state.stop, read_state.stop_blocked, offset, sz);
  if (sz < 0)
    G_THROW( ERR_MSG("DataPool.bad_size") );
  if (!sz)
    return 0;

  GP<DataPool> master = pool;
  if (master)
    {
      sz=bounded_read_size(offset, sz, range.length);
      if (!sz)
        return 0;
      int result=0;
      G_TRY
        {
          check_read_stop(*this, read_state.stop, read_state.stop_blocked, offset, sz);
          result=master->get_data(buffer, range.start+offset, sz, level+1);
        }
      G_CATCH(exc)
        {
          master->clear_stream(true);
          // Only the top level consumes a reentry request.
          if (level || std::strcmp(exc.get_cause(), ERR_MSG("DataPool.reenter")))
            G_RETHROW;
        }
      G_ENDCATCH;
      master->clear_stream(true);
      return result;
    }
  if (furl.is_local_file_url())
    {
      sz=bounded_read_size(offset, sz, range.length);
      if (!sz)
        return 0;
      GP<OpenFiles_File> file=open_pool_stream(*this, furl, fstream, class_stream_lock);
      GCriticalSectionLock guard(&file->stream_lock);
      file->stream->seek(range.start+offset, SEEK_SET);
      return file->stream->readall(buffer, sz);
    }

  const int size=block_list->get_range(offset, sz);
  if (size>0)
    {
      GCriticalSectionLock guard(&data_lock);
      data->seek(offset, SEEK_SET);
      return data->readall(buffer, size);
    }
  if (read_state.eof)
    {
      // A gap inside a known IFF extent means truncation. Beyond it EOF is normal.
      if (range.length>0 && offset<range.length)
        G_THROW(ByteStream::EndOfFile);
      return 0;
    }
  GP<Reader> reader=new Reader(offset, sz);
  wait_for_data(reader);
  return get_data(buffer, reader->offset, reader->size, level);
}

void
DataPool::wait_for_data(const GP<Reader> & reader)
      // This function may NOT return until there is some data for the
      // given reader in the internal buffer
{
   DEBUG_MSG("DataPool::wait_for_data(): waiting for data at offset=" << reader->offset <<
	     ", length=" << reader->size << "\n");
   DEBUG_MAKE_INDENT(3);

   await_data(*this, read_state, *block_list, readers, reader);
   DEBUG_MSG("Got some data to read\n");
}

void
DataPool::wake_up_all_readers(void)
{
   DEBUG_MSG("DataPool::wake_up_all_readers(): waking up all readers\n");
   DEBUG_MAKE_INDENT(3);

   GCriticalSectionLock lock(&readers.lock);
   signal_readers(readers, nullptr);
}

void
DataPool::set_eof(void)
      // Has no effect on connected DataPools
{
   if (!furl.is_local_file_url() && !pool)
   {
      read_state.eof=true;
      
	 // Can we set the length now?
      if (range.length<0)
      {
	 GCriticalSectionLock lock(&data_lock);
	 range.length=data->size();
      }

	 // Wake up all readers to let them rescan the flags
      wake_up_all_readers();
   
	 // Activate all trigger callbacks with negative threshold
      check_triggers();
   }
}

void
DataPool::stop(bool only_blocked)
{
   DEBUG_MSG("DataPool::stop(): Stopping this and dependent DataPools, only_blocked="
	     << only_blocked << "\n");
   DEBUG_MAKE_INDENT(3);

   if (only_blocked) read_state.stop_blocked=true;
   else read_state.stop=true;
   

   wake_up_all_readers();

      // Now let all readers, which already go thru to the master DataPool,
      // come back and reenter. While reentering some of them will go
      // thru this DataPool again and will be stopped (DataPool::Stop exception)
      // Others (which entered the master DataPool thru other slave DataPools)
      // will simply continue waiting for their data.
   GP<DataPool> pool = this->pool;
   if (pool)
   {
	 // This loop is necessary because there may be another thread, which
	 // is going down thru the DataPool chain and did not reach the
	 // lowest "master" DataPool yet. Since it didn't reach it yet,
	 // the "pool->restart_readers()" will not restart it. So we're going
	 // to continue issuing this command until we get rid of all
	 // "active_readers"
      while(*active_readers)
        pool->restart_readers();
   }
}

void
DataPool::restart_readers(void)
{
   DEBUG_MSG("DataPool::restart_readers(): telling all readers to reenter\n");
   DEBUG_MAKE_INDENT(3);
   
   GCriticalSectionLock lock(&readers.lock);
   signal_readers(readers, nullptr, true);
   if (pool)
     pool->restart_readers();
}

void
DataPool::load_file(void)
{
   DEBUG_MSG("DataPool::load_file() called\n");
   DEBUG_MAKE_INDENT(3);

   if (pool)
   {
      DEBUG_MSG("passing the request down.\n");
      pool->load_file();
   } else if (furl.is_local_file_url())
   {
      DEBUG_MSG("loading the data from \""<<(const char *)furl<<"\".\n");

      GCriticalSectionLock lock1(&class_stream_lock);
      GP<OpenFiles_File> f=ensure_pool_stream(*this, furl, fstream);
      {  // Scope to de-allocate lock2 before stream gets released
         GCriticalSectionLock lock2(&(f->stream_lock));

         const GP<ByteStream> input=f->stream;
         if (range.length)
           input->seek(range.start, SEEK_SET);
         data=ByteStream::create();
         block_list->clear();
         FCPools::get()->del_pool(furl, this);
         furl=GURL();
         range.start=0;
         range.add_at=0;
         read_pool_bytes(*this, *input, range.length);

         OpenFiles::get()->stream_released(f->stream, this);
      }
      fstream=0;
   } else DEBUG_MSG("Not connected\n");
}

void
DataPool::load_file(const GURL &url )
{
   FCPools::get()->load_file(url);
}

void
DataPool::check_triggers(void)
      // This function is for not connected DataPools only
{
  DEBUG_MSG("DataPool::check_triggers(): calling activated trigger callbacks.\n");
  DEBUG_MAKE_INDENT(3);

  if (!pool && !furl.is_local_file_url())
    dispatch_ready(triggers, *this, *block_list);
}

void
DataPool::add_trigger(int thresh, void (* callback)(void *), void * cl_data)
{
  if (thresh>=0)
    add_trigger(0, thresh+1, callback, cl_data);
  else
    add_trigger(0, -1, callback, cl_data);
}

void
DataPool::add_trigger(int tstart, int tlength,
		      void (* callback)(void *), void * cl_data)
{
   DEBUG_MSG("DataPool::add_trigger(): start=" << tstart <<
	     ", length=" << tlength << ", func=" << (void *) callback << "\n");
   DEBUG_MAKE_INDENT(3);
   
   if (!callback)
     return;
   if (is_eof())
     {
       call_callback(callback, cl_data);
       return;
     }

   GP<DataPool> master = pool;
   if (master)
     {
       tlength = trigger_length(tstart, tlength, range.length);
       register_trigger(triggers, master, range.start, tstart, tlength, callback, cl_data);
     }
   else if (!furl.is_local_file_url())
     {
       if (range_ready(*block_list, tstart, tlength))
         call_callback(callback, cl_data);
       else
         register_trigger(triggers, master, 0, tstart, tlength, callback, cl_data);
     }
}

void
DataPool::del_trigger(void (* callback)(void *), void * cl_data)
{
   DEBUG_MSG("DataPool::del_trigger(): func=" << (void *) callback << "\n");
   DEBUG_MAKE_INDENT(3);

   cancel_triggers(triggers, callback, cl_data);
   GP<DataPool> pool = this->pool;
   if (pool)
     pool->del_trigger(callback, cl_data);
}

void
// DataPool::static_trigger_cb(GP<GPEnabled> &cl_data)
DataPool::static_trigger_cb(void *cl_data)
{
//  GP<DataPool> d=(DataPool *)(GPEnabled *)cl_data;
  GP<DataPool> d=(DataPool *)cl_data;
  d->trigger_cb();
}

void
DataPool::trigger_cb(void)
      // This function may be triggered by the DataPool, which we're
      // connected to, or by ourselves, if we're connected to nothing
{
      // Don't want to be destroyed while I'm here. Can't use GP<> life saver
      // because it may be called from the constructor
   GCriticalSectionLock lock(&triggers.callback_lock);
   
   DEBUG_MSG("DataPool::trigger_cb() called\n");
   DEBUG_MAKE_INDENT(3);

   GP<DataPool> pool = this->pool;
   if (pool)
   {
      // Connected to a pool
      // We may be here when either EOF is set on the master DataPool
      // Or when it may have learnt its length (from IFF or whatever)
      if (pool->is_eof() || pool->has_data(range.start, range.length)) read_state.eof=true;
   } else if (!furl.is_local_file_url())
   {
	    // Not connected to anything => Try to guess the length
      if (range.length<0) analyze_iff();
      
	    // Failed to analyze? Check, maybe it's EOF already
      if (range.length<0 && is_eof())
      {
	       GCriticalSectionLock lock(&data_lock);
	       range.length=data->size();
      }
   }
}

// The top-level chunk length excludes its type. The stream position
// already accounts for that type and any optional file signature.
static void
read_iff_extent(const GP<ByteStream> &stream, int &length)
{
  const GP<IFFByteStream> iff = IFFByteStream::create(stream);
  GUTF8String id;
  const int size = iff->get_chunk(id);
  if (size > 0)
    length = size + iff->tell() - 4;
}

void
DataPool::analyze_iff(void)
{
  DEBUG_MSG("DataPool::analyze_iff(): Trying to decode IFF structure of " << furl << ".\n");
  DEBUG_MAKE_INDENT(3);
  read_iff_extent(get_stream(), range.length);
}

//****************************************************************************
//****************************** PoolByteStream ******************************
//****************************************************************************

// This is an internal ByteStream receiving data from the associated DataPool.
// It's just a sequential interface, nothing more. All the job for data
// retrieval, waiting and thread synchronization is done by DataPool

class PoolByteStream : public ByteStream
{
public:
   PoolByteStream(GP<DataPool> data_pool);
   ~PoolByteStream() override {};

   size_t read(void *buffer, size_t size) override;
   size_t write(const void *buffer, size_t size) override;
   long tell(void) const override;
   int seek(long offset, int whence = SEEK_SET, bool nothrow=false) override;
private:
      // Don't make data_pool GP<>. The problem is that DataPool creates
      // and soon destroys this ByteStream from the constructor. Since
      // there are no other pointers to the DataPool created yet, it becomes
      // destroyed immediately :(
   DataPool		* data_pool;
   GP<DataPool>		data_pool_lock;
   long			position;
   
   char			buffer[512];
   size_t		buffer_size;
   size_t		buffer_pos;

      // Cancel C++ default stuff
   PoolByteStream & operator=(const PoolByteStream &);
};

inline
PoolByteStream::PoolByteStream(GP<DataPool> xdata_pool) :
   data_pool(xdata_pool), position(0), buffer_size(0), buffer_pos(0)
{
   if (!data_pool) 
       G_THROW( ERR_MSG("DataPool.zero_DataPool") );

      // Secure the DataPool if possible. If we're called from DataPool
      // constructor (get_count()==0) there is no need to secure at all.
   if (data_pool->get_count()) data_pool_lock=data_pool;
}

#if defined(__MINGW32__) && defined(__clang__)
// These two implementation types are local to this translation unit.
// Keep their C++98 out-of-line entry points in LLVM-MinGW DLLs.
__attribute__((used, optnone)) static void
retain_pool_destructor(DataPool::BlockList *blocks)
{
  blocks->~BlockList();
}

__attribute__((used, optnone)) static PoolByteStream *
retain_pool_constructor(GP<DataPool> pool)
{
  return new PoolByteStream(pool);
}
#endif

size_t
PoolByteStream::read(void *data, size_t size)
{
  if (buffer_pos >= buffer_size) {
    if (size >= sizeof(buffer)) {
      // Direct read
      size = data_pool->get_data(data, position, size);
      position += size;
      return size;
    } else {
      // Refill buffer
      buffer_size = data_pool->get_data(buffer, position, sizeof(buffer));
      buffer_pos=0;
    }
  }
  if (buffer_pos + size >= buffer_size)
    size = buffer_size - buffer_pos;
  memcpy(data, buffer+buffer_pos, size);
  buffer_pos += size;
  position += size;
  return size;
}

size_t
PoolByteStream::write(const void *buffer, size_t size)
{
   G_THROW( ERR_MSG("not_implemented_n") "\tPoolByteStream::write()");   //  PoolByteStream::write() is not implemented.
   return 0;	// For compiler not to bark
}

long
PoolByteStream::tell(void) const
{
   return position;
}

int
PoolByteStream::seek(long offset, int whence, bool nothrow)
{
  int retval=(-1);
  switch(whence)
  {
    case SEEK_CUR:
      offset+=position;
      /* FALLTHRU */
    case SEEK_SET:
      if(offset<position)
      {
        if((int)(offset+buffer_pos)>=(int)position)
        {
          buffer_pos-=position-offset;
        }else
        {
          buffer_size=0;
        }
        position=offset;
      }else if(offset>position)
      {
        buffer_pos+=(offset-position)-1;
        position=offset-1;
        unsigned char c;
        if(read(&c,1)<1)
        {
          G_THROW( ByteStream::EndOfFile );
        }
      }
      retval=0;
      break;
    case SEEK_END:
      if(! nothrow)
        G_THROW( ERR_MSG("DataPool.seek_backward") );
      break;
   }
   return retval;
}

void
DataPool::close_all(void)
{
  OpenFiles::get()->close_all();
  FCPools::get()->clean();
}


GP<ByteStream>
DataPool::get_stream(void)
{
  return new PoolByteStream(this);
}


inline
DataPool::Counter::operator int(void) const
{
   GCriticalSectionLock lk((GCriticalSection *) &lock);
   int cnt=counter;
   return cnt;
}

inline void
DataPool::Counter::inc(void)
{
   GCriticalSectionLock lk(&lock);
   counter++;
}

inline void
DataPool::Counter::dec(void)
{
   GCriticalSectionLock lk(&lock);
   counter--;
}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif

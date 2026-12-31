// SPDX-License-Identifier: GPL-2.0-or-later
// Check cache callbacks and routing through the public and protected C++ APIs.
#include "config.h"
#include "ByteStream.h"
#include "DataPool.h"
#include "DjVuErrorList.h"
#include "DjVuFile.h"
#include "DjVuFileCache.h"
#include "DjVuPort.h"
#include "GURL.h"
#include <stdio.h>
#ifdef UNIX
#include <stdlib.h>
#if HAVE_PTHREAD
#include <atomic>
#include <thread>
#endif
#endif

static void check(bool ok, const char *why)
{
  if (!ok)
    G_THROW(why);
}

namespace {
class ObservedCache : public DjVuFileCache
{
public:
  ObservedCache() : DjVuFileCache(-1), added(0), deleted(0), cleared(0) {}
  using DjVuFileCache::get_items;
  int added, deleted, cleared;
  GP<DjVuFile> removed;

  void file_added(const GP<DjVuFile> &) override
  {
    ++added;
    check(get_items().size() > 0, "Insertion must precede the callback");
  }
  void file_deleted(const GP<DjVuFile> &file) override
  {
    ++deleted;
    removed = file;
  }
  void file_cleared(const GP<DjVuFile> &file) override
  {
    ++cleared;
    removed = file;
  }
};
}

// Exercise both the linear search and the sorted eviction path.
static void cache(int count)
{
  GP<ObservedCache> files = new ObservedCache;
  for (int i = 0; i < count; ++i)
    files->add_file(DjVuFile::create(ByteStream::create()));
  GPList<DjVuFileCache::Item> items = files->get_items();
  check(items.size() == count && files->added == count, "Unlimited cache");
  int stamp = 1;
  for (GPosition pos = items; pos; ++pos)
    items[pos]->time = stamp++;
  GPosition first = items;
  GPosition second = first;
  ++second;
  GP<DjVuFile> recent = items[first]->get_file();
  GP<DjVuFile> oldest = items[second]->get_file();
  long bytes = recent->get_memory_usage();
  files->add_file(recent);
  check(files->added == count && items[first]->time > count &&
        files->get_items().size() == count, "Refresh an existing entry");
  files->set_max_size(bytes * (count - 1));
  check(files->cleared == 1 && files->removed == oldest &&
        files->get_items().size() == count - 1, "Evict the oldest file");
  files->del_file(recent);
  files->del_file(recent);
  check(files->deleted == 1 && files->removed == recent &&
        files->get_items().size() == count - 2, "Remove an entry exactly once");
  files->enable(false);
  files->add_file(recent);
  check(!files->get_items().size() && files->cleared == 1 &&
        files->get_max_size() == bytes * (count - 1), "Disable a bounded cache");
  files->enable(true);
  files->set_max_size(bytes - 1);
  files->add_file(recent);
  check(files->added == count, "Refuse an oversized entry");
  files->set_max_size(bytes);
  files->add_file(recent);
  check(files->get_items().size() == 1 && files->added == count + 1,
        "An exact fit must be accepted");
  files->clear();
  check(!files->get_items().size() && files->cleared == 1 &&
        files->deleted == 1, "Explicit clear must stay silent");
}

static void routes()
{
  DjVuPortcaster *caster = DjVuPortcaster::get_portcaster();
  GP<DjVuMemoryPort> source = new DjVuMemoryPort;
  GP<DjVuMemoryPort> relay = new DjVuMemoryPort;
  GP<DjVuMemoryPort> target = new DjVuMemoryPort;
  GP<DataPool> first = DataPool::create();
  GP<DataPool> second = DataPool::create();
  GURL url = GURL::UTF8("memory://cache/data");
  GURL missing = GURL::UTF8("memory://cache/missing");
  caster->add_route(source, relay);
  caster->add_route(source, relay);
  caster->add_route(relay, target);
  caster->add_route(target, relay);
  target->add_data(url, first);
  check(!caster->request_data(source, missing) &&
        caster->request_data(source, url) == first, "Look up a pool across a cycle");
  relay->add_data(url, first);
  relay->add_data(url, second);
  check(caster->request_data(source, url) == second, "Closest replacement wins");
  caster->del_route(source, relay);
  check(!caster->request_data(source, url), "Duplicate routes are idempotent");
  caster->add_route(source, relay);
  caster->add_alias(target, "cache.target");
  caster->add_alias(target, "cache.relay");
  caster->add_alias(relay, "cache.relay");
  check(caster->alias_to_port("cache.relay") == relay &&
        caster->prefix_to_ports("cache.").size() == 2, "Reassign an alias");
  relay = 0;
  check(!caster->alias_to_port("cache.relay") &&
        caster->alias_to_port("cache.target") == target &&
        !caster->request_data(source, url), "Drop routes and aliases on destruction");
}

static void copied_routes()
{
  DjVuPortcaster *caster = DjVuPort::get_portcaster();
  GP<DjVuPort> sender = new DjVuPort;
  GP<DjVuPort> relay = new DjVuPort;
  GP<DjVuPort> mirror = new DjVuPort;
  GP<DjVuMemoryPort> provider = new DjVuMemoryPort;
  const GURL url = GURL::UTF8("memory://copy/data");
  GP<DataPool> data = DataPool::create();
  provider->add_data(url, data);
  caster->add_route(sender, relay);
  caster->add_route(relay, provider);
  caster->copy_routes(mirror, relay);
  caster->del_route(sender, relay);
  check(caster->request_data(sender, url) == data, "Copy both route directions");
  caster->del_route(mirror, provider);
  check(!caster->request_data(sender, url) && caster->request_data(relay, url) == data,
        "Editing the copy leaves the original routes intact");
  caster->add_route(sender, relay);
  GP<DjVuPort> copy = new DjVuPort(*relay);
  caster->del_route(sender, relay);
  check(caster->request_data(sender, url) == data, "Copy routes during construction");
  caster->del_route(sender, mirror);
  *mirror = *copy;
  copy = 0;
  check(caster->request_data(sender, url) == data, "Route assignment survives destruction");
}

static void shortest_route()
{
  DjVuPortcaster *caster = DjVuPort::get_portcaster();
  GP<DjVuPort> source = new DjVuPort;
  GP<DjVuPort> first = new DjVuPort;
  GP<DjVuPort> second = new DjVuPort;
  GP<DjVuPort> relay = new DjVuPort;
  GP<DjVuMemoryPort> closer = new DjVuMemoryPort;
  GP<DjVuMemoryPort> farther = new DjVuMemoryPort;
  const GURL url = GURL::UTF8("memory://distance/data");
  GP<DataPool> nearby = DataPool::create();
  closer->add_data(url, nearby);
  farther->add_data(url, DataPool::create());
  // First reach closer after four hops, then find a two-hop shortcut.
  caster->add_route(source, first);
  caster->add_route(first, second);
  caster->add_route(second, relay);
  caster->add_route(second, farther);
  caster->add_route(relay, closer);
  caster->add_route(closer, relay);
  caster->add_route(source, relay);
  check(caster->request_data(source, url) == nearby,
        "A shortcut must also shorten paths to all later destinations");
}

namespace {
class DisconnectingPort : public DjVuPort
{
public:
  int calls = 0;
  GURL id_to_url(const DjVuPort *, const GUTF8String &id) override
  {
    return id == "part" ? GURL::UTF8("memory://snapshot/part") : GURL();
  }
  void notify_chunk_done(const DjVuPort *source, const GUTF8String &name) override
  {
    check(name == "INFO", "Preserve the chunk name");
    ++calls;
    get_portcaster()->del_route(source, this);
  }
};
}

static void route_snapshot()
{
  DjVuPortcaster *caster = DjVuPort::get_portcaster();
  GP<DjVuMemoryPort> source = new DjVuMemoryPort;
  GP<DisconnectingPort> receiver = new DisconnectingPort;
  check(source->inherits("DjVuPort") && source->inherits("DjVuMemoryPort") &&
        !source->inherits("DjVuSimplePort"), "Memory port identity");
  caster->add_route(source, receiver);
  caster->add_route(receiver, receiver);
  check(caster->id_to_url(source, "part") == GURL::UTF8("memory://snapshot/part") &&
        caster->id_to_url(source, "missing").is_empty(), "Resolve a URL across a cycle");
  caster->notify_chunk_done(source, "INFO");
  caster->notify_chunk_done(source, "INFO");
  check(receiver->calls == 1, "Deliver once across a cycle and allow disconnection");
  caster->add_alias(receiver, "test.first");
  caster->add_alias(receiver, "test.second");
  check(caster->prefix_to_ports("test.").size() == 2 &&
        caster->prefix_to_ports("").size() == 0, "One result per matching alias");
  caster->clear_aliases(receiver);
  check(!caster->alias_to_port("test.first") && !caster->prefix_to_ports("test.").size(),
        "Remove all names for a port");
  caster->add_alias(receiver, "test.first");
  caster->add_alias(source, "test.second");
  caster->clear_all_aliases();
  check(!caster->prefix_to_ports("test.").size() && caster->is_port_alive(receiver),
        "Clearing aliases preserves the port registry");
}

static void drain_messages(DjVuErrorList &messages, DjVuPort &source)
{
  messages.notify_error(&source, "a");
  messages.notify_status(&source, "ready");
  messages.notify_error(&source, "b");
  const GList<GUTF8String> errors = messages.GetErrorList();
  check(!messages.HasError() && messages.HasStatus() && errors.size() == 2 &&
        errors[errors.firstpos()] == "a" && errors[errors.lastpos()] == "b",
        "Draining errors preserves order and leaves status queued");
  messages.notify_error(&source, "c");
  const GList<GUTF8String> status = messages.GetStatusList();
  check(!messages.HasStatus() && messages.HasError() && status.size() == 1 &&
        status[status.firstpos()] == "ready", "Draining status leaves errors queued");
  messages.notify_status(&source, "late");
  messages.ClearError();
  check(!messages.HasError() && messages.HasStatus(), "Clear only errors");
  messages.ClearStatus();
  check(!messages.HasStatus() && !messages.GetStatusList().size() &&
        !messages.GetErrorList().size(), "Empty queues after clearing status");
}

static void port_messages()
{
  DjVuPortcaster *caster = DjVuPortcaster::get_portcaster();
  GP<DjVuMemoryPort> source = new DjVuMemoryPort;
  GP<DjVuErrorList> messages = DjVuErrorList::create();
  messages->connect(*source);
  check(caster->notify_error(source, "first") && caster->notify_status(source, "ready") &&
        caster->notify_error(source, "second"), "Route errors and status independently");
  check(messages->GetError() == "first" && messages->GetStatus() == "ready" &&
        !messages->HasStatus() && messages->HasError() && messages->GetError() == "second" &&
        !messages->GetError().length() && !messages->GetStatus().length(), "Message FIFO order");
  drain_messages(*messages, *source);
  GP<ByteStream> input = ByteStream::create("data", 4);
  const GURL url = messages->set_stream(input);
  GP<DataPool> pool = caster->request_data(source, url);
  check(pool && pool->get_stream()->read32() == 0x64617461 &&
        !caster->request_data(source, GURL::UTF8("data://missing/file")),
        "Resolve an in-memory stream by its assigned URL");
  const GURL fresh = messages->set_stream(input);
  check(fresh != url && !caster->request_data(source, url) &&
        caster->request_data(source, fresh), "Rebinding a stream replaces the previous URL");
  caster->del_route(source, messages);
  check(!caster->notify_error(source, "gone"), "Disconnected route");
}

#if defined(UNIX) && HAVE_PTHREAD
// Exercise first use of the shared registry and wrap the retired-address
// history while another port remains live.
static void concurrent_ports()
{
  std::atomic<bool> ready(false), start(false);
  GP<DjVuPort> first;
  std::thread worker([&] {
    ready = true;
    while (!start)
      std::this_thread::yield();
    first = new DjVuPort;
  });
  while (!ready)
    std::this_thread::yield();
  start = true;
  GP<DjVuPort> second = new DjVuPort;
  worker.join();
  DjVuPortcaster *caster = DjVuPort::get_portcaster();
  check(caster->is_port_alive(first) == first && caster->is_port_alive(second) == second,
        "Concurrent constructors share a registry");
  for (int i = 0; i < 160; ++i)
    {
      DjVuPort *recent = second;
      second = 0;
      second = new DjVuPort;
      check(!caster->is_port_alive(recent) && caster->is_port_alive(second) == second,
            "A recently retired address must stay inactive");
    }
}

static void concurrent_close()
{
  std::atomic<bool> ready(false), start(false);
  std::thread worker([&] {
    ready = true;
    while (!start)
      std::this_thread::yield();
    DataPool::close_all();
  });
  while (!ready)
    std::this_thread::yield();
  start = true;
  DataPool::close_all();
  worker.join();
}
#endif

static void shared_streams()
{
#ifdef UNIX
  char pattern[] = "pool-test-XXXXXX";
  check(mkdtemp(pattern), "Create file pool fixture");
  const GURL::Filename::UTF8 root(pattern);
  // Open more than the cache's 15 streams while keeping each pool alive.
  GP<DataPool> pools[17];
  for (int i = 0; i < 17; ++i)
    {
      const GURL::UTF8 file(GUTF8String(i), root);
      ByteStream::create(file, "wb")->write16(0x4100 + i);
      pools[i] = DataPool::create(file, 1, 1);
#if HAVE_PTHREAD
      // The separate file-pool index now exists. First use the shared
      // stream registry concurrently, before any reads populate it.
      if (i == 0)
        concurrent_close();
#endif
      char byte;
      check(pools[i]->get_data(&byte, 0, 1) == 1 && byte == i, "File slice read");
      GP<DataPool> peer = DataPool::create(file, 0, 1);
      check(peer->get_data(&byte, 0, 1) == 1 && byte == 'A', "Second slice shares stream");
      peer->clear_stream();
    }
  for (int i = 0; i < 17; ++i)
    {
      char byte;
      check(pools[i]->get_data(&byte, 0, 1) == 1 && byte == i, "Reopen after eviction");
      pools[i]->clear_stream();
    }
#if HAVE_PTHREAD
  concurrent_close();
#endif
  DataPool::close_all();
  check(!root.cleardir() && !root.deletefile(), "Remove file pool fixture");
#endif
}

int main()
{
  G_TRY
    {
#if defined(UNIX) && HAVE_PTHREAD
      concurrent_ports();
      concurrent_close();
#endif
      cache(20);
      cache(21);
      routes();
      route_snapshot();
      shortest_route();
      copied_routes();
      port_messages();
      shared_streams();
      puts("PASS file cache eviction, callbacks and memory port routing");
    }
  G_CATCH(ex)
    {
      ex.perror();
      return 1;
    }
  G_ENDCATCH;
  return 0;
}

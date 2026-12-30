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
  const GURL url = messages->set_stream(ByteStream::create("data", 4));
  GP<DataPool> pool = caster->request_data(source, url);
  check(pool && pool->get_stream()->read32() == 0x64617461 &&
        !caster->request_data(source, GURL::UTF8("data://missing/file")),
        "Resolve an in-memory stream by its assigned URL");
  caster->del_route(source, messages);
  check(!caster->notify_error(source, "gone"), "Disconnected route");
}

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
  DataPool::close_all();
  check(!root.cleardir() && !root.deletefile(), "Remove file pool fixture");
#endif
}

int main()
{
  G_TRY
    {
      cache(20);
      cache(21);
      routes();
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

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

#include "DjVuPort.h"
#include "DjVuImage.h"
#include "DjVuDocument.h"
#include "DjVuFile.h"
#include "DjVuMessageLite.h"
#include "DataPool.h"


#ifdef HAVE_NAMESPACES
namespace DJVU {
# ifdef NOT_DEFINED // Just to fool emacs c++ mode
}
#endif
#endif


//****************************************************************************
//******************************* Globals ************************************
//****************************************************************************

DjVuPortcaster *
DjVuPort::get_portcaster(void)
{
  // Ports owned by static objects can outlive other global destructors.
  static DjVuPortcaster *const instance = new DjVuPortcaster;
  return instance;
}

class DjVuPort::DjVuPortCorpse
{
public:
  DjVuPort *port;
  DjVuPortCorpse *next;
};

// Preserve the original window (the old list trimmed on reaching 128).
// Avoid reusing a recently retired address for a different live port.
constexpr int address_history = 127;
GCriticalSection * DjVuPort::corpse_lock;
DjVuPort::DjVuPortCorpse	* DjVuPort::corpse_head;
DjVuPort::DjVuPortCorpse	* DjVuPort::corpse_tail;
int		DjVuPort::corpse_num;

namespace {
using Slots = GMap<const void *, void *>;
using Routes = GMap<const void *, void *>;
using Destinations = GList<void *>;
using Distances = GMap<const void *, void *>;

// Both port aliases and data pools replace an existing binding atomically.
template<class Map, class Key, class Value>
void set_binding(GCriticalSection &section, Map &bindings,
                 const Key &key, const Value &value)
{
  GCriticalSectionLock lock(&section);
  bindings[key] = value;
}

using DeadPort = DjVuPort::DjVuPortCorpse;

// Don't return a rejected address to the allocator until we have a fresh
// one. Release all outstanding blocks on allocation or registration failure.
struct Candidates
{
  void *blocks[address_history + 1];
  int count = 0;

  ~Candidates()
  {
    while (count)
      ::operator delete(blocks[--count]);
  }

  void *reserve(GCriticalSection &section, DeadPort *const &head, size_t size)
  {
    GCriticalSectionLock lock(&section);
    for (;;)
      {
        void *block = ::operator new(size);
        blocks[count++] = block;
        // Held addresses are distinct, so at most address_history can match.
        if (count > address_history)
          return block;
        DeadPort *item = head;
        while (item && item->port != block)
          item = item->next;
        if (!item)
          return block;
      }
  }
};

void remember_address(GCriticalSection &section, DeadPort *&head,
                      DeadPort *&tail, int &count, void *address)
{
  GCriticalSectionLock lock(&section);
  // Recycle the oldest entry without allocating in operator delete.
  static DeadPort records[address_history];
  DeadPort *item;
  if (count < address_history)
    item = &records[count++];
  else
    {
      item = head;
      head = head->next;
    }
  item->port = static_cast<DjVuPort *>(address);
  item->next = nullptr;
  if (tail)
    tail->next = item;
  else
    head = item;
  tail = item;
}

template<class Registry>
void *reserve_port(Registry &registry, GCriticalSection &section,
                   DeadPort *const &head, size_t size)
{
  Candidates pending;
  void *address = pending.reserve(section, head, size);
  set_binding(registry.lock, registry.ports, address, nullptr);
  --pending.count; // Transfer the selected block to the caller.
  return address;
}

// Constructors may only claim slots reserved by DjVuPort::operator new.
template<class Registry>
void activate_port(Registry &registry, DjVuPort *port)
{
  GCriticalSectionLock lock(&registry.lock);
  GPosition pos = registry.ports.contains(port);
  if (!pos)
    G_THROW( ERR_MSG("DjVuPort.not_alloc") );
  registry.ports[pos] = port;
}

template<class Registry>
void copy_connections(Registry &registry, DjVuPort *dst, const DjVuPort *src,
                      bool constructing = false);
} // namespace

void *
DjVuPort::operator new(size_t size)
{
  static GCriticalSection *const section = (corpse_lock = new GCriticalSection);
  return reserve_port(get_portcaster()->registry, *section, corpse_head, size);
}

void
DjVuPort::operator delete(void *address)
{
  if (corpse_lock)
    remember_address(*corpse_lock, corpse_head, corpse_tail, corpse_num, address);
  ::operator delete(address);
}

DjVuPort::DjVuPort()
{
  activate_port(get_portcaster()->registry, this);
}

DjVuPort::DjVuPort(const DjVuPort &port) : DjVuPort()
{
  // Registration is complete, but the caller cannot own a GP until we
  // return. Copy the edges now. Delivery still requires a live GP.
  copy_connections(get_portcaster()->registry, this, &port, true);
}

DjVuPort &
DjVuPort::operator=(const DjVuPort & port)
{
   if (this != &port)
      get_portcaster()->copy_routes(this, &port);
   return *this;
}

DjVuPort::~DjVuPort(void)
{
  get_portcaster()->del_port(this);
}


//****************************************************************************
//**************************** DjVuPortcaster ********************************
//****************************************************************************



namespace {
// Take a strong reference before releasing the lock. A miss must not
// create a map entry, even when another route will satisfy the request.
template<class Bindings>
GP<DataPool> lookup_pool(Bindings &bindings, const GURL &url)
{
  GCriticalSectionLock lock(&bindings.lock);
  GPosition pos = bindings.map.contains(url);
  if (pos)
    return bindings.map[pos];
  return 0;
}

template<class Bindings>
void store_pool(Bindings &bindings, const GURL &url, const GP<DataPool> &pool)
{
  set_binding(bindings.lock, bindings.map, url, pool);
}

// Keep the legacy untyped storage at the edge of route traversal.
// All destination operations require the registry lock.
void add_destination(Routes &routes, const DjVuPort *src, DjVuPort *dst)
{
  void *&entry = routes[src];
  if (!entry)
    entry = new Destinations();
  Destinations &targets = *static_cast<Destinations *>(entry);
  if (!targets.contains(dst))
    targets.append(dst);
}

void delete_destinations(Routes &routes, GPosition pos)
{
  delete static_cast<Destinations *>(routes[pos]);
}

template<class Visit>
void visit_destinations(const Routes &routes, GPosition route, Visit visit)
{
  if (route && routes[route])
    {
      const Destinations &targets = *static_cast<Destinations *>(routes[route]);
      for (GPosition pos = targets; pos; ++pos)
        visit(static_cast<DjVuPort *>(targets[pos]));
    }
}

// Called with the registry locked. Never dereference an unregistered
// address or a slot reserved by operator new before construction.
bool active(const Slots &slots, const DjVuPort *port)
{
  GPosition pos = slots.contains(port);
  return pos && slots[pos] && port->get_count() > 0;
}

// Snapshot both directions before inserting any routes. Insertion can
// rehash the map, and a self-route belongs to both snapshots.
void copy_links(Routes &routes, const Slots &slots,
                DjVuPort *dst, const DjVuPort *src)
{
  if (dst == src || !active(slots, src))
    return;
  GList<const void *> incoming;
  Destinations outgoing;
  for (GPosition pos = routes; pos; ++pos)
    {
      const DjVuPort *from = static_cast<const DjVuPort *>(routes.key(pos));
      visit_destinations(routes, pos, [&](DjVuPort *to) {
        if (from == src && active(slots, to))
          outgoing.append(to);
        if (to == src && active(slots, from))
          incoming.append(from);
      });
    }
  for (GPosition pos = incoming; pos; ++pos)
    add_destination(routes, static_cast<const DjVuPort *>(incoming[pos]), dst);
  for (GPosition pos = outgoing; pos; ++pos)
    add_destination(routes, dst, static_cast<DjVuPort *>(outgoing[pos]));
}

// Only the legacy closure map represents hop counts as pointers.
int distance_to(const void *value)
{
  return static_cast<int>(reinterpret_cast<size_t>(value));
}

// Breadth-first traversal visits each destination at its shortest distance.
// The source is a receiver only if a route actually leads back to it.
void walk_routes(const Routes &routes, Distances &seen,
                 const DjVuPort *root, int distance, bool include_root)
{
  GList<const void *> pending;
  auto enqueue = [&](const DjVuPort *port, int depth) {
    if (!seen.contains(port))
      {
        seen[port] = reinterpret_cast<void *>(static_cast<size_t>(depth));
        pending.append(port);
      }
  };
  if (include_root)
    enqueue(root, distance);
  else
    visit_destinations(routes, routes.contains(root), [&](DjVuPort *target) {
      enqueue(target, target == root ? 0 : 1);
    });
  for (GPosition pos = pending; pos; ++pos)
    {
      const void *port = pending[pos];
      const int depth = distance_to(seen[port]);
      visit_destinations(routes, routes.contains(port), [&](DjVuPort *target) {
        enqueue(target, depth + 1);
      });
    }
}

// A route owns its destination list, but never the ports in that list.
// The caller holds the registry lock and advances any iterator before this call.
void
remove_destination(Routes &routes, GPosition route, const DjVuPort *dst)
{
  Destinations *targets = static_cast<Destinations *>(routes[route]);
  if (!targets)
    return;
  GPosition pos;
  if (targets->search(const_cast<DjVuPort *>(dst), pos))
    targets->del(pos);
  if (!targets->size())
    {
      delete targets;
      routes.del(route);
    }
}

void disconnect(Routes &routes, const DjVuPort *src, const DjVuPort *dst)
{
  GPosition route = routes.contains(src);
  if (route)
    remove_destination(routes, route, dst);
}

void clear_routes(Routes &routes)
{
  for (GPosition pos = routes; pos; ++pos)
    delete_destinations(routes, pos);
}

// Pin every target before dropping the lock, including alias lookups.
// GPEnabled marks an object already being destroyed with a negative count.
GP<DjVuPort> pin_port(const Slots &slots, const void *address)
{
  DjVuPort *port = static_cast<DjVuPort *>(const_cast<void *>(address));
  GP<DjVuPort> live;
  if (active(slots, port))
    live = port;
  if (live && live->get_count() <= 0)
    live = 0;
  return live;
}

void append_live_port(const Slots &slots,
                      GPList<DjVuPort> &ports, const void *address)
{
  GP<DjVuPort> live = pin_port(slots, address);
  if (live)
    ports.append(live);
}

// Bucket by distance without changing the map's traversal order on ties.
// As for unordered delivery, take references while the registry lock is held.
void
append_by_distance(const Slots &slots, GPList<DjVuPort> &ports,
                   const Distances &distances)
{
  int maximum = 0;
  for (GPosition pos = distances; pos; ++pos)
    {
      const int depth = distance_to(distances[pos]);
      if (depth > maximum)
        maximum = depth;
    }
  GArray<GList<const void *> > buckets(0, maximum);
  for (GPosition pos = distances; pos; ++pos)
    buckets[distance_to(distances[pos])].append(distances.key(pos));
  for (int depth = 0; depth <= maximum; ++depth)
    for (GPosition pos = buckets[depth]; pos; ++pos)
      append_live_port(slots, ports, buckets[depth][pos]);
}

template<class Registry>
void copy_connections(Registry &registry, DjVuPort *dst, const DjVuPort *src,
                      bool constructing)
{
  GCriticalSectionLock lock(&registry.lock);
  if (constructing || active(registry.ports, dst))
    copy_links(registry.routes, registry.ports, dst, src);
}

using Aliases = GMap<GUTF8String, const void *>;

template<class Registry>
void clear_names(Registry &registry)
{
  GCriticalSectionLock lock(&registry.lock);
  registry.aliases.empty();
}

void remove_names(Aliases &aliases, const DjVuPort *port)
{
  for (GPosition pos = aliases; pos; )
    {
      GPosition current = pos;
      ++pos;
      if (aliases[current] == port)
        aliases.del(current);
    }
}

template<class Registry>
GP<DjVuPort> resolve_alias(Registry &registry, const GUTF8String &alias)
{
  GCriticalSectionLock lock(&registry.lock);
  GPosition pos = registry.aliases.contains(alias);
  if (!pos)
    return 0;
  GP<DjVuPort> port = pin_port(registry.ports, registry.aliases[pos]);
  if (!port)
    registry.aliases.del(pos);
  return port;
}

template<class Registry>
GPList<DjVuPort> matching_ports(Registry &registry, const GUTF8String &prefix)
{
  GPList<DjVuPort> list;
  const int length = prefix.length();
  if (!length)
    return list;
  GCriticalSectionLock lock(&registry.lock);
  for (GPosition pos = registry.aliases; pos; ++pos)
    if (!prefix.cmp(registry.aliases.key(pos), length))
      append_live_port(registry.ports, list, registry.aliases[pos]);
  return list;
}

template<class Registry>
void unregister_port(Registry &registry, const DjVuPort *port)
{
  GCriticalSectionLock lock(&registry.lock);
  remove_names(registry.aliases, port);
  registry.ports.del(port);
  Routes &routes = registry.routes;
  GPosition outgoing = routes.contains(port);
  if (outgoing)
    {
      delete_destinations(routes, outgoing);
      routes.del(outgoing);
    }
  for (GPosition pos = routes; pos; )
    {
      GPosition route = pos;
      ++pos;
      remove_destination(routes, route, port);
    }
}

template<class Registry>
void collect_targets(Registry &registry, const DjVuPort *src,
                     GPList<DjVuPort> &list, bool sorted)
{
  GCriticalSectionLock lock(&registry.lock);
  Distances distances;
  walk_routes(registry.routes, distances, src, 0, false);
  if (sorted)
    append_by_distance(registry.ports, list, distances);
  else
    for (GPosition pos = distances; pos; ++pos)
      append_live_port(registry.ports, list, distances.key(pos));
}

// All callbacks use an owning snapshot and run outside the registry lock.
bool answered(bool handled) { return handled; }
bool answered(const GURL &url) { return !url.is_empty(); }

template<class T>
bool answered(const GP<T> &result) { return !!result; }

template<class Result, class Query>
Result first_answer(const GPList<DjVuPort> &ports, Query query)
{
  for (GPosition pos = ports; pos; ++pos)
    {
      Result result = query(*ports[pos]);
      if (answered(result))
        return result;
    }
  return Result();
}

template<class Notify>
void broadcast(const GPList<DjVuPort> &ports, Notify notify)
{
  for (GPosition pos = ports; pos; ++pos)
    notify(*ports[pos]);
}
} // namespace

DjVuPortcaster::DjVuPortcaster(void)
{
}

DjVuPortcaster::~DjVuPortcaster(void)
{
  GCriticalSectionLock lock(&registry.lock);
  clear_routes(registry.routes);
}

GP<DjVuPort>
DjVuPortcaster::is_port_alive(DjVuPort *port)
{
  GCriticalSectionLock lock(&registry.lock);
  return pin_port(registry.ports, port);
}

void
DjVuPortcaster::add_alias(const DjVuPort *port, const GUTF8String &alias)
{
  set_binding(registry.lock, registry.aliases, alias, port);
}

void
DjVuPortcaster::clear_all_aliases(void)
{
  clear_names(get_portcaster()->registry);
}

void
DjVuPortcaster::clear_aliases(const DjVuPort *port)
{
  GCriticalSectionLock lock(&registry.lock);
  remove_names(registry.aliases, port);
}

GP<DjVuPort>
DjVuPortcaster::alias_to_port(const GUTF8String &alias)
{
  return resolve_alias(registry, alias);
}

GPList<DjVuPort>
DjVuPortcaster::prefix_to_ports(const GUTF8String &prefix)
{
  return matching_ports(registry, prefix);
}

void
DjVuPortcaster::del_port(const DjVuPort *port)
{
  unregister_port(registry, port);
}

void
DjVuPortcaster::add_route(const DjVuPort *src, DjVuPort *dst)
{
  GCriticalSectionLock lock(&registry.lock);
  if (active(registry.ports, src) && active(registry.ports, dst))
    add_destination(registry.routes, src, dst);
}

void
DjVuPortcaster::del_route(const DjVuPort *src, DjVuPort *dst)
{
  GCriticalSectionLock lock(&registry.lock);
  disconnect(registry.routes, src, dst);
}

void
DjVuPortcaster::copy_routes(DjVuPort *dst, const DjVuPort *src)
{
  copy_connections(registry, dst, src);
}

void
DjVuPortcaster::add_to_closure(Distances &set, const DjVuPort *dst, int distance)
{
  walk_routes(registry.routes, set, dst, distance, true);
}

void
DjVuPortcaster::compute_closure(const DjVuPort *src, GPList<DjVuPort> &list, bool sorted)
{
  collect_targets(registry, src, list, sorted);
}

GURL
DjVuPortcaster::id_to_url(const DjVuPort * source, const GUTF8String &id)
{
  GPList<DjVuPort> list;
  compute_closure(source, list, true);
  return first_answer<GURL>(list, [&](DjVuPort &port) {
    return port.id_to_url(source, id);
  });
}

GP<DjVuFile>
DjVuPortcaster::id_to_file(const DjVuPort * source, const GUTF8String &id)
{
  GPList<DjVuPort> list;
  compute_closure(source, list, true);
  return first_answer<GP<DjVuFile>>(list, [&](DjVuPort &port) {
    return port.id_to_file(source, id);
  });
}

GP<DataPool>
DjVuPortcaster::request_data(const DjVuPort * source, const GURL & url)
{
  GPList<DjVuPort> list;
  compute_closure(source, list, true);
  return first_answer<GP<DataPool>>(list, [&](DjVuPort &port) {
    return port.request_data(source, url);
  });
}

bool
DjVuPortcaster::notify_error(const DjVuPort * source, const GUTF8String &msg)
{
  GPList<DjVuPort> list;
  compute_closure(source, list, true);
  return first_answer<bool>(list, [&](DjVuPort &port) {
    return port.notify_error(source, msg);
  });
}

bool
DjVuPortcaster::notify_status(const DjVuPort * source, const GUTF8String &msg)
{
  GPList<DjVuPort> list;
  compute_closure(source, list, true);
  return first_answer<bool>(list, [&](DjVuPort &port) {
    return port.notify_status(source, msg);
  });
}

void
DjVuPortcaster::notify_redisplay(const DjVuImage * source)
{
  GPList<DjVuPort> list;
  compute_closure(source, list);
  broadcast(list, [&](DjVuPort &port) { port.notify_redisplay(source); });
}

void
DjVuPortcaster::notify_relayout(const DjVuImage * source)
{
  GPList<DjVuPort> list;
  compute_closure(source, list);
  broadcast(list, [&](DjVuPort &port) { port.notify_relayout(source); });
}

void
DjVuPortcaster::notify_chunk_done(const DjVuPort * source, const GUTF8String &name)
{
  GPList<DjVuPort> list;
  compute_closure(source, list);
  broadcast(list, [&](DjVuPort &port) { port.notify_chunk_done(source, name); });
}

void
DjVuPortcaster::notify_file_flags_changed(const DjVuFile * source,
					  long set_mask, long clr_mask)
{
  GPList<DjVuPort> list;
  compute_closure(source, list);
  broadcast(list, [&](DjVuPort &port) {
    port.notify_file_flags_changed(source, set_mask, clr_mask);
  });
}

void
DjVuPortcaster::notify_doc_flags_changed(const DjVuDocument * source,
					 long set_mask, long clr_mask)
{
  GPList<DjVuPort> list;
  compute_closure(source, list);
  broadcast(list, [&](DjVuPort &port) {
    port.notify_doc_flags_changed(source, set_mask, clr_mask);
  });
}

void
DjVuPortcaster::notify_decode_progress(const DjVuPort * source, float done)
{
  GPList<DjVuPort> list;
  compute_closure(source, list);
  broadcast(list, [&](DjVuPort &port) { port.notify_decode_progress(source, done); });
}

//****************************************************************************
//******************************* DjVuPort ***********************************
//****************************************************************************

GURL
DjVuPort::id_to_url(const DjVuPort *, const GUTF8String &) { return GURL(); }

GP<DjVuFile>
DjVuPort::id_to_file(const DjVuPort *, const GUTF8String &) { return 0; }

GP<DataPool>
DjVuPort::request_data(const DjVuPort *, const GURL &) { return 0; }

bool
DjVuPort::notify_error(const DjVuPort *, const GUTF8String &) { return 0; }

bool
DjVuPort::notify_status(const DjVuPort *, const GUTF8String &) { return 0; }

void
DjVuPort::notify_redisplay(const DjVuImage *) {}

void
DjVuPort::notify_relayout(const DjVuImage *) {}

void
DjVuPort::notify_chunk_done(const DjVuPort *, const GUTF8String &) {}

void
DjVuPort::notify_file_flags_changed(const DjVuFile *, long, long) {}

void
DjVuPort::notify_doc_flags_changed(const DjVuDocument *, long, long) {}

void
DjVuPort::notify_decode_progress(const DjVuPort *, float) {}

//****************************************************************************
//*************************** DjVuSimplePort *********************************
//****************************************************************************

GP<DataPool>
DjVuSimplePort::request_data(const DjVuPort * source, const GURL & url)
{
  G_TRY {
    if (url.is_local_file_url())
    {
      return DataPool::create(url);
    }
  } G_CATCH_ALL {} G_ENDCATCH;
  return 0;
}

bool
DjVuSimplePort::notify_error(const DjVuPort * source, const GUTF8String &msg)
{
   DjVuMessageLite::perror(msg);
   return 1;
}

bool
DjVuSimplePort::notify_status(const DjVuPort * source, const GUTF8String &msg)
{
   DjVuMessageLite::perror(msg);
   return 1;
}





//****************************************************************************
//*************************** DjVuMemoryPort *********************************
//****************************************************************************



#ifdef _WIN32
// Give the DLL a key function so MinGW also exports the vtable for
// clients that construct a DjVuMemoryPort outside the library.
bool
DjVuMemoryPort::inherits(const GUTF8String &class_name) const
{
   return djvu_port_detail::matches(class_name, "DjVuMemoryPort");
}
#endif

GP<DataPool>
DjVuMemoryPort::request_data(const DjVuPort * source, const GURL & url)
{
  return lookup_pool(bindings, url);
}

void
DjVuMemoryPort::add_data(const GURL & url, const GP<DataPool> & pool)
{
  store_pool(bindings, url, pool);
}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif


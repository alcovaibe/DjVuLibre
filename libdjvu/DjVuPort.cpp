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
#include "GOS.h"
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

static DjVuPortcaster *pcaster;

DjVuPortcaster *
DjVuPort::get_portcaster(void)
{
   if (!pcaster) pcaster = new DjVuPortcaster();
   return pcaster;
}

class DjVuPort::DjVuPortCorpse
{
public:
   DjVuPort		* port;
   DjVuPortCorpse	* next;

   DjVuPortCorpse(DjVuPort * _port) : port(_port), next(0) {}
};

//****************************************************************************
//******************************* DjVuPort ***********************************
//****************************************************************************

#define MAX_CORPSE_NUM	128

// Last MAX_CORPSE_NUM addresses of dead DjVuPorts. We want to maintain this
// list because of the way DjVuPort::is_port_alive() works: it accepts an
// address and runs it thru its internal maps. The problem will occur if
// a new DjVuPort is created exactly on place of another one, which just
// died. Here we attempt to remember the last MAX_CORPSE_NUM addresses
// of dead DjVuPorts, and take them into account in DjVuPort::operator new();
GCriticalSection * DjVuPort::corpse_lock;
DjVuPort::DjVuPortCorpse	* DjVuPort::corpse_head;
DjVuPort::DjVuPortCorpse	* DjVuPort::corpse_tail;
int		DjVuPort::corpse_num;

namespace {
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

void copy_links(Routes &routes, const GMap<const void *, void *> &slots,
                DjVuPort *dst, const DjVuPort *src);

// Constructors may only claim slots reserved by DjVuPort::operator new.
void activate_port(GMap<const void *, void *> &slots, DjVuPort *port)
{
  GPosition pos = slots.contains(port);
  if (!pos)
    G_THROW( ERR_MSG("DjVuPort.not_alloc") );
  slots[pos] = port;
}
} // namespace

void *
DjVuPort::operator new (size_t sz)
{
  if (!corpse_lock) corpse_lock=new GCriticalSection();
  
  // Loop until we manage to allocate smth, which is not mentioned in
  // the 'corpse' list. Thus we will avoid allocating a new DjVuPort
  // on place of a dead one. Not *absolutely* secure (only 64 items
  // in the list) but is still better than nothing.
  void * addr=0;
  {
    GCriticalSectionLock lock(corpse_lock);
    
    // Store here addresses, which were found in 'corpse' list.
    // We will free then in the end
    int addr_num=0;
    static void * addr_arr[MAX_CORPSE_NUM];
    
    // Make at most MAX_CORPSE_NUM attempts. During each attempt
    // we try to allocate a block of memory for DjVuPort. If
    // the address of this block is not in the corpse list, we break
    // All addresses will be recorder, so that we can delete them
    // after we're done.
    for(int attempt=0;attempt<MAX_CORPSE_NUM;attempt++)
    {
      void * test_addr=::operator new (sz);
      addr_arr[addr_num++]=test_addr;
      
      // See if 'test_addr' is in the 'corpse' list (was recently used)
      DjVuPortCorpse * corpse;
      for(corpse=corpse_head;corpse;corpse=corpse->next)
        if (test_addr==corpse->port) break;
      if (!corpse)
        {
          addr=test_addr;
          addr_num--;
          break;
        }
    }
    // If all attempts failed (all addresses generated are already
    // in the list of corpses, allocate a new one and proceed
    // w/o additional checks
    if (!addr) addr=::operator new(sz);
    
    // Here 'addr_arr[0<=i<addr_num]' contains addresses, that we
    // tried to allocate, and which need to be freed now
    // 'addr' contains address we want to use.
    addr_num--;
    while(addr_num>=0) ::operator delete(addr_arr[addr_num--]);
  }
  
  DjVuPortcaster * pcaster=get_portcaster();
  set_binding(pcaster->map_lock, pcaster->cont_map, addr, nullptr);
  return addr;
}

void
DjVuPort::operator delete(void * addr)
{
  if (corpse_lock)
  {
    GCriticalSectionLock lock(corpse_lock);
    
    // Add 'addr' to the list of corpses
    if (corpse_tail)
    {
      corpse_tail->next=new DjVuPortCorpse((DjVuPort *) addr);
      corpse_tail=corpse_tail->next;
      corpse_tail->next=0;
    } else
    {
      corpse_head=corpse_tail=new DjVuPortCorpse((DjVuPort *) addr);
      corpse_tail->next=0;
    }
    corpse_num++;
    if (corpse_num>=MAX_CORPSE_NUM)
    {
      DjVuPortCorpse * corpse=corpse_head;
      corpse_head=corpse_head->next;
      delete corpse;
      corpse_num--;
    }
  }
  ::operator delete(addr);
}

DjVuPort::DjVuPort()
{
  DjVuPortcaster *pcaster = get_portcaster();
  GCriticalSectionLock lock(& pcaster->map_lock );
  activate_port(pcaster->cont_map, this);
}

DjVuPort::DjVuPort(const DjVuPort &port) : DjVuPort()
{
  // Registration is complete, but the caller cannot own a GP until we
  // return. Copy the edges now. Delivery still requires a live GP.
  DjVuPortcaster *pcaster = get_portcaster();
  GCriticalSectionLock lock(&pcaster->map_lock);
  copy_links(pcaster->route_map, pcaster->cont_map, this, &port);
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
GP<DataPool>
lookup_pool(GCriticalSection &section, const GPMap<GURL, DataPool> &pools,
            const GURL &url)
{
  GCriticalSectionLock lock(&section);
  GPosition pos = pools.contains(url);
  if (pos)
    return pools[pos];
  return 0;
}

// Keep the legacy untyped storage at the edge of route traversal.
// All destination operations require map_lock.
void add_destination(Routes &routes, const DjVuPort *src, DjVuPort *dst)
{
  if (!routes.contains(src))
    routes[src] = new Destinations();
  Destinations &targets = *static_cast<Destinations *>(routes[src]);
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
  if (route)
    {
      const Destinations &targets = *static_cast<Destinations *>(routes[route]);
      for (GPosition pos = targets; pos; ++pos)
        visit(static_cast<DjVuPort *>(targets[pos]));
    }
}

// Called with the registry locked. Never dereference an unregistered
// address or a slot reserved by operator new before construction.
bool active(const GMap<const void *, void *> &slots, const DjVuPort *port)
{
  GPosition pos = slots.contains(port);
  return pos && slots[pos] && port->get_count() > 0;
}

// Snapshot both directions before inserting any routes. Insertion can
// rehash the map, and a self-route belongs to both snapshots.
void copy_links(Routes &routes, const GMap<const void *, void *> &slots,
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
      const int depth = static_cast<int>(reinterpret_cast<size_t>(seen[port]));
      visit_destinations(routes, routes.contains(port), [&](DjVuPort *target) {
        enqueue(target, depth + 1);
      });
    }
}

// A route owns its destination list, but never the ports in that list.
// The caller holds map_lock and advances any iterator before this call.
void
remove_destination(Routes &routes, GPosition route, const DjVuPort *dst)
{
  Destinations *targets = static_cast<Destinations *>(routes[route]);
  GPosition pos;
  if (targets->search(const_cast<DjVuPort *>(dst), pos))
    targets->del(pos);
  if (!targets->size())
    {
      delete targets;
      routes.del(route);
    }
}

void
append_live_port(DjVuPortcaster &caster, GPList<DjVuPort> &ports, const void *address)
{
  DjVuPort *port = static_cast<DjVuPort *>(const_cast<void *>(address));
  GP<DjVuPort> live = caster.is_port_alive(port);
  if (live)
    ports.append(live);
}

// Bucket by distance without changing the map's traversal order on ties.
// As for unordered delivery, take references while map_lock is held.
void
append_by_distance(DjVuPortcaster &caster, GPList<DjVuPort> &ports,
                   const Distances &distances)
{
  int maximum = 0;
  for (GPosition pos = distances; pos; ++pos)
    {
      const int depth = (int)(size_t)distances[pos];
      if (depth > maximum)
        maximum = depth;
    }
  GArray<GList<const void *> > buckets(0, maximum);
  for (GPosition pos = distances; pos; ++pos)
    buckets[(int)(size_t)distances[pos]].append(distances.key(pos));
  for (int depth = 0; depth <= maximum; ++depth)
    for (GPosition pos = buckets[depth]; pos; ++pos)
      append_live_port(caster, ports, buckets[depth][pos]);
}
} // namespace

DjVuPortcaster::DjVuPortcaster(void)
{
}

DjVuPortcaster::~DjVuPortcaster(void)
{
   GCriticalSectionLock lock(&map_lock);
   for(GPosition pos=route_map;pos;++pos)
      delete_destinations(route_map, pos);
}

GP<DjVuPort>
DjVuPortcaster::is_port_alive(DjVuPort *port)
{
   GP<DjVuPort> gp_port;
   GCriticalSectionLock lock(&map_lock);
   GPosition pos=cont_map.contains(port);
   if (pos && cont_map[pos] && ((DjVuPort *) port)->get_count()>0)
      gp_port=port;
   if (gp_port && gp_port->get_count() <= 0)
      gp_port = 0;
   return gp_port;
}

void
DjVuPortcaster::add_alias(const DjVuPort * port, const GUTF8String &alias)
{
  set_binding(map_lock, a2p_map, alias, port);
}

void
DjVuPortcaster::clear_all_aliases(void)
{
  DjVuPortcaster *p=get_portcaster();
  GCriticalSectionLock lock(&(p->map_lock));
  GPosition pos;
  while((pos=p->a2p_map))
  {
    p->a2p_map.del(pos);
  }
}

void
DjVuPortcaster::clear_aliases(const DjVuPort * port)
{
  GCriticalSectionLock lock(&map_lock);
  for(GPosition pos=a2p_map;pos;)
    if (a2p_map[pos]==port)
    {
      GPosition this_pos=pos;
      ++pos;
      a2p_map.del(this_pos);
    } else ++pos;
}

GP<DjVuPort>
DjVuPortcaster::alias_to_port(const GUTF8String &alias)
{
   GCriticalSectionLock lock(&map_lock);
   GPosition pos;
   if (a2p_map.contains(alias, pos))
   {
      DjVuPort * port=(DjVuPort *) a2p_map[pos];
      GP<DjVuPort> gp_port=is_port_alive(port);
      if (gp_port) return gp_port;
      else a2p_map.del(pos);
   }
   return 0;
}

GPList<DjVuPort>
DjVuPortcaster::prefix_to_ports(const GUTF8String &prefix)
{
  GPList<DjVuPort> list;
  {
    int length=prefix.length();
    if (length)
    {
      GCriticalSectionLock lock(&map_lock);
      for(GPosition pos=a2p_map;pos;++pos)
        if (!prefix.cmp(a2p_map.key(pos), length))
        {
          DjVuPort * port=(DjVuPort *) a2p_map[pos];
          GP<DjVuPort> gp_port=is_port_alive(port);
          if (gp_port) list.append(gp_port);
        }
    }
  }
  return list;
}

void
DjVuPortcaster::del_port(const DjVuPort * port)
{
  GCriticalSectionLock lock(&map_lock);
  
  GPosition pos;
  
  // Update the "aliases map"
  clear_aliases(port);
  
  // Update "contents map"
  if (cont_map.contains(port, pos)) cont_map.del(pos);
  
  // Update "route map"
  if (route_map.contains(port, pos))
  {
    delete_destinations(route_map, pos);
    route_map.del(pos);
  }
  for (pos = route_map; pos; )
    {
      GPosition route = pos;
      ++pos;
      remove_destination(route_map, route, port);
    }
}

void
DjVuPortcaster::add_route(const DjVuPort * src, DjVuPort * dst)
      // Adds route src->dst
{
   GCriticalSectionLock lock(&map_lock);
   if (cont_map.contains(src) && src->get_count()>0 &&
       cont_map.contains(dst) && dst->get_count()>0)
   {
      add_destination(route_map, src, dst);
   }
}

void
DjVuPortcaster::del_route(const DjVuPort * src, DjVuPort * dst)
// Deletes route src->dst
{
  GCriticalSectionLock lock(&map_lock);
  
  GPosition route = route_map.contains(src);
  if (route)
    remove_destination(route_map, route, dst);
}

void
DjVuPortcaster::copy_routes(DjVuPort * dst, const DjVuPort * src)
{
  GCriticalSectionLock lock(&map_lock);
  if (active(cont_map, dst))
    copy_links(route_map, cont_map, dst, src);
}

void
DjVuPortcaster::add_to_closure(Distances &set, const DjVuPort *dst, int distance)
{
  walk_routes(route_map, set, dst, distance, true);
}

void
DjVuPortcaster::compute_closure(const DjVuPort *src, GPList<DjVuPort> &list, bool sorted)
{
   GCriticalSectionLock lock(&map_lock);
   Distances set;
   walk_routes(route_map, set, src, 0, false);
   if (sorted)
     append_by_distance(*this, list, set);
   else
     for (GPosition pos = set; pos; ++pos)
       append_live_port(*this, list, set.key(pos));
}

GURL
DjVuPortcaster::id_to_url(const DjVuPort * source, const GUTF8String &id)
{
   GPList<DjVuPort> list;
   compute_closure(source, list, true);
   GURL url;
   for(GPosition pos=list;pos;++pos)
   {
      url=list[pos]->id_to_url(source, id);
      if (!url.is_empty()) break;
   }
   return url;
}

GP<DjVuFile>
DjVuPortcaster::id_to_file(const DjVuPort * source, const GUTF8String &id)
{
   GPList<DjVuPort> list;
   compute_closure(source, list, true);
   GP<DjVuFile> file;
   for(GPosition pos=list;pos;++pos)
      if ((file=list[pos]->id_to_file(source, id))) break;
   return file;
}

GP<DataPool>
DjVuPortcaster::request_data(const DjVuPort * source, const GURL & url)
{
   GPList<DjVuPort> list;
   compute_closure(source, list, true);
   GP<DataPool> data;
   for(GPosition pos=list;pos;++pos)
     if ((data = list[pos]->request_data(source, url)))
       break;
   return data;
}

bool
DjVuPortcaster::notify_error(const DjVuPort * source, const GUTF8String &msg)
{
   GPList<DjVuPort> list;
   compute_closure(source, list, true);
   for(GPosition pos=list;pos;++pos)
     if (list[pos]->notify_error(source, msg))
       return 1;
   return 0;
}

bool
DjVuPortcaster::notify_status(const DjVuPort * source, const GUTF8String &msg)
{
   GPList<DjVuPort> list;
   compute_closure(source, list, true);
   for(GPosition pos=list;pos;++pos)
     if (list[pos]->notify_status(source, msg))
       return 1;
   return 0;
}

void
DjVuPortcaster::notify_redisplay(const DjVuImage * source)
{
   GPList<DjVuPort> list;
   compute_closure(source, list);
   for(GPosition pos=list; pos; ++pos)
     list[pos]->notify_redisplay(source);
}

void
DjVuPortcaster::notify_relayout(const DjVuImage * source)
{
   GPList<DjVuPort> list;
   compute_closure(source, list);
   for(GPosition pos=list; pos; ++pos)
     list[pos]->notify_relayout(source);
}

void
DjVuPortcaster::notify_chunk_done(const DjVuPort * source, const GUTF8String &name)
{
   GPList<DjVuPort> list;
   compute_closure(source, list);
   for(GPosition pos=list; pos; ++pos)
     list[pos]->notify_chunk_done(source, name);
}

void
DjVuPortcaster::notify_file_flags_changed(const DjVuFile * source,
					  long set_mask, long clr_mask)
{
   GPList<DjVuPort> list;
   compute_closure(source, list);
   for(GPosition pos=list; pos; ++pos)
     list[pos]->notify_file_flags_changed(source, set_mask, clr_mask);
}

void
DjVuPortcaster::notify_doc_flags_changed(const DjVuDocument * source,
					 long set_mask, long clr_mask)
{
   GPList<DjVuPort> list;
   compute_closure(source, list);
   for(GPosition pos=list; pos; ++pos)
     list[pos]->notify_doc_flags_changed(source, set_mask, clr_mask);
}

void
DjVuPortcaster::notify_decode_progress(const DjVuPort * source, float done)
{
   GPList<DjVuPort> list;
   compute_closure(source, list);
   for(GPosition pos=list; pos; ++pos)
     list[pos]->notify_decode_progress(source, done);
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
//      GUTF8String fname=GOS::url_to_filename(url);
//      if (GOS::basename(fname)=="-") fname="-";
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
   return
      (class_name == "DjVuMemoryPort") || DjVuPort::inherits(class_name);
}
#endif

GP<DataPool>
DjVuMemoryPort::request_data(const DjVuPort * source, const GURL & url)
{
  return lookup_pool(lock, map, url);
}

void
DjVuMemoryPort::add_data(const GURL & url, const GP<DataPool> & pool)
{
  set_binding(lock, map, url, pool);
}


#ifdef HAVE_NAMESPACES
}
# ifndef NOT_USING_DJVU_NAMESPACE
using namespace DJVU;
# endif
#endif


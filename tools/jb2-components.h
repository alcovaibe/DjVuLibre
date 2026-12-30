// SPDX-License-Identifier: GPL-2.0-or-later
// Connected-component operations shared by cjb2, cpaldjvu and csepdjvu.
// See those files for the original copyright notices.
#ifndef DJVU_TOOLS_JB2_COMPONENTS_H
#define DJVU_TOOLS_JB2_COMPONENTS_H

#include "GBitmap.h"
#include "GContainer.h"
#include "GRect.h"
#include <algorithm>

namespace jb2
{
// Map live component IDs onto a dense range, preserving the boundary
// between regular components and grid fragments. Cleanup can remove
// even the final regular ID, so the map must cover its original index.
template<class Run>
static int
compact_component_ids(const GTArray<Run> &runs, GTArray<int> &map, int &nregularccs)
{
  int maxccid = nregularccs - 1;
  for (int n = 0; n < runs.size(); ++n)
    if (runs[n].ccid > maxccid)
      maxccid = runs[n].ccid;
  map.resize(0, maxccid);
  for (int n = 0; n <= maxccid; ++n)
    map[n] = -1;
  for (int n = 0; n < runs.size(); ++n)
    if (runs[n].ccid >= 0)
      map[runs[n].ccid] = 1;
  int count = 0;
  for (int n = 0; n <= maxccid; ++n)
    if (map[n] > 0)
      map[n] = count++;
  while (nregularccs > 0 && map[nregularccs-1] < 0)
    --nregularccs;
  if (nregularccs > 0)
    nregularccs = 1 + map[nregularccs-1];
  return count;
}

// Bucket the runs into contiguous component ranges. Once the labels
// have been updated, reuse the map to hold the next free slot per ID.
template<class Run, class CC>
static void
group_runs_by_ccid(GTArray<Run> &runs, GTArray<CC> &ccs, int &nregularccs)
{
  GTArray<int> armap;
  const int nid = compact_component_ids(runs, armap, nregularccs);
  int *rmap = armap;
  int n;
  Run *pruns = runs;
  // Prepare cc descriptors
  ccs.resize(0,nid-1);
  for (n=0; n<nid; n++)
    ccs[n].nrun = 0;
  // Relabel runs
  for (n=0; n<=runs.hbound(); n++)
    {
      Run &run = pruns[n];
      if (run.ccid < 0) continue;  // runs with negative ccids are destroyed
      int oldccid = run.ccid;
      int newccid = rmap[oldccid];
      CC &cc = ccs[newccid];
      run.ccid = newccid;
      cc.nrun += 1;
    }
  // Compute positions for runs of cc
  int frun = 0;
  for (n=0; n<nid; n++)
    {
      ccs[n].frun = rmap[n] = frun;
      frun += ccs[n].nrun;
    }
  // Copy runs
  GTArray<Run> rtmp;
  rtmp.steal(runs);
  Run *ptmp = rtmp;
  runs.resize(0,frun-1);
  pruns = runs;
  for (n=0; n<=rtmp.hbound(); n++)
    {
      int id = ptmp[n].ccid;
      if (id < 0) continue;
      int pos = rmap[id]++;
      pruns[pos] = ptmp[n];
    }
}

// Coordinates in a run are inclusive. The component rectangle is half open.
template<class CC, class Run>
static void
measure_component(CC &cc, GTArray<Run> &runs)
{
  runs.sort(cc.frun, cc.frun+cc.nrun-1);
  const Run *run = &runs[cc.frun];
  int xmin = run->x1, xmax = run->x2;
  int ymin = run->y, ymax = run->y;
  int npix = 0;
  for (int i=0; i<cc.nrun; ++i, ++run)
    {
      if (run->x1 < xmin) xmin = run->x1;
      if (run->x2 > xmax) xmax = run->x2;
      if (run->y < ymin) ymin = run->y;
      if (run->y > ymax) ymax = run->y;
      npix += run->x2 - run->x1 + 1;
    }
  cc.npix = npix;
  cc.bb.xmin = xmin;
  cc.bb.ymin = ymin;
  cc.bb.xmax = xmax + 1;
  cc.bb.ymax = ymax + 1;
}

struct GridKey
{
  short gridi;
  short gridj;
  int group;
};

static inline unsigned int
hash(const GridKey &x)
{
  return (x.gridi<<16) ^ (x.gridj<<8) ^ x.group;
}

static inline bool
operator==(const GridKey &x, const GridKey &y)
{
  return (x.gridi==y.gridi) && (x.gridj==y.gridj) && (x.group==y.group);
}

static int
makeccid(const GridKey &x, GMap<GridKey,int> &map, int &ncc)
{
  GPosition p = map.contains(x);
  if (p) return map[p];
  return map[x] = ncc++;
}

// Keep the first fragment in place. Copy the original run before touch()
// can move the array, so all additional fragments inherit its row and color.
template<class Run>
static void
split_run(GTArray<Run> &runs, int runid, int group, int splitsize,
          GMap<GridKey,int> &map, int &ncc)
{
  const Run original = runs[runid];
  GridKey key;
  key.group = group;
  key.gridi = original.y / splitsize;
  key.gridj = original.x1 / splitsize;
  const int last = original.x2 / splitsize;
  runs[runid].ccid = makeccid(key, map, ncc);
  const int span = last - key.gridj;
  if (span <= 0)
    return;

  int next = runs.size();
  runs.touch(next + span - 1);
  int x = (key.gridj + 1) * splitsize;
  runs[runid].x2 = x - 1;
  while (key.gridj < last)
    {
      ++key.gridj;
      Run &fragment = runs[next++];
      fragment = original;
      fragment.x1 = x;
      x += splitsize;
      fragment.x2 = (std::min)(x - 1, int(original.x2));
      fragment.ccid = makeccid(key, map, ncc);
    }
}

// Read the original component ranges throughout. Newly appended fragments
// are included only when the caller rebuilds the component descriptors.
// Palette encoders merge by color and split by negative component ID.
// Bilevel encoders merge under -1 and split by nonnegative component ID.
template<class Run, class CC>
static void
assign_grid_ids(GTArray<Run> &runs, const GTArray<CC> &ccs,
                int smallsize, int largesize, int CC::*color = nullptr)
{
  int ncc = ccs.size();
  GMap<GridKey,int> map;
  for (int ccid=0; ccid<ccs.size(); ccid++)
    {
      const CC *cc = &ccs[ccid];
      if (cc->nrun <= 0) continue;
      int ccheight = cc->bb.height();
      int ccwidth = cc->bb.width();
      if (ccheight<=smallsize && ccwidth<=smallsize)
        {
          GridKey key;
          key.group = color ? cc->*color : -1;
          key.gridi = (cc->bb.ymin+cc->bb.ymax)/largesize/2;
          key.gridj = (cc->bb.xmin+cc->bb.xmax)/largesize/2;
          int newccid = makeccid(key, map, ncc);
          for(int runid=cc->frun; runid<cc->frun+cc->nrun; runid++)
            runs[runid].ccid = newccid;
        }
      else if (ccheight>=largesize || ccwidth>=largesize)
        {
          const int group = color ? -1 - ccid : ccid;
          for (int runid=cc->frun; runid<cc->frun+cc->nrun; runid++)
            split_run(runs, runid, group, largesize, map, ncc);
        }
    }
}

// -- Creates a bitmap for a particular component
template<class CC, class Run>
static GP<GBitmap>
component_bitmap(const CC &cc, const GTArray<Run> &runs)
{
  const GRect &bb = cc.bb;
  GP<GBitmap> bits = GBitmap::create(bb.height(), bb.width());
  const Run *prun = & runs[(int)cc.frun];
  for (int i=0; i<cc.nrun; i++,prun++)
    {
      if (prun->y<bb.ymin || prun->y>=bb.ymax)
        G_THROW("Internal error (y bounds)");
      if (prun->x1<bb.xmin || prun->x2>=bb.xmax)
        G_THROW("Internal error (x bounds)");
      unsigned char *row = (*bits)[prun->y - bb.ymin];
      for (int x=prun->x1; x<=prun->x2; x++)
        row[x - bb.xmin] = 1;
    }
  return bits;
}
} // namespace jb2
#endif

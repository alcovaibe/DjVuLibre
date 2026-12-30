// SPDX-License-Identifier: GPL-2.0-or-later
// Reading order shared by the bilevel, palette and separated JB2 encoders.
// Adapted from the connected-component routines in cjb2.cpp, cpaldjvu.cpp
// and csepdjvu.cpp. See those files for the original copyright notices.
#ifndef DJVU_TOOLS_READING_ORDER_H
#define DJVU_TOOLS_READING_ORDER_H

#include "GContainer.h"
#include <algorithm>
#include <functional>
#include <vector>

namespace jb2
{
// Collect components overlapping the current line, then refine its lower
// boundary using the upper median. Coordinates grow upwards in DjVu.
template<class Component>
static int
line_end(const std::vector<Component> &ordered, int first, int max_drop,
         std::vector<int> &bottoms)
{
  const int count = static_cast<int>(ordered.size());
  const int min_top = ordered[first].bb.ymax - 1 - max_drop;
  int bottom = ordered[first].bb.ymin;
  bottoms.clear();
  bottoms.push_back(bottom);
  int end = first + 1;
  for (; end < count; ++end)
    {
      const auto &box = ordered[end].bb;
      if (box.ymax - 1 < bottom || box.ymax - 1 < min_top)
        break;
      bottoms.push_back(box.ymin);
      bottom = (std::min)(bottom, box.ymin);
    }
  if (bottoms.size() == 1)
    return end;

  // Preserve the original descending index, including even-sized lines.
  auto median = bottoms.begin() + (bottoms.size() - 1) / 2;
  std::nth_element(bottoms.begin(), median, bottoms.end(), std::greater<int>());
  end = first + 1;
  while (end < count && ordered[end].bb.ymax - 1 >= *median)
    ++end;
  return end;
}

// Only the first regular components participate. Their run ranges are
// disjoint and nonempty, so the first run breaks ties deterministically.
template<class Component, class Run>
static void
sort_reading_order(GTArray<Component> &components, GTArray<Run> &runs,
                   int regular, int width)
{
  if (regular < 2)
    return;
  std::vector<Component> ordered;
  ordered.reserve(regular);
  for (int i = 0; i < regular; ++i)
    ordered.push_back(components[i]);

  std::sort(ordered.begin(), ordered.end(), [](const Component &a, const Component &b) {
    if (a.bb.ymax != b.bb.ymax)
      return a.bb.ymax > b.bb.ymax;
    if (a.bb.xmin != b.bb.xmin)
      return a.bb.xmin < b.bb.xmin;
    return a.frun < b.frun;
  });

  const int max_drop = (std::max)(32, width / 40);
  std::vector<int> bottoms;
  bottoms.reserve(regular);
  for (int first = 0; first < regular; )
    {
      const int end = line_end(ordered, first, max_drop, bottoms);
      std::sort(ordered.begin() + first, ordered.begin() + end,
                [](const Component &a, const Component &b) {
        if (a.bb.xmin != b.bb.xmin)
          return a.bb.xmin < b.bb.xmin;
        if (a.bb.ymax != b.bb.ymax)
          return a.bb.ymax > b.bb.ymax;
        return a.frun < b.frun;
      });
      first = end;
    }

  for (int i = 0; i < regular; ++i)
    {
      const Component &cc = ordered[i];
      components[i] = cc;
      for (int r = cc.frun; r < cc.frun + cc.nrun; ++r)
        runs[r].ccid = i;
    }
}
}
#endif

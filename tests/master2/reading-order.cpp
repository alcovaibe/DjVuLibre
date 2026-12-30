// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"
#include "reading-order.h"
#include <cstdio>

namespace {
struct Box { int xmin, ymin, ymax; };
struct Component { Box bb; int frun, nrun, color; };
struct Run { int ccid; };

bool check(const Box (&boxes)[5], const int (&expected)[5], int width)
{
  GTArray<Component> components(0, 4);
  GTArray<Run> runs(0, 9);
  for (int i = 0; i < 5; ++i)
    {
      components[i] = Component{boxes[i], 2 * i, 2, i + 10};
      runs[2 * i].ccid = runs[2 * i + 1].ccid = i;
    }

  // The fifth component is special. Its position and runs must be untouched.
  jb2::sort_reading_order(components, runs, 4, width);
  for (int i = 0; i < 5; ++i)
    {
      const int original = expected[i];
      const Component &cc = components[i];
      if (cc.frun != 2 * original || cc.nrun != 2 || cc.color != original + 10 ||
          runs[cc.frun].ccid != i || runs[cc.frun + 1].ccid != i)
        return false;
    }
  return true;
}
}

int main()
{
  // For four overlapping marks the descending median is 90, not 81.
  // The leftmost mark belongs to the next line.
  if (!check({{30,96,101}, {10,90,99}, {20,81,96}, {0,75,87}, {0,0,180}},
             {1,2,0,3,4}, 640))
    return 1;
  // Equal left edges use descending top, then ascending first run.
  if (!check({{10,77,85}, {10,78,87}, {10,78,87}, {4,77,88}, {0,0,180}},
             {3,1,2,0,4}, 640))
    return 2;
  // A 40-pixel drop can join a line only at the larger width.
  const Box wide[] = {{30,40,101}, {20,40,61}, {10,40,61}, {0,40,61}, {0,0,180}};
  if (!check(wide, {0,3,2,1,4}, 640) || !check(wide, {3,2,1,0,4}, 1600))
    return 3;
  std::puts("PASS JB2 line boundaries, tie breaks, colors, run IDs and special components");
  return 0;
}

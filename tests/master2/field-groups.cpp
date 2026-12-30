// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise both inline accessors and out-of-line methods across a library boundary.
#include "config.h"
#include "DjVuToPS.h"
#include <stdio.h>
#include <string.h>

static void check(bool ok, const char *why)
{
  if (!ok)
    G_THROW(why);
}

static void booklet()
{
  typedef DjVuToPS::Options Options;
  Options opts;
  check(opts.get_bookletmode() == Options::OFF && opts.get_bookletmax() == 0 &&
        opts.get_bookletalign() == 0 && opts.get_bookletfold() == 18 &&
        opts.get_bookletfold(3) == 19, "Default booklet options");
  opts.set_bookletmode(Options::RECTOVERSO);
  opts.set_bookletmax(9);
  opts.set_bookletalign(-3);
  opts.set_bookletfold(12, 250);
  Options copy = opts;
  opts.set_bookletmax(-1);
  copy.set_bookletfold(-1, -1);
  check(copy.get_bookletmode() == Options::RECTOVERSO && copy.get_bookletmax() == 12 &&
        copy.get_bookletalign() == -3 && copy.get_bookletfold(1) == 12 &&
        copy.get_bookletfold(2) == 13 && opts.get_bookletmax() == 0,
        "Booklet copy, sheet rounding and fold spacing");
  puts("PASS PostScript booklet settings");
}

int main()
{
  G_TRY
    {
      booklet();
    }
  G_CATCH(ex)
    {
      ex.perror();
      return 1;
    }
  G_ENDCATCH;
  return 0;
}

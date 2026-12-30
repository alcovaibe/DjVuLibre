// SPDX-License-Identifier: GPL-2.0-or-later
// Private page selection syntax used by printing, saving and text extraction.
#ifndef DJVU_PAGE_RANGE_H
#define DJVU_PAGE_RANGE_H

#include <cstdlib>

namespace {
namespace PageRange {
enum Use { Print, Save, Text };

inline void skip_spaces(const char *&p)
{
  while (*p == ' ')
    ++p;
}

inline bool read_number(const char *&p, int pages, int &value)
{
  if (*p == '$')
    {
      value = pages;
      ++p;
    }
  else if (*p >= '0' && *p <= '9')
    {
      char *end;
      value = std::strtol(p, &end, 10);
      p = end;
    }
  else
    return false;
  return true;
}

inline int clamp_page(int page, int pages, Use use)
{
  // Only the save job indexes a one-based selection mask.
  const int low = use == Save ? 1 : 0;
  if (page < low)
    page = low;
  return page > pages ? pages : page;
}

template<class Visit>
void emit(int first, int last, int pages, Use use, Visit visit)
{
  first = clamp_page(first, pages, use);
  last = clamp_page(last, pages, use);
  const int step = first <= last ? 1 : -1;
  for (int page = first; ; page += step)
    {
      visit(page);
      if (page == last)
        break;
    }
}

// Return the offending suffix or the whole input for a missing number.
// Printing keeps the first endpoint as a specification for the interval.
// Save and text require an explicit number on the final iteration.
template<class Visit>
const char *parse(const char *input, int pages, Use use, Visit visit)
{
  bool specified = false;
  bool at_start = true;
  int first = 1;
  const char *p = input;
  while (*p)
    {
      if (use != Print)
        specified = false;
      skip_spaces(p);
      if (!*p)
        break;
      int last = at_start ? 1 : pages;
      if (read_number(p, pages, last))
        specified = true;
      skip_spaces(p);
      if (at_start)
        {
          first = last;
          if (*p == '-')
            {
              ++p;
              at_start = false;
              continue;
            }
        }
      if (*p && *p != ',')
        return p;
      if (!specified)
        return input;
      if (*p == ',')
        ++p;
      emit(first, last, pages, use, visit);
      at_start = true;
      if (use == Print)
        specified = false;
    }
  if (use != Print && !specified)
    return input;
  return nullptr;
}
}
}
#endif

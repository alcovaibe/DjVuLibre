/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Exercise both sides of the installed inline / shared library boundary. */
#include <libdjvu/miniexp.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>

/* Use ordinary signed arithmetic only inside the tagged range. This
   independent reference also checks sign extension on wider pointers. */
static int check_tag(int input, int expected)
{
  const miniexp_t tag = miniexp_number(input);
  const size_t bits = (size_t)(expected * 4 + 3);
  if (!miniexp_numberp(tag) || (size_t)tag != bits ||
      miniexp_to_int(tag) != expected || miniexp_to_double(tag) != expected ||
      miniexp_double((double)expected) != tag)
    {
      fprintf(stderr, "Incorrect MiniExp integer tag for %d (expected %d)\n",
              input, expected);
      return 0;
    }
  return 1;
}

static int check_float(double value)
{
  const miniexp_t number = miniexp_double(value);
  const double result = miniexp_to_double(number);
  if (!miniexp_floatnump(number) || !miniexp_doublep(number) ||
      (value == value ? result != value : result == result))
    {
      fprintf(stderr, "Incorrect MiniExp floating result for %g\n", value);
      return 0;
    }
  return 1;
}

int main(void)
{
  const int high = INT_MAX / 4;
  const int low = -high - 1;
  const int values[] = {low, low + 1, -32768, -3, -2, -1, 0, 1, 2, 32767, high - 1, high};
  const double floating[] = {low - 1.0, high + 1.0, low + 0.5, high - 0.5,
                             -0.5, 0.5, -DBL_MAX, DBL_MAX,
#ifdef INFINITY
                             -INFINITY, INFINITY,
#endif
#ifdef NAN
                             NAN,
#endif
  };
  size_t i;
  for (i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
    if (!check_tag(values[i], values[i]))
      return 1;
  /* Direct construction historically keeps the low payload bits. */
  if (!check_tag(low - 1, high) || !check_tag(high + 1, low) ||
      !check_tag(INT_MIN, 0) || !check_tag(INT_MAX, -1))
    return 2;
  for (i = 0; i < sizeof(floating) / sizeof(floating[0]); ++i)
    if (!check_float(floating[i]))
      return 3;
  puts("PASS MiniExp signed tags, pointer bits, boundaries and floating fallback");
  return 0;
}

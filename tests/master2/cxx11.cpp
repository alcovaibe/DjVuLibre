// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the installed API through a C++11 client, including release builds.
#include <libdjvu/ddjvuapi.h>
#include <libdjvu/miniexp.h>
#include <cstdio>
#include <cstring>
#include <memory>
#include <type_traits>
#include <utility>

#if defined(_MSVC_LANG)
static_assert(_MSVC_LANG >= 201103L, "C++11 required");
#else
static_assert(__cplusplus >= 201103L, "C++11 required");
#endif
static_assert(DDJVUAPI_VERSION == 24, "review the API version before changing it");
using Setter = void (*)(ddjvu_context_t *, ddjvu_message_callback_t, void *);
static_assert(std::is_same<Setter, decltype(&ddjvu_message_set_callback)>::value,
              "callback setter signature changed");

static miniexp_t expand_pair(miniexp_io_t *)
{
  return miniexp_cons(miniexp_number(3), miniexp_cons(miniexp_number(4), miniexp_nil));
}

static bool check_reader()
{
  std::unique_ptr<FILE, int (*)(FILE *)> input(std::tmpfile(), &std::fclose);
  if (!input || std::fputs("(|a||b| . 2) @ #a 5 (a . b c)", input.get()) == EOF)
    return false;
  std::rewind(input.get());
  miniexp_io_t io;
  miniexp_io_init(&io);
  miniexp_io_set_input(&io, input.get());
  minivar_t queue = miniexp_nil;
  miniexp_macrochar_t regular[128] = {}, sharp[128] = {};
  regular['@'] = sharp['a'] = expand_pair;
  io.p_macrochar = regular;
  io.p_diezechar = sharp;
  io.p_macroqueue = std::addressof(queue);
  minivar_t pair = miniexp_read_r(&io);
  if (miniexp_car(pair) != miniexp_symbol("a|b") || miniexp_cdr(pair) != miniexp_number(2))
    return false;
  // Read queued terms before resuming the input stream.
  const int expected[] = {3, 4, 3, 4, 5};
  for (int n : expected)
    if (miniexp_read_r(&io) != miniexp_number(n))
      return false;
  return miniexp_read_r(&io) == miniexp_dummy;
}

int main()
{
  using Context = std::unique_ptr<ddjvu_context_t, decltype(&ddjvu_context_release)>;
  Context context(ddjvu_context_create("cxx11"), &ddjvu_context_release);
  if (!context)
    return 1;
  Context moved(std::move(context));
  if (context || !moved)
    return 2;
  ddjvu_message_set_callback(moved.get(), nullptr, nullptr);
  const char *data = nullptr;
  const auto text = miniexp_lstring(3, "a\0b");
  if (miniexp_to_lstr(text, &data) != 3 || !data || std::memcmp(data, "a\0b", 3))
    return 3;
  if (!check_reader())
    return 4;
  std::puts("PASS MiniExp quoted symbols, dotted pairs and macro queues");
  std::puts("PASS C++11 context ownership, API 24 callback and binary strings");
  return 0;
}

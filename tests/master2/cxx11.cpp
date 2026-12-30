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
  std::puts("PASS C++11 context ownership, API 24 callback and binary strings");
  return 0;
}

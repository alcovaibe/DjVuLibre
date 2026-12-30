// Shared by the internal C++ headers and implementations.
#ifndef DJVU_OVERRIDE_H
#define DJVU_OVERRIDE_H

// MSVC can report 199711L in modern modes.
#if __cplusplus >= 201103L || (defined(_MSC_VER) && _MSC_VER >= 1700)
# define DJVU_OVERRIDE override
#else
# define DJVU_OVERRIDE
#endif

#endif

// SPDX-License-Identifier: GPL-2.0-or-later
// GCC 14 emitted both Itanium destructor variants for these internal types
// in the C++98 Linux build. With C++11 they can be fully inlined. Keep
// out-of-line copies for already linked clients using the old headers.
// Only the uncalled, file-local references are unoptimized. The compiler
// generates the actual destructors from the current member declarations.
#if defined(__ELF__) && defined(__GNUC__) && !defined(__clang__)
#include "DjVuDocument.h"
#include "DjVuFile.h"
#include "JB2Image.h"
#ifdef HAVE_NAMESPACES
namespace DJVU {
#endif
template<class T>
__attribute__((used, optimize("O0"))) static void retain_destructor(T *object)
{
  object->~T();
}

template void retain_destructor(decltype(DjVuDocument::properties) *);
template void retain_destructor(decltype(DjVuDocument::legacy) *);
template void retain_destructor(decltype(DjVuDocument::pending) *);
template void retain_destructor(decltype(DjVuFile::state) *);
template void retain_destructor(decltype(DjVuFile::state.includes) *);
template void retain_destructor(decltype(DjVuFile::state.decoder) *);
template void retain_destructor(decltype(DjVuFile::state.source) *);
template void retain_destructor(JB2Dict::JB2Codec::NumberCells *);

// The editor can inline all string-key lookups in a PIC build. Retain the
// weak definition that earlier GCC builds provided to linked clients.
template GCONT HNode *GSetImpl<GUTF8String>::get(const GUTF8String &) const;

// GCC can devirtualize the last DArray<char> used by the message formatter.
// Returning a complete object preserves its existing vtable and typeinfo.
__attribute__((used)) static DArray<char> retain_message_flags()
{
  return DArray<char>();
}
#ifdef HAVE_NAMESPACES
}
#endif

#elif defined(__MINGW32__) && defined(__clang__)
// LLVM-MinGW uses a different set of out-of-line constructors, destructors
// and methods. Explicit instantiations refer to the real types, even for
// protected members. The helpers need no exported names or runtime calls.
#include "DataPool.h"
#include "DjVuInfo.h"
#include "DjVuDocument.h"
#include "DjVuFile.h"
#include "JB2Image.h"
#include "DjVuImage.h"
#include "DjVuNavDir.h"
#include "GMapAreas.h"
#include "GIFFManager.h"
#include "IFFByteStream.h"
#include "XMLTags.h"
#include "ZPCodec.h"
#ifdef HAVE_NAMESPACES
namespace DJVU {
#endif
template<class T>
__attribute__((used, optnone)) static void retain_destructor(T *object)
{
  object->~T();
}
template void retain_destructor(decltype(DjVuDocument::properties) *);
template void retain_destructor(decltype(DjVuDocument::worker) *);
template void retain_destructor(decltype(DjVuFile::state.includes) *);

template<class T, class Arg>
__attribute__((used, optnone)) static T *retain_constructor(Arg arg)
{
  return new T(arg);
}
template JB2Dict::JB2Codec::NumberCells *retain_constructor(int);
template GMapPoly *retain_constructor(const GMapPoly &);

// Bucket lookup now inlines every call to the checked URL accessor.
template GCONT HNode *GSetImpl<GURL>::get_or_throw(const GURL &) const;

template<class T, T Method> __attribute__((used)) static T retain_method()
{
  return Method;
}
using Init = void (GIFFManager::*)(const GUTF8String &);
using DecodeBit = int (ZPCodec::*)(BitContext &);
using CodeDict = void (JB2Dict::JB2Codec::*)(JB2Dict *);
using CodeImage = void (JB2Dict::JB2Codec::*)(JB2Image *);
using NavDir = GP<DjVuNavDir> (*)(const GURL &);
using Image = GP<DjVuImage> (*)(const GP<DjVuFile> &);
using List = GListTemplate<lt_XMLContents, lt_XMLContents>;
using Append = void (List::*)(const lt_XMLContents &);
using Copy = size_t (IFFByteStream::*)(ByteStream &, size_t);
using PageInfoFactory = GP<DjVuInfo> (*)();
using Readers = GListTemplate<GP<DataPool::Reader>, GPBase>;
using ReaderSearch = int (Readers::*)(const GP<DataPool::Reader> &, GPosition &) const;
// Header decoding and reader cleanup now inline these last two calls.
template PageInfoFactory retain_method<PageInfoFactory, &DjVuInfo::create>();
template ReaderSearch retain_method<ReaderSearch, &Readers::search>();
template Init retain_method<Init, &GIFFManager::init>();
// The reorganized codec loops can inline every call to the context decoder.
template DecodeBit retain_method<DecodeBit, &ZPCodec::decoder>();
template CodeDict retain_method<CodeDict, &JB2Dict::JB2Codec::code>();
template CodeImage retain_method<CodeImage, &JB2Dict::JB2Codec::code>();
// The page decoder may now inline both uses of this factory.
template NavDir retain_method<NavDir, &DjVuNavDir::create>();
template Image retain_method<Image, &DjVuImage::create>();
template Append retain_method<Append, &List::append>();
template Copy retain_method<Copy, &IFFByteStream::copy>();
#ifdef HAVE_NAMESPACES
}
#endif
#endif

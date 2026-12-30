// SPDX-License-Identifier: GPL-2.0-or-later
// Private IFF framing shared by annotation and hidden-text page chunks.
#ifndef DJVU_PAGE_CHUNKS_H
#define DJVU_PAGE_CHUNKS_H

#include "IFFByteStream.h"
#include "BSByteStream.h"

#ifdef HAVE_NAMESPACES
namespace DJVU {
#endif
namespace {

// Opening a compressed payload can consume input. Let the reader check for
// duplicate text before starting the BZZ decoder.
struct PagePayload
{
  IFFByteStream &iff;
  bool compressed;

  GP<ByteStream> open() const
  {
    return compressed ? BSByteStream::create(iff.get_bytestream())
                      : iff.get_bytestream();
  }
};

template<class Item>
void read_page_chunks(const GP<ByteStream> &stream, const char *plain,
                      const char *compressed, GP<Item> &item,
                      void (*read)(GP<Item> &, const PagePayload &))
{
  const GP<IFFByteStream> iff = IFFByteStream::create(stream);
  GUTF8String id;
  while (iff->get_chunk(id))
    {
      if (id == plain)
        read(item, PagePayload{*iff, false});
      else if (id == compressed)
        read(item, PagePayload{*iff, true});
      iff->close_chunk();
    }
}

template<class Item, class Encode>
void write_page_chunk(const GP<ByteStream> &stream, const char *id,
                      const GP<Item> &item, Encode encode)
{
  const GP<IFFByteStream> iff = IFFByteStream::create(stream);
  // An empty annotation still queries the position of the wrapped stream.
  if (!item)
    return;
  iff->put_chunk(id);
  {
    // Destroy the encoder and flush its last block before fixing the IFF size.
    const GP<ByteStream> output = BSByteStream::create(iff->get_bytestream(), 50);
    encode(*item, output);
  }
  iff->close_chunk();
}

}
#ifdef HAVE_NAMESPACES
}
#endif
#endif

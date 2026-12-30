// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise private implementations through the public factory return types.
#include "config.h"
#include "BSByteStream.h"
#include "DataPool.h"
#include "GString.h"
#include <stdio.h>
#include <string.h>

static void check(bool ok, const char *why)
{
  if (!ok)
    G_THROW(why);
}

static void check_reader(ByteStream &stream)
{
  char data[6];
  check(stream.readall(data, 4) == 4 && !memcmp(data, "abcd", 4), "Initial read");
  check(!stream.seek(-2, SEEK_CUR) && stream.tell() == 2, "Backward seek");
  check(stream.readall(data, sizeof(data)) == 4 && !memcmp(data, "cdef", 4) &&
        stream.tell() == 6 && !stream.read(data, 1), "Short read at EOF");
}

static void streams()
{
  char data[] = "abcdef";
  GP<ByteStream> copy = ByteStream::create(data, 6);
  GP<ByteStream> view = ByteStream::create_static(data, 6);
  data[0] = 'x';
  char first;
  check(copy->size() == 6 && copy->readat(&first, 1, 0) == 1 && first == 'a' &&
        copy->tell() == 0, "Memory copy and cursor after readat");
  check(view->size() == 6 && view->read8() == 'x', "Static stream aliases the buffer");
  data[0] = 'a';
  view->seek(0);
  bool rejected = false;
  G_TRY { view->write("x", 1); }
  G_CATCH(ex) { rejected = !ex.cmp_cause(ERR_MSG("ByteStream.cant_write")); }
  G_ENDCATCH;
  check(rejected, "Static stream must reject writes");
  check_reader(*view);
  check_reader(*copy);
  GP<DataPool> pool = DataPool::create();
  pool->add_data(data, 6);
  pool->set_eof();
  check_reader(*pool->get_stream());
}

static void bzz_blocks()
{
  GP<ByteStream> encoded = ByteStream::create();
  {
    GP<ByteStream> writer = BSByteStream::create(encoded, BSByteStream::MINBLOCK);
    writer->writall("ab\0c", 4);
    writer->flush();
    writer->writall("def", 3);
    check(writer->tell() == 7, "BZZ uncompressed write position");
  } // The encoder destructor writes the end marker.
  encoded->seek(0);
  GP<ByteStream> reader = BSByteStream::create(encoded);
  char data[8];
  check(reader->readall(data, sizeof(data)) == 7 && !memcmp(data, "ab\0cdef", 7) &&
        reader->tell() == 7 && !reader->read(data, 1), "BZZ block round trip");
  reader = 0;
  encoded->seek(0);
  reader = BSByteStream::create(encoded);
  check(reader->read8() == 'a', "BZZ first byte");
  reader->flush(); // Discard only the unread part of the first block.
  check(reader->readall(data, sizeof(data)) == 3 && !memcmp(data, "def", 3),
        "BZZ flush must resume at the next block");
}

int main()
{
  G_TRY
    {
      streams();
      bzz_blocks();
      const GNativeString value("n=2a!");
      int end = 0;
      check(value.toLong(2, end, 16) == 42 && end == 4 &&
            GUTF8String(value) == "n=2a!", "Native number and UTF-8 conversion");
    }
  G_CATCH(ex)
    {
      ex.perror();
      return 1;
    }
  G_ENDCATCH;
  puts("PASS virtual stream operations, BZZ block boundaries and string conversion");
  return 0;
}

// SPDX-License-Identifier: GPL-2.0-or-later
// Independent TXTa wire example. Also build with the previous headers in
// abi-check.py to call both historical Zone entry points from one binary.
#include "config.h"
#include "ByteStream.h"
#include "DjVuText.h"
#include <cstdio>

namespace {
typedef DjVuTXT::Zone Zone;

// Five UTF-8 bytes, version one, two lines. The first line has two words.
// The second word is relative to the preceding word's lower right corner.
// The second line starts to the left of, and below, the preceding line.
const unsigned char text[] = {
  0,0,5, 'A',' ','B','\n','C', 1,
  1, 128,10, 128,20, 128,90, 128,100, 128,0, 0,0,5, 0,0,2,
  5, 128,4,  128,14, 128,60, 128,10,  128,0, 0,0,3, 0,0,2,
  6, 128,1,  128,1,  128,5,  128,8,   128,0, 0,0,1, 0,0,0,
  6, 128,9,  128,0,  128,5,  128,8,   128,1, 0,0,1, 0,0,0,
  5, 127,254,128,16, 128,30, 128,10,  128,1, 0,0,1, 0,0,0
};

void check(bool value, const char *why)
{
  if (!value)
    G_THROW(why);
}

void verify(const Zone &page)
{
  check(page.children.size() == 2 && page.rect == GRect(10,20,90,100),
        "Page rectangle and line count");
  const Zone &first = page.children[page.children.firstpos()];
  const Zone &last = page.children[page.children.lastpos()];
  check(first.get_parent() == &page && first.children.size() == 2 &&
        first.rect == GRect(14,96,60,10), "First line relative to page");
  const Zone &word = first.children[first.children.lastpos()];
  check(word.get_parent() == &first && word.text_start == 2 && word.text_length == 1 &&
        word.rect == GRect(29,97,5,8), "Second word relative to first");
  check(last.text_start == 4 && last.get_parent() == &page &&
        last.rect == GRect(12,70,30,10), "Second line relative to first");
}

void compare(ByteStream &out, unsigned int start)
{
  check(out.tell() == (long)(sizeof(text) - start), "Zone output size");
  out.seek(0);
  for (unsigned int i = start; i < sizeof(text); ++i)
    check(out.read8() == text[i], "Original zone bytes");
}

void roundtrip()
{
  GP<DjVuTXT> page = DjVuTXT::create();
  GP<ByteStream> input = ByteStream::create(text, sizeof(text));
  page->decode(input);
  verify(page->page_zone);
  check(page->textUTF8 == "A B\nC", "OCR text");
  GP<ByteStream> output = ByteStream::create();
  page->encode(output);
  compare(*output, 0);

  // The last child is incomplete. No partially decoded tree can survive.
  bool failed = false;
  G_TRY {
    page->decode(ByteStream::create(text, sizeof(text)-1));
  } G_CATCH_ALL {
    failed = true;
  } G_ENDCATCH;
  check(failed && page->page_zone.children.isempty() && page->page_zone.rect.isempty(),
        "Reset after incomplete zone record");
  input->seek(0);
  page->decode(input);
  verify(page->page_zone);
}

#ifdef DJVU_TEST_LEGACY_ZONE_IO
void legacy_calls()
{
  const int header = 9;
  Zone root;
  GP<ByteStream> input = ByteStream::create(text, sizeof(text));
  input->seek(header);
  root.decode(input, 5);
  verify(root);
  GP<ByteStream> output = ByteStream::create();
  root.encode(output);
  compare(*output, header);
  const Zone &first = root.children[root.children.firstpos()];
  Zone next;
  input->seek(sizeof(text) - 17);
  next.decode(input, 5, &root, &first);
  check(next.text_start == 4 && next.rect == GRect(12,70,30,10), "Legacy context");
  output = ByteStream::create();
  next.encode(output, &root, &first);
  compare(*output, sizeof(text)-17);
}
#endif
}

int main()
{
  G_TRY {
    roundtrip();
#ifdef DJVU_TEST_LEGACY_ZONE_IO
    legacy_calls();
#endif
  } G_CATCH(error) {
    error.perror();
    return 1;
  } G_ENDCATCH;
  std::puts("PASS OCR zone coordinates, wire bytes, reset and reuse");
  return 0;
}

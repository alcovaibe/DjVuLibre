// SPDX-License-Identifier: GPL-2.0-or-later
// Check XML four-byte prefix detection and the restart point after a BOM.
#include "UnicodeByteStream.h"
#include <stdio.h>
#include <string.h>

static bool
check_xml(bool swapped, bool bom)
{
  const GStringRep::EncodeType encoding =
    swapped ? GStringRep::XUCS4_2143 : GStringRep::XUCS4BE;
  const unsigned int text[] = {0xfeff, '<', 'x', '>', 0x042f, '<', '/', 'x', '>', '\n'};
  const char expected[] = "<x>\xd0\xaf</x>\n";
  GP<ByteStream> input = ByteStream::create();
  // Start inside a larger stream to distinguish relative and absolute seeks.
  input->writall("head", 4);
  const long start = input->tell();
  for (size_t i = bom ? 0 : 1; i < sizeof(text)/sizeof(text[0]); ++i)
    {
      const unsigned char high = text[i] >> 8, low = text[i] & 255;
      const unsigned char bytes[4] = {0, 0, swapped ? low : high, swapped ? high : low};
      input->writall(bytes, sizeof(bytes));
    }
  input->seek(start);
  GP<XMLByteStream> xml = XMLByteStream::create(input);
  if (xml->tell() != start+4 || strcmp(xml->gets(), expected) ||
      xml->get_lines_read() != 1 || xml->gets().length())
    return false;
  xml->set_encodetype(encoding);
  return xml->tell() == start+(bom ? 4 : 0) && !strcmp(xml->gets(), expected);
}

int
main()
{
  G_TRY
    {
      for (int swapped = 0; swapped <= 1; ++swapped)
        for (int bom = 0; bom <= 1; ++bom)
          if (!check_xml(swapped, bom))
            {
              fprintf(stderr, "XML failed for UCS-4 %s, BOM=%d\n",
                      swapped ? "2143" : "BE", bom);
              return 1;
            }
      puts("PASS XML UCS-4 BE and 2143, with and without BOM, text and restart offsets");
    }
  G_CATCH(exc)
    {
      exc.perror();
      return 1;
    }
  G_ENDCATCH;
  return 0;
}

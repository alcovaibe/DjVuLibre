// Confirm that XML export leaves the decoder available for a later image request.
#include "DjVuDocument.h"
#include "DjVuImage.h"
#include "ByteStream.h"
#include <stdio.h>

int
main(int argc, char **argv)
{
  if (argc != 2)
    {
      fprintf(stderr, "Usage: xml-decode PATH-TO-BOOK.djvu\n");
      return 2;
    }
  G_TRY
    {
      GP<DjVuDocument> doc=DjVuDocument::create_wait(GURL::Filename::UTF8(argv[1]));
      // Keep this object alive, so later lookup must find the same file.
      GP<DjVuFile> file=doc->get_djvu_file(0);
      if (!file || !file->is_all_data_present() || file->info)
        return 3;
      GP<ByteStream> before=ByteStream::create();
      doc->writeDjVuXML(before,0,0);
      if (file->is_decoding() || file->is_decode_ok() || file->info ||
          file->fgjb || file->bg44 || file->bgpm || file->fgpm)
        return 4;
      GP<DjVuImage> page=doc->get_page(0,true);
      if (!page || page->get_djvu_file()!=file || !file->is_decode_ok() ||
          !page->get_width() || !page->get_height())
        return 5;
      GP<ByteStream> after=ByteStream::create();
      doc->writeDjVuXML(after,0,0);
      before->seek(0);
      after->seek(0);
      if (!before->size() || before->size()!=after->size() ||
          before->getAsUTF8()!=after->getAsUTF8())
        return 6;
      puts("PASS: no raster decode, normal subsequent decode, identical cached export");
    }
  G_CATCH(exc)
    {
      exc.perror();
      return 1;
    }
  G_ENDCATCH;
  return 0;
}

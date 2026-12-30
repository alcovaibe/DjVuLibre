/* Installed-library check: pass a DjVu filename and expected page count. */
#include <libdjvu/ddjvuapi.h>
#include <libdjvu/miniexp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef DJVU_TEST_UPSTREAM_23
_Static_assert(DDJVUAPI_VERSION == 23, "expected original DjVuLibre headers");
#else
_Static_assert(DDJVUAPI_VERSION >= 24, "expected master2 headers");
#endif

static void pump(ddjvu_context_t *ctx) {
  ddjvu_message_t *msg;
  ddjvu_message_wait(ctx);
  while ((msg=ddjvu_message_peek(ctx))) {
    if(msg->m_any.tag==DDJVU_ERROR) {fprintf(stderr,"%s\n",msg->m_error.message);exit(1);}
    ddjvu_message_pop(ctx);
  }
}
int main(int argc, char **argv){
  if (argc != 3) return 2;
  const char *bytes=NULL;
  miniexp_t value=miniexp_lstring(3, "a\0b");
  if (miniexp_to_lstr(value, &bytes) != 3 || !bytes || memcmp(bytes, "a\0b", 3)) return 12;
  ddjvu_context_t *ctx=ddjvu_context_create("smoke");
  if (!ctx) return 3;
  ddjvu_document_t *doc=ddjvu_document_create_by_filename_utf8(ctx,argv[1],0);
  if (!doc) return 4;
  while (!ddjvu_document_decoding_done(doc)) pump(ctx);
  if (ddjvu_document_decoding_error(doc)) return 5;
  int n=ddjvu_document_get_pagenum(doc);
  if(n != atoi(argv[2])) return 6;
  ddjvu_format_t *fmt=ddjvu_format_create(DDJVU_FORMAT_GREY8,0,NULL);
  if(!fmt) return 7;
  for (int i=0; i<n; i++){
    ddjvu_page_t *page=ddjvu_page_create_by_pageno(doc,i);
    if(!page) return 8;
    while (!ddjvu_page_decoding_done(page)) pump(ctx);
    if (ddjvu_page_decoding_error(page)) return 9;
    if (ddjvu_page_get_width(page)<1 || ddjvu_page_get_height(page)<1) return 10;
    ddjvu_rect_t rect={0,0,96,128};
    char buf[128*96];
    if(!ddjvu_page_render(page,DDJVU_RENDER_COLOR,&rect,&rect,fmt,96,buf)) return 11;
#ifdef DJVU_TEST_RENDER_OUTPUT
    if (fwrite(buf, 1, sizeof(buf), stdout) != sizeof(buf)) return 13;
#endif
    ddjvu_page_release(page);
  }
  ddjvu_format_release(fmt);
  ddjvu_document_release(doc);
  ddjvu_context_release(ctx);
  return 0;
}

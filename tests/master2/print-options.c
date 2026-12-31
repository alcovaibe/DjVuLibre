/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Exercise option parsing through the C API, bypassing djvups prevalidation. */
#include <libdjvu/ddjvuapi.h>
#include <libdjvu/miniexp.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "print-options.c:%d: %s\n", __LINE__, #test); exit(1); \
} } while (0)

/* A finished worker can publish its status before queuing the last
   progress message. Wait for the message itself before releasing the job. */
static void wait_for(ddjvu_context_t *ctx, ddjvu_document_t *doc,
                     ddjvu_page_t *page, ddjvu_job_t *job)
{
    CHECK(job);
    int printing = !page && job != ddjvu_document_job(doc);
    int percent = -1, pageinfo = 0;
    time_t finished = 0;
    for (;;) {
        ddjvu_message_t *msg;
        int done = ddjvu_job_done(job);
        if (!done)
            ddjvu_message_wait(ctx);
        while ((msg = ddjvu_message_peek(ctx))) {
            if (msg->m_any.tag == DDJVU_ERROR) {
                fprintf(stderr, "Unexpected error: %s\n", msg->m_error.message);
                exit(1);
            }
            if (msg->m_any.tag == DDJVU_PROGRESS) {
                CHECK(printing && msg->m_any.context == ctx);
                CHECK(msg->m_any.document == doc && !msg->m_any.page);
                CHECK(msg->m_any.job == job);
                int next = msg->m_progress.percent;
                CHECK(percent < 0 ? next == 0 : next > percent);
                CHECK(next <= 100);
                CHECK(msg->m_progress.status ==
                      (next == 100 ? DDJVU_JOB_OK : DDJVU_JOB_STARTED));
                percent = next;
            }
            if (msg->m_any.page) {
                CHECK(page && msg->m_any.page == page && msg->m_any.job == job);
                CHECK(msg->m_any.context == ctx && msg->m_any.document == doc);
                if (msg->m_any.tag == DDJVU_PAGEINFO)
                    pageinfo = 1;
                if (msg->m_any.tag == DDJVU_RELAYOUT || msg->m_any.tag == DDJVU_REDISPLAY)
                    CHECK(pageinfo);
            }
            ddjvu_message_pop(ctx);
        }
        if (done) {
            CHECK(!ddjvu_job_error(job));
            if ((!printing || percent == 100) && (!page || pageinfo))
                return;
            if (!finished)
                finished = time(NULL);
            CHECK(difftime(time(NULL), finished) < 5);
        }
    }
}

static void check_rejected(ddjvu_context_t *ctx, ddjvu_document_t *doc)
{
    static const char *bad[] = {
        "--format=pdf", "level=0", "-level=2x", "orientation=sideways",
        "mode=red", "zoom=24", "zoom=2401", "--gamma=0.2", "gamma=5.1",
        "copies=0", "copies=1000000", "color=on", "grayscale=yes", "srgb=off",
        "frame=n", "cropmarks=1", "-text=maybe", "booklet=both",
        "bookletmax=-1", "bookletalign=721", "bookletfold=2+721",
        "bookletfold=3+4x", "---page=1", "unknown"
    };
    FILE *out = tmpfile();
    CHECK(out);
    for (size_t i = 0; i < COUNT(bad); ++i) {
        const char *args[] = {"page=1", bad[i]};
        ddjvu_message_t *msg;
        int errors = 0;
        CHECK(!ddjvu_document_print(doc, out, COUNT(args), args));
        while ((msg = ddjvu_message_peek(ctx))) {
            if (msg->m_any.tag == DDJVU_ERROR) {
                CHECK(msg->m_any.document == doc);
                CHECK(msg->m_error.message && strstr(msg->m_error.message, bad[i]));
                ++errors;
            }
            ddjvu_message_pop(ctx);
        }
        CHECK(errors == 1 && ftell(out) == 0);
    }
    CHECK(!fclose(out));
}

static ddjvu_message_t *check_error_origin(ddjvu_context_t *ctx,
                                           ddjvu_document_t *doc, const char *option)
{
    ddjvu_message_t *msg = ddjvu_message_peek(ctx);
    CHECK(msg && msg->m_any.tag == DDJVU_ERROR && msg->m_error.any.tag == DDJVU_ERROR);
    CHECK(msg->m_error.any.context == ctx && msg->m_error.any.document == doc);
    CHECK(!msg->m_error.any.page && msg->m_error.any.job == ddjvu_document_job(doc));
    CHECK(msg->m_error.message && strstr(msg->m_error.message, option));
    return msg;
}

/* Invalid print options enqueue errors synchronously, before any worker starts.
   Releasing a document keeps a borrowed message valid until pop, but removes
   its undelivered messages without disturbing other documents in the queue. */
static void check_message_release(ddjvu_context_t *ctx, ddjvu_document_t *other,
                                  const char *filename)
{
    ddjvu_document_t *doc = ddjvu_document_create_by_filename_utf8(ctx, filename, 0);
    CHECK(doc);
    wait_for(ctx, doc, NULL, ddjvu_document_job(doc));
    FILE *out = tmpfile();
    CHECK(out);
    const char *held = "held-option", *drop = "drop-option";
    const char *first = "first-option", *last = "last-option";
    CHECK(!ddjvu_document_print(doc, out, 1, &held));
    ddjvu_message_t *msg = check_error_origin(ctx, doc, held);
    const char *text = msg->m_error.message;
    CHECK(!ddjvu_document_print(doc, out, 1, &drop));
    CHECK(!ddjvu_document_print(other, out, 1, &first));
    CHECK(!ddjvu_document_print(doc, out, 1, &drop));
    CHECK(!ddjvu_document_print(other, out, 1, &last));
    ddjvu_document_release(doc);
    CHECK(ddjvu_message_peek(ctx) == msg && ddjvu_message_wait(ctx) == msg);
    CHECK(msg->m_any.tag == DDJVU_ERROR && msg->m_error.any.context == ctx);
    CHECK(!msg->m_any.document && !msg->m_any.job && !msg->m_any.page);
    CHECK(msg->m_error.message == text && strstr(text, held));
    ddjvu_message_pop(ctx);
    check_error_origin(ctx, other, first);
    ddjvu_message_pop(ctx);
    check_error_origin(ctx, other, last);
    ddjvu_message_pop(ctx);
    CHECK(!ddjvu_message_peek(ctx));
    CHECK(!fclose(out));
}

static void check_output(ddjvu_context_t *ctx, ddjvu_document_t *doc,
                         int argc, const char *const *args,
                         size_t count, const char *const *markers)
{
    FILE *out = tmpfile();
    CHECK(out);
    ddjvu_job_t *job = ddjvu_document_print(doc, out, argc, args);
    wait_for(ctx, doc, NULL, job);
    ddjvu_job_release(job);
    rewind(out);
    char line[256];
    size_t i = 0;
    while (i < count && fgets(line, sizeof(line), out)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strcmp(line, markers[i]))
            ++i;
    }
    CHECK(i == count && !ferror(out));
    CHECK(!fclose(out));
}

static void check_print(ddjvu_context_t *ctx, ddjvu_document_t *doc)
{
    static const char *args[] = {
        "--page=2", "pages=1", "format=ps", "level=2", "-orientation=p",
        "mode=bw", "zoom=fit_page", "grayscale", "color=yes", "colormatch=no",
        "gamma=2", "copies=3", "frame", "--cropmarks=no", "-text=no",
        "-booklet=no", "bookletmax=4", "bookletalign=-720", "bookletfold=2+720"
    };
    static const char *markers[] = {
        "%%LanguageLevel: 2", "%%Pages: 2", "%%BeginFeature: NumCopies 3",
        "%%Page: 2 1", "%%Page: 1 2"
    };
    check_output(ctx, doc, COUNT(args), args, COUNT(markers), markers);
}

static void check_booklet(ddjvu_context_t *ctx, ddjvu_document_t *doc)
{
    static const char *args[] = {
        "page=2-1", "booklet=rectoverso", "mode=bw", "cropmarks=yes",
        "bookletalign=4", "bookletfold=2+8"
    };
    /* Two pages require one blank on each side and opposite offsets. */
    static const char *markers[] = {
        "%%Pages: 2", "%%Page: (0,2) 0", " /w ph 12 sub 2 div def",
        " /m1 6 def", " /m2 2 def", "% -- folding marks", "showpage",
        "%%Page: (1,0) 1", " /w ph 12 sub 2 div def",
        " /m1 -2 def", " /m2 -6 def", "% -- folding marks", "showpage"
    };
    check_output(ctx, doc, COUNT(args), args, COUNT(markers), markers);
}

enum { WIDTH = 37, HEIGHT = 49, PIXELS = WIDTH * HEIGHT };

static void render(ddjvu_page_t *page, ddjvu_format_style_t style, int count,
                   unsigned int *args, int bytes, void *data)
{
    ddjvu_rect_t rect = {0, 0, WIDTH, HEIGHT};
    ddjvu_format_t *fmt = ddjvu_format_create(style, count, args);
    CHECK(fmt);
    ddjvu_format_set_ditherbits(fmt, 32);
    CHECK(ddjvu_page_render(page, DDJVU_RENDER_COLOR, &rect, &rect, fmt,
                            WIDTH * bytes, (char *)data));
    ddjvu_format_release(fmt);
}

/* Compare both bit orders to the corresponding grey row, including the
   padding of a partial byte. The tile uses coordinates from the top left. */
static void check_packed(ddjvu_page_t *page, ddjvu_render_mode_t mode)
{
    enum { W = 157, H = 211, X = 3, Y = 7, TW = 141, TH = 189, STRIDE = (TW+7)/8 };
    ddjvu_rect_t all = {0, 0, W, H}, tile = {X, Y, TW, TH};
    unsigned char grey[H][W], bits[TH][STRIDE];
    ddjvu_format_t *fmt = ddjvu_format_create(DDJVU_FORMAT_GREY8, 0, NULL);
    CHECK(fmt);
    CHECK(ddjvu_page_render(page, mode, &all, &all, fmt, W, (char *)grey));
    ddjvu_format_release(fmt);

    for (int msb = 0; msb <= 1; ++msb) {
        ddjvu_format_style_t style = msb ? DDJVU_FORMAT_MSBTOLSB : DDJVU_FORMAT_LSBTOMSB;
        fmt = ddjvu_format_create(style, 0, NULL);
        CHECK(fmt);
        ddjvu_format_set_y_direction(fmt, 1);
        memset(bits, 0xff, sizeof(bits));
        CHECK(ddjvu_page_render(page, mode, &all, &tile, fmt, STRIDE, (char *)bits));
        ddjvu_format_release(fmt);
        int ink = 0;
        for (int y = 0; y < TH; ++y) {
            for (int x = 0; x < STRIDE * 8; ++x) {
                int dark = x < TW && grey[H-Y-TH+y][X+x] < 192;
                int shift = msb ? 7 - x%8 : x%8;
                CHECK(((bits[y][x/8] >> shift) & 1) == dark);
                ink += dark;
            }
        }
        CHECK(ink > 0 && ink < TW*TH);
    }
}

/* Keep the decoded page open so the thumbnail can reuse it. */
static void check_thumbnail(ddjvu_context_t *ctx, ddjvu_document_t *doc)
{
    ddjvu_status_t status = ddjvu_thumbnail_status(doc, 0, 1);
    CHECK(status == DDJVU_JOB_STARTED || status == DDJVU_JOB_OK);
    time_t started = time(NULL);
    for (;;) {
        ddjvu_message_t *msg = ddjvu_message_peek(ctx);
        CHECK(difftime(time(NULL), started) < 10);
        if (!msg)
            continue;
        CHECK(msg->m_any.tag != DDJVU_ERROR);
        if (msg->m_any.tag == DDJVU_THUMBNAIL) {
            CHECK(msg->m_any.context == ctx && msg->m_any.document == doc);
            CHECK(!msg->m_any.page && msg->m_any.job == ddjvu_document_job(doc));
            CHECK(msg->m_thumbnail.pagenum == 0);
            ddjvu_message_pop(ctx);
            break;
        }
        ddjvu_message_pop(ctx);
    }
    CHECK(ddjvu_thumbnail_status(doc, 0, 0) == DDJVU_JOB_OK);
    int w = WIDTH, h = HEIGHT;
    ddjvu_format_t *fmt = ddjvu_format_create(DDJVU_FORMAT_GREY8, 0, NULL);
    CHECK(fmt);
    char pixels[PIXELS] = {0};
    CHECK(ddjvu_thumbnail_render(doc, 0, &w, &h, fmt, WIDTH, pixels));
    CHECK(w > 0 && w <= WIDTH && h > 0 && h <= HEIGHT);
    CHECK(w == WIDTH || h == HEIGHT);
    int varied = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            varied |= pixels[y * WIDTH + x] != pixels[0];
    CHECK(varied);
    ddjvu_format_release(fmt);
}

static void check_formats(ddjvu_context_t *ctx, ddjvu_document_t *doc)
{
    unsigned int mask16[] = {0xf800, 0x07e0, 0x001f};
    unsigned int mask32[] = {0xff0000, 0xff00, 0xff, 0xa5000081};
    unsigned int palette[216];
    unsigned char rgb[PIXELS][3], indexed[PIXELS];
    uint16_t rgb16[PIXELS];
    uint32_t rgb32[PIXELS];
    for (unsigned int i = 0; i < COUNT(palette); ++i)
        palette[i] = 215 - i;

    CHECK(!ddjvu_format_create(DDJVU_FORMAT_GREY8, 1, mask16));
    CHECK(!ddjvu_format_create(DDJVU_FORMAT_PALETTE8, 215, palette));
    CHECK(!ddjvu_format_create(DDJVU_FORMAT_PALETTE8, 216, NULL));
    CHECK(!ddjvu_format_create(DDJVU_FORMAT_RGBMASK32, 2, mask32));
    CHECK(!ddjvu_format_create(DDJVU_FORMAT_RGBMASK16, 3, NULL));
    ddjvu_page_t *page = ddjvu_page_create_by_pageno(doc, 0);
    CHECK(page);
    wait_for(ctx, doc, page, ddjvu_page_job(page));
    render(page, DDJVU_FORMAT_RGB24, 0, NULL, 3, rgb);
    render(page, DDJVU_FORMAT_RGBMASK16, 3, mask16, 2, rgb16);
    render(page, DDJVU_FORMAT_RGBMASK32, 4, mask32, 4, rgb32);
    render(page, DDJVU_FORMAT_PALETTE8, 216, palette, 1, indexed);
    for (int i = 0; i < PIXELS; ++i) {
        unsigned int r = rgb[i][0], g = rgb[i][1], b = rgb[i][2];
        unsigned int index = (r+25)/51 * 36 + (g+25)/51 * 6 + (b+25)/51;
        unsigned int expected = ((r*31+127)/255 << 11) |
                                ((g*63+127)/255 << 5) | ((b*31+127)/255);
        CHECK(rgb16[i] == expected);
        CHECK(rgb32[i] == (((r << 16) | (g << 8) | b) ^ mask32[3]));
        CHECK(indexed[i] == palette[index]);
    }
    check_packed(page, DDJVU_RENDER_COLORONLY);
    check_packed(page, DDJVU_RENDER_MASKONLY);
    check_thumbnail(ctx, doc);
    ddjvu_page_release(page);
    mask16[1] = 0;
    CHECK(!ddjvu_format_create(DDJVU_FORMAT_RGBMASK16, 3, mask16));
    mask32[2] = 0x55;
    CHECK(!ddjvu_format_create(DDJVU_FORMAT_RGBMASK32, 4, mask32));
}

/* A single-page file with a legacy ANTa string. A raw tab and an unknown
   escape select compatibility mode. A quoted double quote stays literal. */
static void check_legacy_annotation(ddjvu_context_t *ctx)
{
    static const char annotation[] = "(metadata (Title \"a\\q\tb\\\"c\"))";
    static const unsigned char header[] = {
        'A','T','&','T', 'F','O','R','M', 0,0,0,30 + sizeof(annotation) - 1,
        'D','J','V','U', 'I','N','F','O', 0,0,0,10,
        0,16, 0,16, 24,0, 44,1, 22,1,
        'A','N','T','a', 0,0,0,sizeof(annotation) - 1
    };
    ddjvu_document_t *doc = ddjvu_document_create(ctx, NULL, 0);
    CHECK(doc);
    ddjvu_stream_write(doc, 0, (const char *)header, sizeof(header));
    ddjvu_stream_write(doc, 0, annotation, sizeof(annotation) - 1);
    ddjvu_stream_close(doc, 0, 0);
    wait_for(ctx, doc, NULL, ddjvu_document_job(doc));
    miniexp_t anno = ddjvu_document_get_pageanno(doc, 0);
    CHECK(miniexp_consp(anno));
    const char *title = ddjvu_anno_get_metadata(anno, miniexp_symbol("Title"));
    CHECK(title && !strcmp(title, "a\\q\tb\"c"));
    ddjvu_miniexp_release(doc, anno);
    ddjvu_document_release(doc);
}

static void check_fileinfo_prefix(ddjvu_document_t *doc)
{
    int files = ddjvu_document_get_filenum(doc);
    int pages = 0;
    for (int i = 0; i < files; ++i) {
        ddjvu_fileinfo_t full, prefix;
        const char *guard = "untouched";
        CHECK(ddjvu_document_get_fileinfo(doc, i, &full) == DDJVU_JOB_OK);
        CHECK(full.id && full.name && full.title && full.size > 0);
        if (full.type == 'P') {
            CHECK(full.pageno == pages);
            ++pages;
        } else {
            CHECK(full.pageno == -1);
        }
        prefix.id = prefix.name = prefix.title = guard;
        CHECK(ddjvu_document_get_fileinfo_imp(doc, i, &prefix,
              offsetof(ddjvu_fileinfo_t, id)) == DDJVU_JOB_OK);
        CHECK(prefix.type == full.type && prefix.pageno == full.pageno &&
              prefix.size == full.size && prefix.id == guard &&
              prefix.name == guard && prefix.title == guard);
    }
    CHECK(pages > 0 && pages == ddjvu_document_get_pagenum(doc));
}

static void check_pageinfo_prefix(ddjvu_document_t *doc)
{
    ddjvu_pageinfo_t full, prefix;
    CHECK(ddjvu_document_get_pageinfo(doc, 0, &full) == DDJVU_JOB_OK);
    CHECK(full.width > 0 && full.height > 0 && full.dpi > 0);
    /* API 17 callers only provided storage for the first three fields. */
    prefix.rotation = -1;
    prefix.version = -1;
    CHECK(ddjvu_document_get_pageinfo_imp(doc, 0, &prefix, 3 * sizeof(int)) == DDJVU_JOB_OK);
    CHECK(prefix.width == full.width && prefix.height == full.height &&
          prefix.dpi == full.dpi && prefix.rotation == -1 && prefix.version == -1);
}

/* A stream request owns its name and URL until the message is popped.
   Feed the bundled document in several writes, as a C client would. */
static void check_streamed_document(const char *filename)
{
    const char *url = "https://example.invalid/manual.djvu";
    ddjvu_context_t *ctx = ddjvu_context_create("stream-test");
    CHECK(ctx);
    ddjvu_document_t *doc = ddjvu_document_create(ctx, url, 0);
    CHECK(doc);
    for (;;) {
        ddjvu_message_t *msg = ddjvu_message_wait(ctx);
        CHECK(msg && msg->m_any.tag != DDJVU_ERROR);
        if (msg->m_any.tag == DDJVU_NEWSTREAM) {
            CHECK(msg->m_any.context == ctx && msg->m_any.document == doc);
            CHECK(msg->m_any.job == ddjvu_document_job(doc));
            CHECK(msg->m_newstream.streamid == 0);
            CHECK(msg->m_newstream.name && !strcmp(msg->m_newstream.name, "manual.djvu"));
            CHECK(msg->m_newstream.url && !strcmp(msg->m_newstream.url, url));
            ddjvu_message_pop(ctx);
            break;
        }
        ddjvu_message_pop(ctx);
    }
    FILE *input = fopen(filename, "rb");
    CHECK(input);
    char bytes[1024];
    size_t count;
    while ((count = fread(bytes, 1, sizeof(bytes), input)) != 0)
        ddjvu_stream_write(doc, 0, bytes, (unsigned long)count);
    CHECK(feof(input) && !fclose(input));
    ddjvu_stream_close(doc, 0, 0);
    wait_for(ctx, doc, NULL, ddjvu_document_job(doc));
    check_pageinfo_prefix(doc);
    check_fileinfo_prefix(doc);
    CHECK(ddjvu_document_check_pagedata(doc, 0));
    ddjvu_document_release(doc);
    ddjvu_context_release(ctx);
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    check_streamed_document(argv[1]);
    ddjvu_context_t *ctx = ddjvu_context_create("print-options");
    CHECK(ctx);
    ddjvu_document_t *doc = ddjvu_document_create_by_filename_utf8(ctx, argv[1], 0);
    CHECK(doc);
    wait_for(ctx, doc, NULL, ddjvu_document_job(doc));
    check_rejected(ctx, doc);
    check_print(ctx, doc);
    check_booklet(ctx, doc);
    check_formats(ctx, doc);
    check_pageinfo_prefix(doc);
    check_fileinfo_prefix(doc);
    check_message_release(ctx, doc, argv[1]);
    ddjvu_document_release(doc);
    check_legacy_annotation(ctx);
    ddjvu_context_release(ctx);
    puts("PASS streamed documents, job progress, page messages, thumbnails, print options, page order, RGB masks, XOR, indexed color, packed tiles, file info and legacy annotations");
    return 0;
}

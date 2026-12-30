/* C11 regression for the public display-stripe API (#16). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libdjvu/ddjvuapi.h>

#if !DDJVUAPI_HAS_SUBPIXEL
#error "Installed header lacks the subpixel extension"
#endif

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "Line %d: %s\n", __LINE__, #expr); exit(1); \
} } while (0)

static void wait_for(ddjvu_context_t *ctx, ddjvu_job_t *job)
{
    while (!ddjvu_job_done(job)) {
        ddjvu_message_wait(ctx);
        ddjvu_message_t *msg;
        while ((msg = ddjvu_message_peek(ctx))) {
            if (msg->m_any.tag == DDJVU_ERROR)
                fprintf(stderr, "%s\n", msg->m_error.message);
            ddjvu_message_pop(ctx);
        }
    }
    CHECK(!ddjvu_job_error(job));
}

enum { stride = 127, height = 40, capacity = stride*height };

static void render(ddjvu_page_t *page, ddjvu_format_t *fmt, ddjvu_render_mode_t mode,
                   ddjvu_rect_t all, ddjvu_rect_t rect, unsigned char *dst)
{
    CHECK(3*rect.w < stride && rect.h <= height);
    memset(dst, 0x5a, capacity);
    CHECK(ddjvu_page_render(page, mode, &all, &rect, fmt, stride, (char *)dst));
    for (unsigned y = 0; y < rect.h; y++)
        for (unsigned j = 3*rect.w; j < stride; j++)
            CHECK(dst[y*stride+j] == 0x5a);
}

static void check_mask(ddjvu_page_t *page, int rot, int w, int h, int top, int down)
{
    ddjvu_page_set_rotation(page, (ddjvu_page_rotation_t)rot);
    ddjvu_rect_t all = {-4, 8, w, h}, fine = {0, 0, 3*w, h};
    ddjvu_format_t *gray = ddjvu_format_create(DDJVU_FORMAT_GREY8, 0, NULL);
    CHECK(gray && !ddjvu_format_set_subpixel(gray, DDJVU_SUBPIXEL_RGB));
    ddjvu_format_set_row_order(gray, top);
    unsigned char samples[capacity], full[capacity], tile[capacity], original[capacity];
    CHECK(ddjvu_page_render(page, DDJVU_RENDER_MASKONLY, &fine, &fine,
                            gray, stride, (char *)samples));
    ddjvu_format_release(gray);
    for (int bgr = 0; bgr < 2; bgr++) {
        ddjvu_format_t *fmt = ddjvu_format_create(
            bgr ? DDJVU_FORMAT_BGR24 : DDJVU_FORMAT_RGB24, 0, NULL);
        CHECK(fmt);
        ddjvu_format_set_row_order(fmt, top);
        ddjvu_format_set_y_direction(fmt, down);
        /* Use a tinted white point in the BGR buffer to catch swapped colors. */
        const int white[3] = {bgr ? 213 : 255, bgr ? 234 : 255, 255};
        if (bgr) ddjvu_format_set_white(fmt, white[0], white[1], white[2]);
        render(page, fmt, DDJVU_RENDER_COLOR, all, all, original);
        for (int panel = 0; panel < 2; panel++) {
            CHECK(ddjvu_format_set_subpixel(fmt, panel ? DDJVU_SUBPIXEL_BGR : DDJVU_SUBPIXEL_RGB));
            render(page, fmt, DDJVU_RENDER_COLOR, all, all, full);
            if (!rot && w == 13 && h == 27 && !bgr && !panel) {
                /* Native vertical edge between source columns 7 and 8. */
                CHECK(full[6] == 28 && full[7] == 85 && full[8] == 170 && full[9] == 227);
                CHECK(memcmp(full, original, capacity));
            }
            /* Reference: two successive sums over three samples, rounded once. */
            for (int y = 0; y < h; y++)
                for (int x = 0; x < 3*w; x++) {
                    int sum = 0;
                    for (int i = -1; i <= 1; i++)
                        for (int j = -1; j <= 1; j++) {
                            int k = x+i+j;
                            sum += samples[y*stride+(k < 0 ? 0 : k >= 3*w ? 3*w-1 : k)];
                        }
                    int at = 3*(x/3) + (bgr == panel ? x%3 : 2-x%3);
                    int value = white[at%3];
                    int expected = value - ((9*255-sum)*value + (9*255)/2)/(9*255);
                    CHECK(full[y*stride+at] == expected);
                }
            /* One-pixel-wide tiles, including both page borders. */
            for (int x = 0; x < w; x++) {
                ddjvu_rect_t part = {all.x+x, all.y+1, 1, h-3};
                render(page, fmt, DDJVU_RENDER_MASKONLY, all, part, tile);
                int start = top == down ? 1 : 2;
                for (int y = 0; y < h-3; y++)
                    CHECK(!memcmp(tile+y*stride, full+(y+start)*stride+3*x, 3));
            }
        }
        CHECK(ddjvu_format_set_subpixel(fmt, DDJVU_SUBPIXEL_NONE));
        render(page, fmt, DDJVU_RENDER_COLOR, all, all, full);
        CHECK(!memcmp(full, original, capacity));
        ddjvu_format_release(fmt);
    }
}

static void check_color(ddjvu_page_t *page)
{
    ddjvu_format_t *fmt = ddjvu_format_create(DDJVU_FORMAT_RGB24, 0, NULL);
    CHECK(fmt);
    ddjvu_rect_t all = {0, 0, 640, 800}, part = {51, 101, 34, 30};
    unsigned char before[capacity], after[capacity];
    render(page, fmt, DDJVU_RENDER_COLORONLY, all, part, before);
    CHECK(ddjvu_format_set_subpixel(fmt, DDJVU_SUBPIXEL_BGR));
    render(page, fmt, DDJVU_RENDER_COLOR, all, part, after);
    CHECK(!memcmp(before, after, capacity));
    ddjvu_format_release(fmt);
}

int main(int argc, char **argv)
{
    CHECK(argc == 3);
    CHECK(!ddjvu_format_set_subpixel(NULL, DDJVU_SUBPIXEL_RGB));
    ddjvu_context_t *ctx = ddjvu_context_create("subpixel");
    CHECK(ctx);
    for (int i = 1; i <= 2; i++) {
        ddjvu_document_t *doc = ddjvu_document_create_by_filename_utf8(ctx, argv[i], 0);
        CHECK(doc);
        wait_for(ctx, ddjvu_document_job(doc));
        ddjvu_page_t *page = ddjvu_page_create_by_pageno(doc, 0);
        CHECK(page);
        wait_for(ctx, ddjvu_page_job(page));
        if (i == 1) {
            for (int rot = 0; rot < 4; rot++) {
                check_mask(page, rot, rot%2 ? 9 : 13, rot%2 ? 39 : 27, 0, 0);
                check_mask(page, rot, 7, 11, 1, 1);
                check_mask(page, rot, 21, 14, 1, 0);
                check_mask(page, rot, 13, 19, 0, 1);
            }
        } else {
            check_color(page);
        }
        ddjvu_page_release(page);
        ddjvu_document_release(doc);
    }
    ddjvu_context_release(ctx);
    puts("PASS #16: RGB/BGR stripes, edge weights, rotations, tiles, padding and color fallback");
    return 0;
}

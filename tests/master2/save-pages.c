/* C11 example for issue 38. Save a selection from a bundled document.
   Usage: save-pages input.djvu new.djvu -pages=2-3,5 */
#include <errno.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libdjvu/ddjvuapi.h>

/* The API treats pages as a set and clamps out-of-range numbers. Require
   increasing one-based pages so the output matches the request exactly. */
static int valid_pages(const char *p, int count)
{
    long last = 0;
    int range = 0;
    for (;;) {
        char *end;
        if (*p < '0' || *p > '9') return 0;
        errno = 0;
        long n = strtol(p, &end, 10);
        if (errno || n <= last || n > count) return 0;
        if (!*end) return 1;
        if (*end != ',' && (*end != '-' || range)) return 0;
        last = n;
        range = (*end == '-');
        p = end + 1;
    }
}

static int wait_for(ddjvu_context_t *ctx, ddjvu_job_t *job)
{
    int failed = 0;
    if (!job) return 0;
    do {
        if (!ddjvu_job_done(job)) ddjvu_message_wait(ctx);
        ddjvu_message_t *msg;
        while ((msg = ddjvu_message_peek(ctx))) {
            if (msg->m_any.tag == DDJVU_ERROR) {
                fprintf(stderr, "%s\n", msg->m_error.message);
                failed = 1;
            }
            ddjvu_message_pop(ctx);
        }
    } while (!ddjvu_job_done(job));
    return !failed && !ddjvu_job_error(job);
}

int main(int argc, char **argv)
{
    if (argc != 4 || strncmp(argv[3], "-pages=", 7)) {
        fprintf(stderr, "Usage: %s input.djvu new.djvu -pages=2-3,5\n", argv[0]);
        return 2;
    }
    setlocale(LC_ALL, "");
    ddjvu_context_t *ctx = ddjvu_context_create("save-pages");
    if (!ctx) {
        fputs("Cannot create DjVu context\n", stderr);
        return 1;
    }

    int ok = 0;
    ddjvu_document_t *doc = ddjvu_document_create_by_filename_utf8(ctx, argv[1], 0);
    if (!doc || !wait_for(ctx, ddjvu_document_job(doc))) {
        fputs("Cannot read document\n", stderr);
    } else if (ddjvu_document_get_type(doc) != DDJVU_DOCTYPE_BUNDLED) {
        fputs("Expected a bundled multipage document\n", stderr);
    } else if (!valid_pages(argv[3] + 7, ddjvu_document_get_pagenum(doc))) {
        fputs("Use increasing, in-range page numbers and ranges\n", stderr);
    } else {
        /* C11 exclusive creation also protects the input and its aliases. */
        FILE *out = fopen(argv[2], "wbx");
        if (!out) {
            perror(argv[2]);
        } else {
            const char *options[] = {argv[3]};
            ddjvu_job_t *save = ddjvu_document_save(doc, out, 1, options);
            ok = wait_for(ctx, save);
            if (save) ddjvu_job_release(save);
            if (fclose(out)) ok = 0;
            if (!ok) {
                fputs("Cannot save selection\n", stderr);
                if (remove(argv[2])) perror(argv[2]);
            }
        }
    }
    if (doc) ddjvu_document_release(doc);
    ddjvu_context_release(ctx);
    return ok ? 0 : 1;
}

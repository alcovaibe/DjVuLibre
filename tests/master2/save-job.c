/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Run from document-regression.py in a fresh temporary directory. */
#include <libdjvu/ddjvuapi.h>
#include <stdio.h>

static int complete(ddjvu_context_t *ctx, ddjvu_job_t *job)
{
    if (!job) return 0;
    while (!ddjvu_job_done(job)) {
        ddjvu_message_wait(ctx);
        while (ddjvu_message_peek(ctx)) ddjvu_message_pop(ctx);
    }
    return ddjvu_job_status(job) == DDJVU_JOB_OK;
}

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    ddjvu_context_t *ctx = ddjvu_context_create("save-job");
    if (!ctx) return 1;
    ddjvu_document_t *doc = ddjvu_document_create_by_filename_utf8(ctx, argv[1], 0);
    int ok = doc && complete(ctx, ddjvu_document_job(doc));
    if (ok) {
        FILE *out = fopen("complete.djvu", "wbx");
        ddjvu_job_t *job = out ? ddjvu_document_save(doc, out, 0, NULL) : NULL;
        ok = complete(ctx, job);
        if (job) ddjvu_job_release(job);
        if (out && fclose(out)) ok = 0;
    }
    if (ok) {
        /* Reuse the same document. The second worker must have its own
           selection and resolve shared components for indirect output. */
        const char *options[] = {"-pages=2-3,5", "-bookmarks", argv[2]};
        ddjvu_job_t *job = ddjvu_document_save(doc, NULL, 3, options);
        ok = complete(ctx, job);
        if (job) ddjvu_job_release(job);
    }
    if (doc) ddjvu_document_release(doc);
    ddjvu_context_release(ctx);
    return !ok;
}

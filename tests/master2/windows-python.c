/* CPython extension used to check the installed DjVuLibre C API.
   SPDX-License-Identifier: GPL-2.0-or-later */
#define PY_SSIZE_T_CLEAN
#define Py_LIMITED_API 0x03080000
#include <Python.h>
#include <libdjvu/ddjvuapi.h>

#if DDJVUAPI_VERSION < 24
#error "DjVuLibre API 24 required"
#endif

static int count_pages(const char *path)
{
    ddjvu_context_t *ctx = ddjvu_context_create("python-djvu-check");
    ddjvu_document_t *doc;
    int count = -1;
    if (!ctx)
        return -1;
    doc = ddjvu_document_create_by_filename_utf8(ctx, path, 0);
    if (doc) {
        while (!ddjvu_document_decoding_done(doc)) {
            ddjvu_message_t *msg;
            ddjvu_message_wait(ctx);
            while ((msg = ddjvu_message_peek(ctx))) {
                int failed = (msg->m_any.tag == DDJVU_ERROR);
                ddjvu_message_pop(ctx);
                if (failed)
                    goto cleanup;
            }
        }
        if (!ddjvu_document_decoding_error(doc))
            count = ddjvu_document_get_pagenum(doc);
    }
cleanup:
    if (doc)
        ddjvu_document_release(doc);
    ddjvu_context_release(ctx);
    return count;
}

static PyObject *page_count(PyObject *self, PyObject *args)
{
    const char *path;
    int count;
    (void)self;
    if (!PyArg_ParseTuple(args, "s:page_count", &path))
        return NULL;
    Py_BEGIN_ALLOW_THREADS
    count = count_pages(path);
    Py_END_ALLOW_THREADS
    if (count < 0) {
        PyErr_SetString(PyExc_OSError, "Cannot read DjVu document");
        return NULL;
    }
    return PyLong_FromLong(count);
}

static PyMethodDef methods[] = {
    {"page_count", page_count, METH_VARARGS, "Return the page count of a local DjVu file."},
    {NULL, NULL, 0, NULL}
};

static struct PyModuleDef module = {
    PyModuleDef_HEAD_INIT, "_djvucheck", NULL, 0, methods, NULL, NULL, NULL, NULL
};

PyMODINIT_FUNC PyInit__djvucheck(void)
{
    return PyModule_Create(&module);
}

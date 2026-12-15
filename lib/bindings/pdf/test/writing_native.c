#include "../include/pdf_bridge.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    assert(argc == 2);
    pdfio_file_t *file = pdfioFileCreate(argv[1], "1.7", NULL, NULL, NULL, NULL);
    assert(file);
    pdfio_dict_t *dict = pdfioDictCreate(file);
    pdfio_array_t *array = pdfioArrayCreate(file);
    assert(dict && array);
    assert(xl_pdf_append_array(array, array) == -1);
    assert(xl_pdf_set_dict(dict, "Self", dict) == -1);
    assert(xl_pdf_append_dict(array, dict) == 1);
    assert(xl_pdf_set_array(dict, "Circular", array) == -1);
    assert(pdfioDictGetType(dict, "Circular") == PDFIO_VALTYPE_NONE);
    assert(pdfioArrayGetSize(array) == 1);

    char key[] = "Stable";
    char name[] = "Interned";
    const char *stable_key = xl_pdf_intern(file, key);
    const char *stable_name = xl_pdf_intern(file, name);
    assert(stable_key && stable_name);
    memset(key, 0, sizeof(key));
    memset(name, 0, sizeof(name));
    assert(pdfioDictSetName(dict, stable_key, stable_name));
    assert(!strcmp(pdfioDictGetName(dict, "Stable"), "Interned"));
    pdfio_rect_t rect;
    assert(xl_pdf_set_rect(file, dict, "Box", -10, 3.25, 320, 640));
    assert(pdfioDictGetRect(dict, "Box", &rect));
    assert(rect.x1 == -10 && rect.y1 == 3.25 && rect.x2 == 320 && rect.y2 == 640);

    pdfio_dict_t *root = pdfioDictCreate(file);
    pdfio_dict_t *tail = root;
    assert(root);
    for (unsigned i = 1; i < 32; ++i) {
        pdfio_dict_t *next = pdfioDictCreate(file);
        assert(next && xl_pdf_set_dict(tail, "Child", next) == 1);
        tail = next;
    }
    assert(xl_pdf_valid_dict(root));
    assert(xl_pdf_set_dict(tail, "Child", dict) == 1);
    assert(!xl_pdf_valid_dict(root));
    assert(pdfioDictClear(tail, "Child"));
    assert(xl_pdf_valid_dict(root));

    pdfio_obj_t *first = pdfioFileCreateObj(file, root);
    pdfio_obj_t *second = pdfioFileCreateObj(file, dict);
    assert(first && second);
    assert(pdfioDictSetObj(root, "Forward", second));
    assert(pdfioDictSetObj(dict, "Back", first));
    assert(xl_pdf_valid_object(first) && xl_pdf_valid_object(second));
    assert(pdfioObjClose(first) && pdfioObjClose(second));
    assert(pdfioFileClose(file));
    puts("PDF native write graph, interning and depth boundaries ok");
    return 0;
}

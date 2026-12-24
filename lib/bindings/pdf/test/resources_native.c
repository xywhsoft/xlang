#include "../include/pdf_resource_abi.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>

int main(int argc, char **argv)
{
    assert(argc == 2);
    pdfio_file_t *file = pdfioFileCreate(argv[1], "1.7", NULL, NULL, NULL, NULL);
    assert(file);
    const unsigned char pixels[] = {255, 0, 0, 0, 255, 0};
    size_t original = pdfioFileGetNumObjs(file);
    pdfio_obj_t *image = pdfioFileGetObj(file, 0);
    assert(xl_pdf_image_data(file, pixels, sizeof(pixels), SIZE_MAX, 1, 3, NULL, false, false, &image) == -1);
    assert(!image && pdfioFileGetNumObjs(file) == original);
    assert(xl_pdf_image_data(file, pixels, sizeof(pixels), 2, SIZE_MAX, 3, NULL, false, false, &image) == -1);
    assert(!image && pdfioFileGetNumObjs(file) == original);
    assert(xl_pdf_image_data(file, pixels, 5, 2, 1, 3, NULL, false, false, &image) == -1);
    assert(!image && pdfioFileGetNumObjs(file) == original);
    assert(xl_pdf_image_data(file, pixels, sizeof(pixels), 2, 1, 3, NULL, false, false, &image) == 1);
    assert(image && xl_pdf_image_row_bytes(image) == sizeof(pixels));

    assert(!xl_pdf_color_palette(file, pixels, 4));
    assert(!xl_pdf_color_palette(file, pixels, 771));
    pdfio_array_t *palette = xl_pdf_color_palette(file, pixels, sizeof(pixels));
    assert(palette && pdfioArrayGetNumber(palette, 2) == 1.0);
    // The width of a shared indexed image is in indices, even when its
    // palette contains RGB triples. The last two bits pad the scanline.
    pdfio_obj_t *space = pdfioFileCreateArrayObj(file, palette);
    assert(space && pdfioObjClose(space));
    pdfio_dict_t *indexed = pdfioDictCreate(file);
    assert(indexed && pdfioDictSetNumber(indexed, "Width", 7));
    assert(pdfioDictSetNumber(indexed, "BitsPerComponent", 2));
    assert(pdfioDictSetObj(indexed, "ColorSpace", space));
    pdfio_obj_t *shared = pdfioFileCreateObj(file, indexed);
    assert(shared && xl_pdf_image_row_bytes(shared) == 2);
    assert(pdfioObjClose(shared));

    const double matrix[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    assert(!xl_pdf_color_matrix(file, 3, 2.2, matrix, 8, NULL, 0));
    assert(!xl_pdf_color_matrix(file, 3, 2.2, matrix, 9, matrix, 4));
    assert(xl_pdf_color_matrix(file, 3, 2.2, matrix, 9, NULL, 0));

    pdfio_dict_t *page = pdfioDictCreate(file);
    pdfio_array_t *cycle = pdfioArrayCreate(file);
    assert(page && cycle && pdfioArrayAppendDict(cycle, page));
    assert(xl_pdf_add_color_space(page, "Circular", cycle) == -1);
    assert(pdfioDictGetType(page, "Resources") == PDFIO_VALTYPE_NONE);
    assert(xl_pdf_add_color_space(page, "Indexed", palette) == 1);
    assert(xl_pdf_add_color_space(page, "Indexed", palette) == 0);

    pdfio_dict_t *wide = pdfioDictCreate(file);
    assert(wide && pdfioDictSetNumber(wide, "Width", INT_MAX));
    assert(pdfioDictSetNumber(wide, "BitsPerComponent", 16));
    assert(pdfioDictSetName(wide, "ColorSpace", "DeviceCMYK"));
    pdfio_obj_t *wide_object = pdfioFileCreateObj(file, wide);
    assert(wide_object && xl_pdf_image_row_bytes(wide_object) == (size_t)INT_MAX * 8);
    assert(pdfioObjClose(wide_object));
    assert(pdfioFileClose(file));
    puts("PDF native image size, color geometry and graph boundaries ok");
    return 0;
}

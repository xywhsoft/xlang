/* End-to-end C ABI test. The provider must read model files and actual pixels. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "xrt.h"
#include "../include/rapidocr.h"

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "real OCR line %d: %s (%s)\n", __LINE__, #expr, rapidocr_last_error_native()); \
    goto finish; \
} } while (0)

/* The seventeenth rectangle must be visible. Invalid input must fail before writing. */
static int draw_many(const char *image, const char *target)
{
    char boxes[1250] = "[";
    for (int i = 0; i < 16; ++i)
        strcat(boxes, "{\"box\":[[1,1],[8,1],[8,8],[1,8]]},");
    strcat(boxes, "{\"box\":[[300,45],[380,45],[380,90],[300,90]]}]");
    return rapidocr_vis_image_native(image, boxes, target);
}

static int verify_fields(void *output)
{
    char *items = rapidocr_to_ocr_items_json_native(rapidocr_output_json_native(output));
    const char *boxes = rapidocr_output_boxes_native(output);
    int ok = items && strstr(items, "\"TEST\"") && strstr(items, "\"123\"") &&
        rapidocr_box_count_native(boxes) == 2 &&
        rapidocr_box_x_native(boxes, 1) > rapidocr_box_x_native(boxes, 0) &&
        rapidocr_box_width_native(boxes, 1) > 0 && rapidocr_box_height_native(boxes, 0) > 0;
    xrtFree(items);
    return ok;
}

int main(int argc, char **argv)
{
    int code = 1;
    void *engine = NULL, *first = NULL, *out = NULL;
    if (argc != 9) return 2;
    CHECK(rapidocr_available_native());
    CHECK(!rapidocr_create_native("__missing_config__.json"));
    CHECK(strstr(rapidocr_last_error_native(), "configuration"));
    CHECK(!rapidocr_create_native(argv[7]));
    CHECK(strstr(rapidocr_last_error_native(), "det_model_path"));
    engine = rapidocr_create_native(NULL);
    CHECK(engine && !*rapidocr_last_error_native());
    CHECK(!rapidocr_call_native(engine, "__missing_image__.png", 1, 1, 1, 0));
    CHECK(strstr(rapidocr_last_error_native(), "cannot open OCR image"));
    CHECK(!rapidocr_call_native(engine, argv[1], 0, 0, 0, 0));
    CHECK(!rapidocr_call_native(engine, argv[1], 1, 1, 1, 1));
    CHECK(strstr(rapidocr_last_error_native(), "word boxes"));
    CHECK(!rapidocr_set_option_native(engine, "cls_image_shape", 0, 48));
    CHECK(!rapidocr_set_option_native(engine, "rec_image_shape", 320, 1));
    CHECK(!rapidocr_set_option_native(engine, "det_threshold", NAN, 0));
    CHECK(rapidocr_set_option_native(engine, "det_threshold", 1.1, 0));
    out = rapidocr_call_native(engine, argv[1], 1, 1, 1, 0);
    CHECK(out && !strcmp(rapidocr_output_boxes_native(out), "[]"));
    CHECK(rapidocr_output_release_native(out));
    out = NULL;
    CHECK(rapidocr_set_option_native(engine, "det_threshold", 0.3, 0));
    first = rapidocr_call_native(engine, argv[2], 1, 1, 1, 0);
    CHECK(first && !*rapidocr_last_error_native() && rapidocr_output_ok_native(first));
    CHECK(!strcmp(rapidocr_output_text_native(first), "TEST\n123"));
    CHECK(!strcmp(rapidocr_output_txts_native(first), "[\"TEST\",\"123\"]"));
    CHECK(verify_fields(first));
    CHECK(rapidocr_output_elapse_native(first) > 0);
    CHECK(!strcmp(rapidocr_output_word_results_native(first), "[]"));
    CHECK(!strcmp(rapidocr_output_elapse_list_native(first), "[]"));
    CHECK(rapidocr_output_vis_native(first, argv[5]) && xrtPathExists(argv[5]));
    out = rapidocr_call_native(engine, argv[3], 1, 0, 1, 0);
    CHECK(out && !strcmp(rapidocr_output_text_native(out), "TEST\n456"));
    CHECK(rapidocr_output_release_native(out));
    out = rapidocr_call_native(engine, argv[4], 1, 1, 1, 0);
    CHECK(out && rapidocr_output_ok_native(out));
    CHECK(!strcmp(rapidocr_output_text_native(out), ""));
    CHECK(!strcmp(rapidocr_output_scores_native(out), "[]"));
    CHECK(rapidocr_output_release_native(out));
    out = rapidocr_call_native(engine, argv[1], 0, 0, 1, 0);
    CHECK(out && !strcmp(rapidocr_output_text_native(out), "HELLO123"));
    CHECK(rapidocr_output_release_native(out));
    out = NULL;
    CHECK(rapidocr_release_native(engine));
    engine = NULL;
    CHECK(!strcmp(rapidocr_output_text_native(first), "TEST\n123") && verify_fields(first));
    engine = rapidocr_create_native(argv[6]);
    CHECK(engine);
    out = rapidocr_call_native(engine, argv[1], 1, 0, 0, 0);
    CHECK(out && rapidocr_box_count_native(rapidocr_output_boxes_native(out)) == 2);
    CHECK(!strcmp(rapidocr_output_txts_native(out), "[]"));
    CHECK(rapidocr_output_release_native(out));
    out = rapidocr_call_native(engine, argv[1], 1, 1, 1, 0);
    CHECK(out && !strcmp(rapidocr_output_text_native(out), "HELLO\n123"));
    CHECK(draw_many(argv[4], argv[8]));
    CHECK(!rapidocr_vis_image_native(argv[4], "[{}]", argv[8]));
    code = 0;
finish:
    if (first) rapidocr_output_release_native(first);
    if (out) rapidocr_output_release_native(out);
    if (engine) rapidocr_release_native(engine);
    if (!code) puts("rapidocr real C provider: PASS");
    return code;
}

/* Run from release/win_x64 with RAPIDOCR_XLANG_DLL set to the provider. */
#include <stdio.h>
#include <stdlib.h>
#include "../include/rapidocr.h"
#ifdef __TINYC__
#include "../src/rapidocr_artifact.c"
#include "../src/rapidocr_json.c"
#endif

int main(int argc, char **argv)
{
    const char *image = argc > 1 ? argv[1] : getenv("RAPIDOCR_IMAGE");
    if (!image || !*image) {
        fputs("Provide an image path or set RAPIDOCR_IMAGE\n", stderr);
        return 2;
    }
    void *engine = rapidocr_create_native(argc > 2 ? argv[2] : NULL);
    if (!engine) {
        fprintf(stderr, "%s\n", rapidocr_last_error_native());
        return 1;
    }
    void *result = rapidocr_call_native(engine, image, 1, 1, 1, 0);
    if (!result) {
        fprintf(stderr, "%s\n", rapidocr_last_error_native());
        rapidocr_release_native(engine);
        return 1;
    }
    const char *text = rapidocr_output_text_native(result);
    int ok = text && puts(text) >= 0;
    rapidocr_output_release_native(result);
    rapidocr_release_native(engine);
    return ok ? 0 : 1;
}

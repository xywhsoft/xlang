#include <__xl_runtime/xruntime_decl.h>
#include <string.h>

char *xl_lesson_make_text(void)
{
    static const char message[] = "from C";
    char *text = xrtMalloc(sizeof message);
    if (text != NULL) {
        memcpy(text, message, sizeof message);
    }
    return text;
}

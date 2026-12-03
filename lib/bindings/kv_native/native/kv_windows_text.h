#ifndef XLANG_KV_WINDOWS_TEXT_H
#define XLANG_KV_WINDOWS_TEXT_H

#ifdef _WIN32
#include <stdlib.h>
#include <windows.h>

static UINT file_code_page(void)
{
    return AreFileApisANSI() ? GetACP() : GetOEMCP();
}

static char *convert_text(const char *text, UINT input_code_page, UINT output_code_page)
{
    int wide_length = MultiByteToWideChar(input_code_page, MB_ERR_INVALID_CHARS, text, -1, NULL, 0);
    if (!wide_length) return NULL;
    WCHAR *wide = (WCHAR *)malloc((size_t)wide_length * sizeof(*wide));
    if (!wide) return NULL;
    char *result = NULL;
    if (MultiByteToWideChar(input_code_page, MB_ERR_INVALID_CHARS, text, -1, wide, wide_length)) {
        BOOL substituted = FALSE;
        BOOL *used_default = output_code_page == CP_UTF8 ? NULL : &substituted;
        DWORD flags = output_code_page == CP_UTF8 ? WC_ERR_INVALID_CHARS : WC_NO_BEST_FIT_CHARS;
        int result_length = WideCharToMultiByte(output_code_page, flags, wide, -1, NULL, 0, NULL, used_default);
        if (result_length && !substituted) {
            result = (char *)malloc((size_t)result_length);
            if (result && (!WideCharToMultiByte(output_code_page, flags, wide, -1, result, result_length,
                                                 NULL, used_default) || substituted)) {
                free(result);
                result = NULL;
            }
        }
    }
    free(wide);
    return result;
}
#endif

#endif

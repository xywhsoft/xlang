#ifndef XBOT_OCR_CHARSET_H
#define XBOT_OCR_CHARSET_H
#include <stddef.h>
#include <stdint.h>
typedef struct XbotOcrCharset XbotOcrCharset;
/* Borrow input only for this call; the returned object owns copies. */
XbotOcrCharset *xbot_ocr_charset_create(const void *utf8,size_t size,size_t classes);
void xbot_ocr_charset_close(XbotOcrCharset *charset);
/* Input indices are nonblank model class indices. Output UTF-8 bytes are
 * NUL terminated. -2 reports bytes required including NUL, without writing. */
int xbot_ocr_charset_text(const XbotOcrCharset *charset,const uint32_t *indices,size_t count,
                          char *output,size_t capacity,size_t *required);
#endif

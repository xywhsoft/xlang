#ifndef XLANG_XHTTP_FORM_H
#define XLANG_XHTTP_FORM_H

#include "xlang_xhttp.h"
#include <__xl_runtime/xl6_foreign_view.h>

typedef struct XL6XhttpFormIndex XL6XhttpFormIndex;
typedef struct XL6XhttpFormRange {
    size_t NameOffset, NameBytes;
    size_t ValueOffset, ValueBytes;
} XL6XhttpFormRange;

extern const XL6_ForeignViewDescriptorV1 xl6XhttpFormIndexPolicy;
int xl6XhttpCreateFormIndex(size_t capacity, XL6XhttpFormIndex** output);
void xl6XhttpFreeFormIndex(XL6XhttpFormIndex* index);
size_t xl6XhttpFormIndexCount(const XL6XhttpFormIndex* index);
int xl6XhttpFormIndexAt(const XL6XhttpFormIndex* index, size_t position, XL6XhttpFormRange* range);
int xl6XhttpFormParseInPlace(XL6XhttpFormIndex* index, void* input, size_t size,
    const xformlimits* limits, size_t* count);

static inline int xl6XhttpFormMeasureBuffer(void* data, size_t size, const xformlimits* limits, size_t* count)
{
    return xrtFormParse(data, size, NULL, 0, count, limits);
}

typedef struct XL6XhttpFormFields XL6XhttpFormFields;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpFormFieldsPolicy;

void xl6XhttpFreeFormFields(XL6XhttpFormFields* fields);
int xl6XhttpParseForm(xstrview text, const xformlimits* limits, XL6XhttpFormFields** output);
size_t xl6XhttpFormFieldCount(const XL6XhttpFormFields* fields);
int xl6XhttpFormFieldAt(const XL6XhttpFormFields* fields, size_t index,
    int* state, xbytesview* name, xbytesview* value);
int xl6XhttpFormFind(xstrview text, xbytesview name, size_t start,
    void* output, size_t capacity, int* state, size_t* next, size_t* length);

int xl6XhttpFormEncodeNew(const void* data, size_t size, char** result, size_t* length);
int xl6XhttpFormEncodeText(xstrview text, char** result, size_t* length);
int xl6XhttpFormDecodeNew(xstrview text, unsigned char** result, size_t* length);
void* xl6XhttpFormDecodeBuffer(xstrview text);
int xl6XhttpFormBuild(const xformfield* fields, size_t count, char** result, size_t* length);

static inline int xl6XhttpFormMeasure(xstrview text, const xformlimits* limits, size_t* count)
{
    /* Upstream does not write Data while the field array is null. */
    return xrtFormParse((void*)text.Data, text.Size, NULL, 0, count, limits);
}

static inline int xl6XhttpFormFindMeasure(xstrview text, xbytesview name, size_t start,
    int* state, size_t* next, size_t* length)
{
    return xl6XhttpFormFind(text, name, start, NULL, 0, state, next, length);
}

static inline int xl6XhttpFormEncode(const void* data, size_t size,
    char* output, size_t capacity, size_t* length)
{
    return xrtFormEncode(data, size, output, capacity, length);
}

static inline int xl6XhttpFormDecode(xstrview text, void* output, size_t capacity, size_t* length)
{
    return xrtFormDecode(text, output, capacity, length);
}

static inline int xl6XhttpFormWrite(const xformfield* fields, size_t count,
    void* output, size_t capacity, size_t* length)
{
    return xrtFormWrite(fields, count, output, capacity, length);
}

#endif

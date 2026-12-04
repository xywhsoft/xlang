#include "xlang_xhttp_form.h"
#include <string.h>

struct XL6XhttpFormFields {
    size_t count;
    xformfield fields[];
};

void xl6XhttpFreeFormFields(XL6XhttpFormFields* fields)
{
    xrtFree(fields);
}

static bool destroyFormFields(void* raw)
{
    xl6XhttpFreeFormFields(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpFormFieldsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.form_fields",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyFormFields,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

int xl6XhttpParseForm(xstrview text, const xformlimits* limits, XL6XhttpFormFields** output)
{
    *output = NULL;
    size_t count;
    if (!xl6XhttpFormMeasure(text, limits, &count)) return -1;
    if (text.Size > SIZE_MAX - sizeof(XL6XhttpFormFields) ||
        count > (SIZE_MAX - sizeof(XL6XhttpFormFields) - text.Size) / sizeof(xformfield)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6XhttpFormFields* owner = xrtMalloc(sizeof(*owner) + count * sizeof(xformfield) + text.Size);
    if (owner == NULL) return -1;
    char* input = (char*)(owner->fields + count);
    if (text.Size != 0) memcpy(input, text.Data, text.Size);
    if (!xrtFormParse(input, text.Size, owner->fields, count, &owner->count, limits)) {
        xl6XhttpFreeFormFields(owner);
        return -1;
    }
    *output = owner;
    return 0;
}

size_t xl6XhttpFormFieldCount(const XL6XhttpFormFields* fields)
{
    return fields->count;
}

static xbytesview present(xbytesview view)
{
    return view.Data != NULL ? view : (xbytesview){(const uint8*)"", 0};
}

int xl6XhttpFormFieldAt(const XL6XhttpFormFields* fields, size_t index,
    int* state, xbytesview* name, xbytesview* value)
{
    bool found = index < fields->count;
    *state = found ? XFORM_FIND_FOUND : XFORM_FIND_END;
    *name = found ? present(fields->fields[index].Name) : (xbytesview){0};
    *value = found ? present(fields->fields[index].Value) : (xbytesview){0};
    return 0;
}

int xl6XhttpFormFind(xstrview text, xbytesview name, size_t start,
    void* output, size_t capacity, int* state, size_t* next, size_t* length)
{
    *next = start;
    *state = xrtFormFind(text, name, next, output, capacity, length);
    return *state == XFORM_FIND_ERROR ? -1 : 0;
}

int xl6XhttpFormEncodeNew(const void* data, size_t size, char** result, size_t* length)
{
    *result = xrtFormEncodeNew(data, size, length);
    return *result != NULL ? 0 : -1;
}

int xl6XhttpFormEncodeText(xstrview text, char** result, size_t* length)
{
    return xl6XhttpFormEncodeNew(text.Data, text.Size, result, length);
}

int xl6XhttpFormDecodeNew(xstrview text, unsigned char** result, size_t* length)
{
    *result = xrtFormDecodeNew(text, length);
    return *result != NULL ? 0 : -1;
}

void* xl6XhttpFormDecodeBuffer(xstrview text)
{
    size_t length;
    bytes decoded = xrtFormDecodeNew(text, &length);
    if (decoded == NULL) return NULL;
    xbuffer* buffer = xrtBufferCreateTake(&decoded, length, length + 1);
    xrtFree(decoded);
    return buffer;
}

int xl6XhttpFormBuild(const xformfield* fields, size_t count, char** result, size_t* length)
{
    *result = xrtFormBuild(fields, count, length);
    return *result != NULL ? 0 : -1;
}

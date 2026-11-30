#include "src/runtime/xl6_scalar_type_abi.h"
#include <stdlib.h>

xcurrency xl6CurrencyParseV1(xstrview text)
{
    xcurrency result = 0;
    if (!xrtCurrencyParse(text, &result) && xrtErrorKind(xrtGetError()) == XERR_PROTOCOL)
        xrtSetErrorInfo(XERR_VALUE, "xrt.number", XNUMBER_ERROR_FORMAT,
            "expected a decimal amount with at most four fractional digits");
    return result;
}

xcurrency xl6CurrencyFromIntV1(int64 value)
{
    xcurrency result = 0;
    (void)xrtCurrencyFromInt(value, &result);
    return result;
}

static bool roundingMode(int64 mode)
{
    if (mode >= XCURRENCY_ROUND_TOWARD_ZERO && mode <= XCURRENCY_ROUND_HALF_AWAY_FROM_ZERO) return true;
    xrtSetErrorKind(XERR_ARGUMENT);
    return false;
}

int64 xl6CurrencyToIntV1(xcurrency value, int64 mode)
{
    int64 result = 0;
    if (roundingMode(mode)) (void)xrtCurrencyToInt(value, (xcurrencyround)mode, &result);
    return result;
}

xcurrency xl6CurrencyMulRatioV1(xcurrency value, int64 numerator, int64 denominator, int64 mode)
{
    xcurrency result = 0;
    if (roundingMode(mode)) (void)xrtCurrencyMulRatio(value, numerator, denominator, (xcurrencyround)mode, &result);
    return result;
}

xcurrency xl6CurrencyRoundV1(xcurrency value, int64 digits, int64 mode)
{
    xcurrency result = 0;
    if (digits < 0 || digits > 4) xrtSetErrorKind(XERR_ARGUMENT);
    else if (roundingMode(mode)) (void)xrtCurrencyRound(value, (uint32)digits, (xcurrencyround)mode, &result);
    return result;
}

xcurrency xl6CurrencyAbsV1(xcurrency value)
{
    xcurrency result = 0;
    (void)xrtCurrencyAbs(value, &result);
    return result;
}

xstrview xl6CurrencyTextV1(xcurrency value)
{
    char text[XRT_CURRENCY_TEXT_CAPACITY];
    size_t size;
    if (!xrtCurrencyWrite(value, text, sizeof(text), &size)) return (xstrview){0};
    char* copy = xrtStrDupN(text, size);
    return (xstrview){copy, copy ? size : 0};
}

static int compare(const void* a, const void* b, const xrttype* type)
{
    (void)type;
    return xrtCurrencyCompare(*(const xcurrency*)a, *(const xcurrency*)b);
}

static uint64 hash(const void* value, const xrttype* type)
{
    (void)type;
    uint64 result;
    if (!xrtTypeHashValue(xrtTypeInt64(), value, &result)) abort();
    return result;
}

const xrttype* xl6CurrencyTypeV1(void)
{
    static const xrttypeops ops = {.Compare=compare, .Hash=hash};
    static const xrttype type = {
        .Id=XL6_CURRENCY_ID, .Kind=XRT_TYPE_RECORD,
        .Flags=XRT_TYPE_FLAG_TRIVIAL_COPY|XRT_TYPE_FLAG_TRIVIAL_DROP|
            XRT_TYPE_FLAG_COPYABLE|XRT_TYPE_FLAG_FINAL|XRT_TYPE_FLAG_RELOCATABLE,
        .Name=XRT_STR_INIT("currency"), .AbiName=XRT_STR_INIT(XL6_CURRENCY_ABI),
        .Size=sizeof(xcurrency), .Align=_Alignof(xcurrency), .InstanceAlign=1, .Ops=&ops
    };
    return &type;
}

static bool toTyped(const xvalue* value, const xrttype* type, ptr result, ptr context)
{
    (void)context;
    if (type != xl6CurrencyTypeV1()) { xrtSetErrorKind(XERR_TYPE); return false; }
    return xrtValueGetCurrency(value, result);
}

static xvalue* fromTyped(const xrttype* type, const void* value, ptr context)
{
    (void)context;
    if (type != xl6CurrencyTypeV1()) { xrtSetErrorKind(XERR_TYPE); return NULL; }
    if (!value) { xrtSetErrorKind(XERR_ARGUMENT); return NULL; }
    return xrtValueCurrency(*(const xcurrency*)value);
}

const xvalueconverter* xl6CurrencyConverterV1(void)
{
    static const xvalueconverter converter = {.ToTyped=toTyped, .FromTyped=fromTyped};
    return &converter;
}

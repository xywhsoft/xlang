/* Link/dispatch proof for the additive producer revision. No sockets, DNS,
 * certificates or TLS handshakes: only local scalar/error API calls. */
#define XRT_MODULE_ALL
#define XRUNTIME_MODULE_ALL
#include <xrt_decl.h>
#include <xruntime_decl.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned notices;
static void notified(const xerror* error,ptr context)
{(void)error;(void)context;++notices;}

static void check_wide_numbers(void)
{
    static const char number[] = "18446744073709551616";
    static const char amount[] = "12345678901234567890.1234";
    xint128 wide, restored;
    xlongcurrency money, copy;
    char text[64];
    size_t size = 0;

    assert(xrtInt128Parse((xstrview){number, sizeof(number)-1}, 10, 0, &wide));
    xvalue* boxed = xrtValueInt128(&wide);
    assert(boxed && xrtValueGetInt128(boxed, &restored));
    xrtValueRelease(boxed);
    assert(xrtInt128Write(&restored, 10, text, sizeof(text), &size, 0));
    assert(size == sizeof(number)-1 && !memcmp(text, number, size));
    /* Exercise full-width division in standalone links without libgcc. */
    xuint128 dividend = { 7, 3 }, divisor = { 1, 1 }, quotient, remainder;
    assert(xrtUInt128DivRem(&dividend, &divisor, &quotient, &remainder) == XINT128_OK);
    assert(quotient.High == 0 && quotient.Low == 3);
    assert(remainder.High == 0 && remainder.Low == 4);

    assert(xrtLongCurrencyParse((xstrview){amount, sizeof(amount)-1}, &money));
    boxed = xrtValueLongCurrency(&money);
    assert(boxed && xrtValueGetLongCurrency(boxed, &copy));
    xrtValueRelease(boxed);
    assert(xrtLongCurrencyCompare(&money, &copy) == 0);
    assert(xrtTypeInt128() && xrtTypeUInt128() && xrtTypeCurrency() && xrtTypeLongCurrency());
    assert(xrtTypeInt128() != xrtTypeUInt128() && xrtTypeCurrency() != xrtTypeLongCurrency());
}

int main(void)
{
    assert(strcmp(xrtVersion(), XRT_VERSION_TEXT) == 0);
    check_wide_numbers();
    size_t (*trim)(void) = xrtHeapTrim;
    unsigned char *live = xrtMalloc(64);
    assert(live);
    memset(live, 0x5a, 64);
    (void)trim();
    assert(live[0] == 0x5a && live[63] == 0x5a);
    xrtFree(live);
    (void)trim();
    assert(trim() == 0);
    assert(xrtMathFract(-1.0e-30) < 1.0);
    xrtSetErrorHandler(notified,NULL);
    xrtSetErrorInfo(XERR_STATE,"snapshot",1,"owned current error");
    const xerror* current=xrtGetError();assert(current && notices==1);
    xerror* previous=NULL;
    assert(xrtTrySwapErrorTake(NULL,&previous) && previous==current && !xrtGetError());
    assert(notices==1);
    xerror* empty=(xerror*)(uintptr_t)1;
    assert(xrtTrySwapErrorTake(previous,&empty) && !empty && xrtGetError()==current);
    xnetaddr address;memset(&address,0xa5,sizeof(address));
    assert(xrtNetAddrTryParse(&address,(xstrview){"::1",3},123));
    assert(address.Family==XNET_FAMILY_IPV6 && address.Port==123 && address.Address[15]==1);
    xnetaddr saved=address;
    assert(!xrtNetAddrTryParse(&address,(xstrview){"word",4},123));
    assert(!memcmp(&address,&saved,sizeof(address)) && xrtGetError()==current && notices==1);
    assert(xrtTrySwapErrorTake(NULL,&previous) && previous==current);
    xrtErrorFree(previous);
    // Presence and checked invalid-argument behavior; no protocol operation.
    assert(xrtTlsClientResumeCapacity(NULL)==0 && xrtGetError());
    xrtSetErrorHandler(NULL,NULL);xrtClearError();
    puts("XRT_SNAPSHOT_ADDITIONS_OK");
    return 0;
}

#include "xrt_decl.h"
#include <assert.h>

xcurrency currency_echo(xcurrency amount)
{
    assert(amount == -123456);
    return amount;
}

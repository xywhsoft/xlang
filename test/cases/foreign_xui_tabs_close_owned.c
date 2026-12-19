#include "foreign_xui_tabs_close_owned.h"
#include "xrt_decl.h"

#undef NDEBUG
#include <assert.h>

static int rawCloseCount;

int fixtureTabsCpuResources(xui_context* output)
{
    const xui_context_desc_t desc={.iSize=sizeof(desc),.iSystemFontPolicy=XUI_SYSTEM_FONT_DISABLED};
    return xuiCreateEx(&desc,output);
}

static void countRawClose(xui_widget tabs, int index, void* user)
{
    assert(tabs && index == 0);
    ++*(int*)user;
}

int fixtureTabsInstallRawClose(xui_widget tabs)
{
    return xuiTabsSetClose(tabs, countRawClose, 1, &rawCloseCount);
}

int fixtureTabsRawCloseCount(void)
{
    return rawCloseCount;
}

void fixtureTabsArmOom(uint64_t prefix)
{
    assert(xrtMemDebugEnabled() || xrtMemDebugEnable(true));
    assert(xrtMemDebugFailAfter(prefix));
}

bool fixtureTabsClearOom(void)
{
    bool triggered = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    return triggered;
}

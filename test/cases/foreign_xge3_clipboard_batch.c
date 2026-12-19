#include "test/cases/foreign_xge3_clipboard_batch.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "tests/xui/xui_test_recorder.h"
static xui_test_recorder_t recording;
static int publish_calls;
static int reject_publish;
static const void* expected_data;

static int publish(xui_test_hooks hooks, const xui_clipboard_item_t* items, int count,
    const xn_transfer_services_v1* services)
{
    assert(hooks && items && (count == 1 || count == 2));
    assert(services && services->iSize == sizeof(*services));
    assert(services->iAbiTag == XN_TRANSFER_SERVICES_V1_TAG && services->pOwnershipDomain);
    assert(services->wrapDataObject && services->wrapDropSource && services->wrapDropTarget);
    assert(services->pCodeCapability || (services->iFlags & XN_TRANSFER_PROCESS_RESIDENT));
    assert(!strcmp(items[0].sFormat, "application/x-xlang-batch-test"));
    assert(items[0].iDataSize == 4 && items[0].pData == expected_data);
    assert(!memcmp(items[0].pData, "A\0B\xff", 4));
    if (count == 2) {
        assert(!strcmp(items[1].sFormat, "application/x-xlang-batch-empty"));
        assert(items[1].iDataSize == 0);
    }
    ++publish_calls;
    return reject_publish ? XUI_ERROR_UNSUPPORTED : XUI_OK;
}

int clipboardBatchResources(xui_context* out)
{
    xuiTestRecorderInit(&recording);
    recording.hooks.clipboardSetItemsWithTransfer = publish;
    xui_context_desc_t desc={.iSize=sizeof(desc),.iSystemFontPolicy=XUI_SYSTEM_FONT_DISABLED};
    return xuiTestCreate(&recording.hooks,&desc,out);
}

void clipboardBatchRemember(const void* payload, size_t size)
{
    assert(size == 4);
    expected_data = payload;
}

int clipboardBatchCalls(void) { return publish_calls; }
int clipboardBatchClosed(void) { return recording.hooks.group==NULL; }
void clipboardBatchReject(int enabled) { reject_publish = enabled; }
void clipboardBatchFailAfter(int allowance) { assert(xrtMemDebugFailAfter(allowance)); }

int clipboardBatchIsolatedDisplay(void)
{
#if defined(_WIN32)
    return 0;
#else
    const char* enabled = getenv("XLANG_TEST_PRIVATE_CLIPBOARD");
    return enabled && !strcmp(enabled, "1");
#endif
}

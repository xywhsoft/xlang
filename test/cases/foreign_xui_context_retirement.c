#include "foreign_xui_context_retirement.h"

static struct {
    xui_lifetime_link_t terminal;
    size_t ownerRefs;
    int state;
} fixture;

static bool ownerCount(const void* owner, size_t* output)
{
    if (owner != &fixture) return false;
    *output = fixture.ownerRefs;
    return true;
}

static bool ownerTrace(const void* owner, xrtownershipvisitor visit, void* user)
{
    (void)visit;
    (void)user;
    return owner == &fixture;
}

static bool ownerHold(const void* owner)
{
    if (owner != &fixture) return false;
    ++fixture.ownerRefs;
    return true;
}

static bool ownerDrop(const void* owner)
{
    if (owner != &fixture || fixture.state || fixture.ownerRefs != 1) return false;
    --fixture.ownerRefs;
    fixture.state = 1;
    return true;
}

static void onError(xui_context context, const xui_error_info_t* error, void* owner)
{
    (void)context;
    (void)error;
    (void)owner;
}

static void onRetired(void* owner)
{
    if (owner == &fixture && fixture.state == 1)
        fixture.state = 2;
    else
        fixture.state = -1;
}

int fixtureInstallLateContextOutput(xui_context context)
{
    static const xrtownershipops ops = {ownerCount, ownerTrace};
    const xui_callback_owner_t owner = {{&fixture, &ops}, ownerHold, ownerDrop};
    int status = xuiContextRetirementWatch(context, &fixture.terminal, onRetired, &fixture);
    if (status == XUI_OK) status = xuiSetErrorCallbackOwned(context, onError, &fixture, &owner);
    if (status != XUI_OK) {
        xuiLifetimeUnwatch(&fixture.terminal);
    }
    return status;
}

int fixtureLateContextState(void)
{
    return fixture.state;
}

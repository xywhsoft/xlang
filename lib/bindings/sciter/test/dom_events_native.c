#include "sciter_dom_abi.h"
#include "sciter_events_abi.h"

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    unsigned retained;
    unsigned released;
    unsigned denied;
    unsigned attached;
    unsigned detached;
    unsigned events;
    bool reject;
} Counter;

static bool hold(const void *context)
{
    Counter *counter = (Counter *)context;
    if (counter->reject) {
        ++counter->denied;
        return false;
    }
    ++counter->retained;
    return true;
}

static bool drop(const void *context)
{
    Counter *counter = (Counter *)context;
    ++counter->released;
    return true;
}

static int observe(const xl_sciter_event_view *view, void *context)
{
    Counter *counter = context;
    unsigned group = xl_sciter_event_group(view);
    if (group == 0) {
        unsigned command = 0;
        assert(xl_sciter_event_initialization(view, &command) == 0);
        if (command == 1) ++counter->attached;
        else ++counter->detached;
    } else if (group == 0x100) {
        ++counter->events;
    }
    return 0;
}

static int retain_match(const xl_sciter_element_view *view, void *context)
{
    assert(xl_sciter_dom_view_retain(view, context) == 0);
    return 1;
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    assert(strcmp(argv[2], "0") == 0 || strcmp(argv[2], "1") == 0);
    void *window = xl_sciter_open(argv[1], strcmp(argv[2], "1") == 0, 120, 100);
    assert(window && xl_sciter_html(window, "<body><div id='event'>Event fixture</div></body>"));
    void *root = NULL;
    assert(xl_sciter_dom_root(window, &root) == 0 && root);
    void *element = NULL;
    assert(xl_sciter_dom_select_w(root, "#event", sizeof("#event") - 1, retain_match, &element) == 0 && element);
    xl_sciter_dom_close(root);

    Counter counter = {.reject = true};
    const xl_sciter_functor_owner owner = {{NULL, NULL}, hold, drop};
    void *subscription = NULL;
    assert(xl_sciter_event_prepare_element(element, &subscription) == 0 && subscription);
    assert(xl_sciter_event_element_subscribe(element, 0x100, observe, &counter, &owner,
                                            subscription) == XL_SCITER_NO_MEMORY);
    assert(counter.denied == 1 && counter.attached == 0 && !xl_sciter_event_active(subscription));

    counter.reject = false;
    assert(xl_sciter_event_element_subscribe(element, 0x100, observe, &counter, &owner, subscription) == 0);
    assert(xl_sciter_event_active(subscription) && counter.attached == 1);

    int handled = 0;
    counter.reject = true;
    assert(xl_sciter_event_send(element, 0x117, element, 0, &handled) == 0 && !handled);
    assert(counter.denied == 3 && counter.events == 0 && xl_sciter_event_active(subscription));

    counter.reject = false;
    assert(xl_sciter_event_send(element, 0x117, element, 0, &handled) == 0 && !handled);
    assert(counter.events == 2);
    assert(xl_sciter_event_close(subscription) == 0 && !xl_sciter_event_active(subscription));
    assert(counter.detached == 1 && counter.retained == counter.released);
    xl_sciter_event_release(subscription);
    xl_sciter_dom_close(element);
    xl_sciter_close(window);
    puts("Sciter event owner rollback and recovery ok");
    return 0;
}

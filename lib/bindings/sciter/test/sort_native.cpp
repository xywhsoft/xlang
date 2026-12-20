#ifdef XL_SCITER_TEST_STANDARD
#include "../native/sciter_standard.cpp"
#else
#include "../native/sciter_legacy.cpp"
#endif

#include <cassert>
#include <cstdio>

thread_local size_t sciter_active_callbacks = 0;

namespace {
Window *owner;
DomHandle *host;
int left_child, right_child, sorts, comparisons, holds, releases;
bool reject_second;
HELEMENT left_element() { return reinterpret_cast<HELEMENT>(&left_child); }
HELEMENT right_element() { return reinterpret_cast<HELEMENT>(&right_child); }

SCDOM_RESULT SCAPI count_elements(HELEMENT, UINT *count)
{
    *count = 4;
    return SCDOM_OK;
}

SCDOM_RESULT SCAPI hold(HELEMENT element)
{
    if (reject_second && element == right_element()) return SCDOM_INVALID_HANDLE;
    ++holds;
    return SCDOM_OK;
}

SCDOM_RESULT SCAPI release(HELEMENT)
{
    ++releases;
    return SCDOM_OK;
}

int compare(const xl_sciter_element_view *left, const xl_sciter_element_view *right, void *user)
{
    assert(left->window == owner && right->window == owner && user == owner);
    assert(left->element == left_element() && right->element == right_element());
    assert(holds - releases == 2 && owner->sorting);
    assert(dom_sort(host, 0, 2, compare, nullptr) == XL_SCITER_BUSY);
    ++comparisons;
    return -24;
}

SCDOM_RESULT SCAPI sort_elements(HELEMENT, UINT first, UINT past_last, ELEMENT_COMPARATOR *cmp, LPVOID user)
{
    ++sorts;
    assert(first == 1 && past_last == 3);
    assert(cmp(left_element(), right_element(), user) == (reject_second ? 0 : -1));
    if (reject_second) {
        int initial = holds;
        assert(cmp(right_element(), left_element(), user) == 0 && holds == initial);
        return SCDOM_OK;
    }
    return SCDOM_OPERATION_FAILED;
}
}

int main()
{
    ISciterAPI api{};
    Window window{};
    owner = &window;
    window.api = &api;
    window.handle = reinterpret_cast<HWINDOW>(owner);
    host = new DomHandle(owner, owner, true);
    assert(dom_sort(host, 1, 3, compare, owner) == XL_SCITER_UNSUPPORTED);
    assert(dom_swap(host, host) == XL_SCITER_UNSUPPORTED);
    api.SciterGetChildrenCount = count_elements;
    api.SciterSortElements = sort_elements;
    api.Sciter_UseElement = hold;
    api.Sciter_UnuseElement = release;
    assert(dom_sort(host, 1, 3, nullptr, owner) == SCDOM_INVALID_PARAMETER);
    assert(dom_sort(host, 1, ~0u, compare, owner) == SCDOM_INVALID_PARAMETER);
    assert(dom_sort(host, 3, 1, compare, owner) == SCDOM_INVALID_PARAMETER);
    assert(!dom_sort(host, 0, 1, compare, owner) && !sorts);
    reject_second = true;
    assert(dom_sort(host, 1, 3, compare, owner) == SCDOM_INVALID_HANDLE);
    assert(!comparisons && holds == 1 && releases == 1 && !window.sorting);
    reject_second = false;
    assert(dom_sort(host, 1, 3, compare, owner) == SCDOM_OPERATION_FAILED);
    assert(sorts == 2 && comparisons == 1 && holds == 3 && releases == 3);
    assert(!window.sorting && !window.dom_calls && !window.active_calls);
    dom_close(host);
    assert(!window.dom_handles && releases == 4);
    std::puts("Sciter sort lifetime ok");
}

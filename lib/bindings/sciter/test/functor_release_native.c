#include "sciter_functor_abi.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    unsigned holds;
    unsigned drops;
    unsigned calls;
    bool reject;
} Counter;

static bool hold(const void *handle)
{
    Counter *state = (Counter *)handle;
    ++state->holds;
    return !state->reject;
}

static bool drop(const void *handle)
{
    Counter *state = (Counter *)handle;
    ++state->drops;
    return true;
}

static int call(xl_sciter_functor_call *request, void *user)
{
    Counter *state = user;
    ++state->calls;
    return xl_sciter_functor_set_int(request, 42, 3, 0);
}

static void release(void *user)
{
    Counter *state = user;
    ++state->calls;
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    assert(strcmp(argv[2], "0") == 0 || strcmp(argv[2], "1") == 0);
    void *window = xl_sciter_open(argv[1], strcmp(argv[2], "1") == 0, 120, 100);
    assert(window);
    void *value = NULL;
    assert(xl_sciter_new_value(window, &value) == 0 && value);

    xl_sciter_functor_owner owner = {{NULL, NULL}, hold, drop};
    Counter first = {0}, first_release = {0}, replacement = {0};
    Counter denied = {.reject = true};
    assert(xl_sciter_value_set_functor_with_release(value, call, &first, &owner,
                                                   release, &first_release, &owner) == 0);
    assert(first.holds == 1 && first_release.holds == 1);
    assert(xl_sciter_value_set_functor_with_release(value, call, &replacement, &owner,
                                                   release, &denied, &owner) == XL_SCITER_NO_MEMORY);
    assert(replacement.holds == 1 && replacement.drops == 1 && replacement.calls == 0);
    assert(denied.holds == 1 && denied.drops == 0 && denied.calls == 0);
    assert(first_release.calls == 0);

    void *result = NULL;
    assert(xl_sciter_value_invoke(value, NULL, NULL, NULL, 0, 0, &result) == 0 && result);
    int integer = 0;
    assert(xl_sciter_value_int(result, &integer) == 0 && integer == 42);
    assert(first.holds == 2 && first.drops == 1 && first.calls == 1);
    xl_sciter_value_close(result);
    xl_sciter_value_close(value);
    assert(first.drops == 2 && first_release.drops == 1 && first_release.calls == 1);
    xl_sciter_close(window);
    puts("Sciter failed release retention preserves the previous callback");
    return 0;
}

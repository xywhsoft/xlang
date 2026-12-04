#define XRT_MODULE_FILE_ROOT
#include "xrt.h"
#include <stdio.h>

#define CHECK(condition) do { if (!(condition)) { \
    const xerror* e = xrtGetError(); \
    fprintf(stderr, "Root probe line %d: %s: %s\n", __LINE__, #condition, e ? xrtErrorMessage(e) : ""); \
    return 1; \
} } while (0)

int main(void) {
    xfileoptions options;
    xroot root = xrtRootOpen(".");
    CHECK(root != NULL);
    CHECK(xrtRootDirCreate(root, "root-probe", 0700));
    xroot child = xrtRootOpenIn(root, "root-probe");
    CHECK(child != NULL);
    xrtFileOptionsInit(&options);
    options.Flags = XFILE_CREATE | XFILE_WRITE | XFILE_EXCLUSIVE;
    xfile pending = xrtRootFileOpen(child, "pending", &options);
    CHECK(pending != NULL && xrtClose(pending));
    xfile target = xrtRootFileOpen(child, "target", &options);
    CHECK(target != NULL && xrtClose(target));
    CHECK(!xrtRootFileRename(child, "pending", "target", false));
    const xerror* e = xrtGetError();
    CHECK(e != NULL && xrtErrorKind(e) == XERR_EXISTS);
    xrtClearError();
    CHECK(xrtRootFileRename(child, "pending", "target", true));
    CHECK(xrtRootRemove(child, "target"));
    CHECK(xrtRootClose(child));
    CHECK(xrtRootRemove(root, "root-probe"));
    CHECK(xrtRootClose(root));
    puts("XRT rooted create / no-replace / replace / cleanup: PASS");
    return 0;
}

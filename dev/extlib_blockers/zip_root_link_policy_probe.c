#define XRT_MODULE_FILE_ROOT
#include "xrt.h"
#include <stdio.h>

/* 仅在独占空目录中运行；链接及目标都留在该根目录内。 */
int main(void)
{
    xroot root = xrtRootOpen(".");
    xroot child = NULL;
    bool made_dir = false, made_link = false, ok = false;
    if (root != NULL && (made_dir = xrtRootDirCreate(root, "plain", 0700))) {
        made_link = xrtRootLinkCreate(root, "plain", "alias", true);
        if (made_link) {
            child = xrtRootOpenIn(root, "alias");
            ok = child != NULL;
        }
    }
    if (!ok) {
        const xerror* error = xrtGetError();
        fprintf(stderr, "root policy probe: %s\n", error ? xrtErrorMessage(error) : "no error");
    }
    if (child != NULL && !xrtRootClose(child)) ok = false;
    if (made_link && !xrtRootRemove(root, "alias")) ok = false;
    if (made_dir && !xrtRootRemove(root, "plain")) ok = false;
    if (root != NULL && !xrtRootClose(root)) ok = false;
    if (!ok) return 1;
    puts("XRT public root traversal accepts a directory link within the same root");
    return 0;
}

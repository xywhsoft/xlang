#include "xlang_xmail_tree.h"

/* XRT copies the source into tree storage and owns every descendant. */
int xl6MailTreeParse(xbytesview source, const xmailtreelimits* limits, xmailtree** output)
{
    *output = NULL;
    xmailtree parsed;
    if (!xrtMailTreeParse(xl6MailAsText(source), limits, &parsed)) return -1;
    xmailtree* tree = xrtMalloc(sizeof(*tree));
    if (!tree) {
        xerror* failure = xrtTakeError();
        xrtMailTreeFree(&parsed);
        xrtSetErrorTake(failure);
        return -1;
    }
    *tree = parsed;
    *output = tree;
    return 0;
}

void xl6MailTreeFree(xmailtree* tree)
{
    if (!tree) return;
    xrtMailTreeFree(tree);
    xrtFree(tree);
}

static bool destroyTree(void* raw)
{
    xl6MailTreeFree(raw);
    return true;
}

static bool beginTreeCall(void* raw, void* storage)
{
    ((XL6MailTreeCall*)storage)->Tree = raw;
    return true;
}

static bool endTreeCall(void* storage)
{
    ((XL6MailTreeCall*)storage)->Tree = NULL;
    return true;
}

/* A parsed tree never mutates or releases individual parts. The owner's
 * directory detaches all observations when it consumes the tree. */
static bool watchPart(void* raw, void* storage, void (*invalidate)(void*), void* user)
{
    (void)invalidate;
    (void)user;
    ((XL6MailPartWatch*)storage)->Part = raw;
    return true;
}

static void unwatchPart(void* storage)
{
    ((XL6MailPartWatch*)storage)->Part = NULL;
}

const XL6_ForeignViewDescriptorV1 xl6MailTreePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmail.tree",
    .watchAlignment = 1,
    .callBytes = sizeof(XL6MailTreeCall),
    .callAlignment = _Alignof(XL6MailTreeCall),
    .CallBegin = beginTreeCall,
    .CallEnd = endTreeCall,
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY,
    .Destroy = destroyTree
};

const XL6_ForeignViewDescriptorV1 xl6MailPartPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmail.tree.part",
    .watchBytes = sizeof(XL6MailPartWatch),
    .watchAlignment = _Alignof(XL6MailPartWatch),
    .Watch = watchPart,
    .Unwatch = unwatchPart,
    .callAlignment = 1
};

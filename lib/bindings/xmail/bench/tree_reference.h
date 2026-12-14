#ifndef XL6_XMAIL_TREE_REFERENCE_H
#define XL6_XMAIL_TREE_REFERENCE_H

#include "reference.h"

static inline bool xmailBenchTreeInspect(xbytesview source)
{
    xmailtreelimits limits = {0};
    xmailtree tree;
    if (!xrtMailTreeParse((xstrview){(const char*)source.Data, source.Size}, &limits, &tree)) return false;
    bool ok = tree.PartCount == 4 && tree.DecodedBytes == 10;
    xrtMailTreeFree(&tree);
    return ok;
}

static inline bool xmailBenchTreeNested(xbytesview source)
{
    xmailtreelimits limits = {0};
    xmailtree tree;
    if (!xrtMailTreeParse((xstrview){(const char*)source.Data, source.Size}, &limits, &tree)) return false;
    const xmailpart* root = tree.Root;
    bool ok = root->ChildCount > 0 && root->Children[0].ChildCount > 0 &&
              root->Children[0].Children[0].Decoded && root->Children[0].Children[0].Message.HeaderCount == 2;
    xrtMailTreeFree(&tree);
    return ok;
}

static inline bool xmailBenchTreeAttachment(xbytesview source)
{
    xmailtreelimits limits = {0};
    xmailtree tree;
    if (!xrtMailTreeParse((xstrview){(const char*)source.Data, source.Size}, &limits, &tree)) return false;
    xvalue* name = NULL;
    xvalue* body = NULL;
    if (tree.Root->ChildCount > 1) {
        const xmailpart* file = &tree.Root->Children[1];
        name = xrtValueBytes((xbytesview){(const unsigned char*)file->FileName.Data, file->FileName.Size});
        if (name) body = xrtValueBytes(file->Data);
    }
    xrtMailTreeFree(&tree);
    xbytesview n, b;
    bool ok = name && body && xrtValueGetBytes(name, &n) && xrtValueGetBytes(body, &b) && n.Size == 10 && b.Size == 3;
    if (body) xrtValueRelease(body);
    if (name) xrtValueRelease(name);
    return ok;
}

#endif

#ifndef XLANG_XWS_GROUP_H
#define XLANG_XWS_GROUP_H

#include "xlang_xws_group_runtime.h"
#include <__xl_runtime/xl6_foreign_view.h>

extern const XL6_ForeignViewDescriptorV1 xl6XwsGroupPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XwsGroupSnapshotPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XwsGroupOperationPolicy;

#define xl6XwsGroupDrop xrtWsGroupDestroy
#define xl6XwsGroupDropSnapshot xrtWsGroupSnapshotDestroy
#define xl6XwsGroupDropOperation xrtWsGroupOpDestroy
#define xl6XwsGroupDropConnection xrtWsConnDestroy
#define xl6XwsGroupDropFuture xrtFutureDestroy

int xl6XwsGroupSendRefAsync(xwsgroup* group, uint8 opcode, xvalue* payload, xwsgroupop** output);
int xl6XwsGroupTextRefAsync(xwsgroup* group, xvalue* payload, xwsgroupop** output);
int xl6XwsGroupBinaryRefAsync(xwsgroup* group, xvalue* payload, xwsgroupop** output);

typedef void (*XL6XwsGroupInspect)(ptr, const xwsgroupopresult*);
typedef void (*XL6XwsGroupInspectMember)(ptr, xwsconn*);
bool xl6XwsGroupInspectResult(const xwsgroupop*, size_t, XL6XwsGroupInspect, ptr);
bool xl6XwsGroupWithMember(const xwsgroupsnapshot*, size_t, XL6XwsGroupInspectMember, ptr);
int xl6XwsGroupWaitForCancel(xwsgroupop*, int64, xvalue*);

static inline int xl6XwsGroupOpen(size_t limit, xwsgroup** output)
{
    *output = xrtWsGroupCreate(limit);
    return *output ? 0 : -1;
}

static inline int xl6XwsGroupRetain(xwsgroup* group, xwsgroup** output)
{
    *output = xrtWsGroupRef(group);
    return *output ? 0 : -1;
}

static inline int xl6XwsGroupSnapshot(const xwsgroup* group, xwsgroupsnapshot** output)
{
    *output = xrtWsGroupSnapshotCreate(group);
    return *output ? 0 : -1;
}

static inline int xl6XwsGroupRetainMember(const xwsgroupsnapshot* snapshot, size_t index, xwsconn** output)
{
    xwsconn* member = xrtWsGroupSnapshotGet(snapshot, index);
    *output = member ? xrtWsConnRef(member) : NULL;
    return *output ? 0 : -1;
}

static inline int xl6XwsGroupSendAsync(xwsgroup* group, uint8 opcode, xbytesview data, xwsgroupop** output)
{
    *output = xrtWsGroupSendAsync(group, opcode, data);
    return *output ? 0 : -1;
}

static inline int xl6XwsGroupTextAsync(xwsgroup* group, xstrview text, xwsgroupop** output)
{
    *output = xrtWsGroupTextAsync(group, text);
    return *output ? 0 : -1;
}

static inline int xl6XwsGroupBinaryAsync(xwsgroup* group, xbytesview data, xwsgroupop** output)
{
    *output = xrtWsGroupBinaryAsync(group, data);
    return *output ? 0 : -1;
}

static inline int xl6XwsGroupPingAsync(xwsgroup* group, xbytesview data, xwsgroupop** output)
{
    *output = xrtWsGroupPingAsync(group, data);
    return *output ? 0 : -1;
}

static inline int xl6XwsGroupPongAsync(xwsgroup* group, xbytesview data, xwsgroupop** output)
{
    *output = xrtWsGroupPongAsync(group, data);
    return *output ? 0 : -1;
}

static inline int xl6XwsGroupCloseAsync(xwsgroup* group, uint16 code, xstrview reason, xwsgroupop** output)
{
    *output = xrtWsGroupCloseAsync(group, code, reason);
    return *output ? 0 : -1;
}

static inline int xl6XwsGroupWaitAsync(xwsgroup* group, uint32 condition, xwsgroupop** output)
{
    *output = xrtWsGroupWaitAsync(group, condition);
    return *output ? 0 : -1;
}

static inline int xl6XwsGroupRetainOperation(xwsgroupop* operation, xwsgroupop** output)
{
    *output = xrtWsGroupOpRef(operation);
    return *output ? 0 : -1;
}

static inline int xl6XwsGroupOperationWait(xwsgroupop* operation) { return xrtWsGroupOpWait(operation); }
static inline int xl6XwsGroupOperationWaitFor(xwsgroupop* operation, int64 timeout)
{
    return xrtWsGroupOpWaitFor(operation, timeout);
}

static inline int xl6XwsGroupItemFuture(const xwsgroupop* operation, size_t index, xfuture** output)
{
    *output = xrtWsGroupOpItemFutureRef(operation, index);
    return *output || !xrtGetError() ? 0 : -1;
}

static inline int xl6XwsGroupFuture(const xwsgroupop* operation, xfuture** output)
{
    *output = xrtWsGroupOpFutureRef(operation);
    return *output ? 0 : -1;
}

typedef bool (*XL6XwsGroupVisitResult)(ptr, size_t, const xwsgroupopresult*);

/* Each callback borrows just one slot. Include the stopping slot in visited. */
static inline int xl6XwsGroupVisitResults(const xwsgroupop* operation, XL6XwsGroupVisitResult visit,
                                         ptr context, size_t* visited)
{
    const size_t count = xrtWsGroupOpCount(operation);
    *visited = 0;
    for (size_t index = 0; index < count; ++index) {
        xwsgroupopresult result;
        if (!xrtWsGroupOpResult(operation, index, &result)) return 0;
        *visited = index + 1;
        if (!visit(context, index, &result)) break;
    }
    return 1;
}

typedef struct XL6XwsGroupResultStatus {
    uint32 State;
    bool HasError;
} XL6XwsGroupResultStatus;

static inline int xl6XwsGroupResultStatus(const xwsgroupop* operation, size_t index,
                                          XL6XwsGroupResultStatus* output)
{
    xwsgroupopresult result;
    if (!xrtWsGroupOpResult(operation, index, &result)) return -1;
    output->State = result.State;
    output->HasError = result.Error != NULL;
    return 0;
}

static inline uint32 xl6XwsGroupResultState(const xwsgroupopresult* result) { return result->State; }
static inline uint32 xl6XwsGroupErrorKind(const xerror* error) { return xrtErrorKind(error); }

#endif

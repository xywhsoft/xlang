#ifndef XLANG_XCRON_SCHEDULER_H
#define XLANG_XCRON_SCHEDULER_H

#include "xlang_xcron.h"

typedef struct XL6XcronScheduler XL6XcronScheduler;
typedef struct XL6XcronWake XL6XcronWake;
typedef struct XL6XcronEntry XL6XcronEntry;
typedef struct XL6XcronCallbackOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6XcronCallbackOwner;

extern const XL6_ForeignViewDescriptorV1 xl6XcronSchedulerPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XcronWakePolicy;

extern const XL6_ForeignViewDescriptorV1 xl6XcronPreparedPolicy;
int xl6XcronPrepare(xcroncallback callback, void* context, const XL6XcronCallbackOwner* owner,
    XL6XcronEntry** output);
void xl6XcronPreparedFree(XL6XcronEntry* entry);
int xl6XcronSchedulerAddPrepared(XL6XcronScheduler* scheduler, xstrview expression,
    XL6XcronEntry* entry, xcronjobid* output);

int xl6XcronSchedulerCreate(size_t capacity, int dialect, XL6XcronScheduler** output);
void xl6XcronSchedulerRollback(XL6XcronScheduler* scheduler);
int xl6XcronSchedulerAdd(XL6XcronScheduler* scheduler, xstrview expression, xcroncallback callback,
    void* context, const XL6XcronCallbackOwner* owner, xcronjobid* output);
bool xl6XcronSchedulerRemove(XL6XcronScheduler* scheduler, xcronjobid job);
int xl6XcronSchedulerPoll(XL6XcronScheduler* scheduler, xcronpoll* output);
int xl6XcronSchedulerWait(XL6XcronScheduler* scheduler, int64 timeout, xcronpoll* output);
bool xl6XcronSchedulerWake(XL6XcronScheduler* scheduler);
int xl6XcronSchedulerWakeHandle(XL6XcronScheduler* scheduler, XL6XcronWake** output);
bool xl6XcronWakeSignal(XL6XcronWake* wake);
void xl6XcronWakeFree(XL6XcronWake* wake);

#endif

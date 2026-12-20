#ifndef XLANG_XSSH_STREAM_H
#define XLANG_XSSH_STREAM_H

#include "xlang_xssh_session_tcp.h"

typedef struct XL6SshStream XL6SshStream;
typedef struct XL6SshStreamEvent XL6SshStreamEvent;
typedef struct XL6SshStreamOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6SshStreamOwner;
typedef void (*XL6SshStreamHandler)(XL6SshStreamEvent*, void*);

/* The language shell, the network callback registration and each queued
 * wake own separate credits. Only the stream's Worker touches session. */
struct XL6SshStream {
    xsshsessionstream* session;
    XL6SshSessionCore* bridge;
    const xnetstreamevents* dispatch;
    void* dispatchData;
    bool client;
    XL6SshStreamHandler handler;
    XL6SshStreamOwner owner;
    void* data;
    volatile int32 refs;
    xatomic32 finished;
    xevent done;
    xnetstream* peer;
    xnetlistener* listener;
    xatomicptr accepted;
    xatomic32 claimed;
    xatomic32 stopped;
    xnetengine* engine;
    uint64 affinity;
    bool failed;
};

struct XL6SshStreamEvent {
    XL6SshStream* stream;
    uint32 kind;
    int value;
    size_t queued;
    xstrview version;
    const xsshsessiontcppacket* packet;
    xsshsessionstreamdecision decision;
    bool visiting;
};

/* The returned allocation has one shell credit. Submission consumes it
 * on failure. The driver and callback are initialized before submission. */
XL6SshStream* xl6SshStreamAllocate(size_t size, void* data, const XL6SshStreamOwner* owner, uint64 affinity);
int xl6SshStreamSubmit(XL6SshStream* self, xvalue* engine, xnetaddr target, bool listen);
extern const XL6_ForeignViewDescriptorV1 xl6SshStreamPolicy;
int xl6SshStreamConnect(xvalue* engine, const xsshtransporttcpconfig* config, xstrview address, uint16 port,
    XL6SshStreamHandler handler, void* data, const XL6SshStreamOwner* owner, uint64 affinity, XL6SshStream** output);
int xl6SshStreamListenOnce(xvalue* engine, const xsshtransporttcpconfig* config, xstrview address, uint16 port,
    XL6SshStreamHandler handler, void* data, const XL6SshStreamOwner* owner, uint64 affinity, XL6SshStream** output);
uint16 xl6SshStreamPort(XL6SshStream* self);
void xl6SshStreamDrop(XL6SshStream* self);
bool xl6SshStreamStop(XL6SshStream* self);
bool xl6SshStreamWake(XL6SshStream* self);
int xl6SshStreamWait(XL6SshStream* self, int64 timeout);
bool xl6SshStreamFinished(XL6SshStream* self);

uint32 xl6SshStreamKind(XL6SshStreamEvent* event);
int xl6SshStreamValue(XL6SshStreamEvent* event);
size_t xl6SshStreamQueued(XL6SshStreamEvent* event);
uint32 xl6SshStreamState(XL6SshStreamEvent* event);
bool xl6SshStreamTcp(XL6SshStreamEvent* event);
uint32 xl6SshStreamSession(XL6SshStreamEvent* event);
uint32 xl6SshStreamAction(XL6SshStreamEvent* event);
uint32 xl6SshStreamReader(XL6SshStreamEvent* event);
int xl6SshStreamVersion(XL6SshStreamEvent* event, void* output, size_t capacity, size_t* size);
int xl6SshStreamPacket(XL6SshStreamEvent* event, void* output, size_t capacity, uint32* kind, size_t* size);
int xl6SshStreamIdentify(XL6SshStreamEvent* event, xstrview version);
int xl6SshStreamPrepare(XL6SshStreamEvent* event, const void* data, size_t length, const XL6SshRange* range);
int xl6SshStreamKexBegin(XL6SshStreamEvent* event, xbytesview host);
bool xl6SshStreamKex(XL6SshStreamEvent* event, XL6SshKexVisit visit, void* context);
bool xl6SshStreamKexConst(XL6SshStreamEvent* event, XL6SshKexInspect inspect, void* context);
int xl6SshStreamHostKey(XL6SshStreamEvent* event, void* output, size_t capacity, size_t* size);
int xl6SshStreamAuthBegin(XL6SshStreamEvent* event, const xsshauthguardpolicy* policy);
int xl6SshStreamAuthDefault(XL6SshStreamEvent* event);
bool xl6SshStreamDecide(XL6SshStreamEvent* event, uint32 decision);
int xl6SshStreamDrive(XL6SshStreamEvent* event);
int xl6SshStreamAccept(XL6SshStreamEvent* event);
int xl6SshStreamReject(XL6SshStreamEvent* event);
bool xl6SshStreamAbort(XL6SshStreamEvent* event);

#endif

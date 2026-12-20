#ifndef XL6_XSSH_REFERENCE_H
#define XL6_XSSH_REFERENCE_H

#include "xlang_xssh.h"

typedef struct SshSample {
    double Elapsed;
    uint64 Allocations;
    uint64 Reallocations;
} SshSample;

void xsshSampleHeap(SshSample* sample);
int xsshSampleReference(size_t count, int scenario, SshSample* sample);
int xsshPacketReference(size_t count, int scenario, SshSample* sample);
int xsshCodecReference(size_t count, int scenario, SshSample* sample);
int xsshChannelReference(size_t count, int scenario, SshSample* sample);
int xsshReplyQueueReference(size_t count, int scenario, SshSample* sample);
int xsshCoreReference(size_t count, int scenario, SshSample* sample);
int xsshMessageReference(size_t count, int scenario, SshSample* sample);
int xsshIoReference(size_t count, int scenario, SshSample* sample);
int xsshPtyReference(size_t count, int scenario, SshSample* sample);
int xsshRequestReference(size_t count, int scenario, SshSample* sample);
size_t xsshReadAndResetNotifications(void);
void xsshCountNotification(uint32 local);
int xsshChannelsReference(size_t count, int scenario, SshSample* sample);
int xsshTransportReference(size_t count, int scenario, SshSample* sample);
int xsshKexReference(size_t count, int scenario, SshSample* sample);
int xsshStateReference(size_t count, int scenario, SshSample* sample);
int xsshRekeyReference(size_t count, int scenario, SshSample* sample);
int xsshTransportCoreReference(size_t count, int scenario, SshSample* sample);
int xsshHostKeyReference(size_t count, int scenario, SshSample* sample);
int xsshKnownHostsReference(size_t count, int scenario, SshSample* sample);
int xsshKexMethodReference(size_t count, int scenario, SshSample* sample);
int xsshKexExchangeReference(size_t count, int scenario, SshSample* sample);
int xsshMethodsReference(size_t count, int scenario, SshSample* sample);
int xsshClientCoreReference(size_t count, int scenario, SshSample* sample);
int xsshIdentityReference(size_t count, int scenario, SshSample* sample);
int xsshSessionReaderReference(size_t count, int scenario, SshSample* sample);
int xsshSessionTcpReference(size_t count, int scenario, SshSample* sample);
int xsshTransportTcpReference(size_t count, int scenario, SshSample* sample);
int xsshSessionCoreReference(size_t count, int scenario, SshSample* sample);
int xsshConnectionReference(size_t count, int scenario, SshSample* sample);
int xsshLoginReference(size_t count, int scenario, SshSample* sample);
int xsshForwardReference(size_t count, int scenario, SshSample* sample);
int xsshAuthReference(size_t count, int scenario, SshSample* sample);
int xsshKexSessionReference(size_t count, int scenario, SshSample* sample);

struct XL6SshStreamEvent;
int xsshStreamReference(struct XL6SshStreamEvent* event, size_t count, int scenario, SshSample* sample);

struct XL6SshClientEvent;
int xsshClientReference(struct XL6SshClientEvent* event, size_t count, int scenario, SshSample* sample);

int xsshWriterReference(size_t count, int scenario, SshSample* sample);

int xsshSessionRequestReference(struct XL6SshClientEvent* event, unsigned int local, size_t count, int scenario, SshSample* sample);

int xsshFutureReference(struct XL6SshClientEvent* event, size_t count, int scenario, SshSample* sample);

#endif

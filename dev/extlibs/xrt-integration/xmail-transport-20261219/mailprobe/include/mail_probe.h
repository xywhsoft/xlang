#ifndef MAIL_PROBE_H
#define MAIL_PROBE_H
#include <xrt.h>
#include <__xl_runtime/xl6_host_xrt.h>

static inline bool mailProbeHas(const char* name)
{
    return xl6HostXrtResolveV1(name) != NULL;
}
int mailLoopback(xvalue* engine, xvalue* resolver, uint16 port);
#endif

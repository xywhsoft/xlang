#ifndef MAIL_PROBE_H
#define MAIL_PROBE_H
#include <xrt.h>
#include <__xl_runtime/xl6_host_xrt.h>

static inline bool mailProbeHas(const char* name)
{
    return xl6HostXrtResolveV1(name) != NULL;
}
#endif

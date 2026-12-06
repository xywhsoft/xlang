#ifndef XLANG_XWS_H
#define XLANG_XWS_H

#include <xrt.h>
#define XWS_MODULE_ALL
#include "../vendor/xws.h"

typedef struct XL6XwsConnectionConfig {
    xwsrole Role;
    size_t MessageLimit;
    uint64 FrameLimit;
    size_t SendLimit;
    size_t ControlReserve;
    int64 CloseTimeout;
    bool AutoPong;
    size_t AsyncBytesLimit;
    uint32 AsyncCountLimit;
    uint32 AsyncBatch;
    xwsdeflate Deflate;
    xwsinflaterconfig Inflater;
    xwsdeflaterconfig Deflater;
    bool DeflateEnabled;
} XL6XwsConnectionConfig;

static inline void xl6XwsConfigInit(XL6XwsConnectionConfig* output)
{
    xwsconnconfig config;
    xrtWsConnConfigInit(&config);
    *output = (XL6XwsConnectionConfig){
        config.Role, config.MessageLimit, config.FrameLimit, config.SendLimit, config.ControlReserve,
        config.CloseTimeout, config.AutoPong, config.AsyncBytesLimit, config.AsyncCountLimit, config.AsyncBatch,
        config.Deflate, config.Inflater, config.Deflater, config.DeflateEnabled,
    };
}

/* The native protocol view borrows call-site storage only. */
static inline bool xl6XwsConfigValidWithProtocol(const XL6XwsConnectionConfig* config, xstrview protocol)
{
    const xwsconnconfig native = {
        config->Role, protocol, config->MessageLimit, config->FrameLimit, config->SendLimit, config->ControlReserve,
        config->CloseTimeout, config->AutoPong, config->AsyncBytesLimit, config->AsyncCountLimit, config->AsyncBatch,
        config->Deflate, config->Inflater, config->Deflater, config->DeflateEnabled,
    };
    return xrtWsConnConfigValid(&native);
}

static inline bool xl6XwsConfigValid(const XL6XwsConnectionConfig* config)
{
    return xl6XwsConfigValidWithProtocol(config, (xstrview){0});
}

#endif

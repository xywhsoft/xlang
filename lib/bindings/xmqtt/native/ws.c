#include "xlang_xmqtt_ws.h"

static XL6XmqttWsOptions wsOptions(const xmqttclientwsconfig* source)
{
    return (XL6XmqttWsOptions){
        .MessageLimit = source->Stream.MessageLimit, .FrameLimit = source->Stream.FrameLimit,
        .SendLimit = source->Stream.SendLimit, .ControlReserve = source->Stream.ControlReserve,
        .CloseTimeout = source->Stream.CloseTimeout, .AutoPong = source->Stream.AutoPong,
        .MaxStagedBytes = source->MaxStagedBytes, .KeepStagedBytes = source->KeepStagedBytes
    };
}

int xl6XmqttWsOptionsInit(XL6XmqttWsOptions* output)
{
    xmqttclientwsconfig config;
    if (!xmqttClientWsConfigInit(&config)) return 0;
    *output = wsOptions(&config);
    return 1;
}

int xl6XmqttWsConnectOptionsInit(XL6XmqttWsConnectOptions* output)
{
    xmqttclientwsconnectconfig config;
    xmqttauthconfig auth;
    if (!xmqttClientWsConnectConfigInit(&config) || !xmqttAuthConfigInit(&auth)) return 0;
    *output = (XL6XmqttWsConnectOptions){
        .WebSocket = wsOptions(&config.WebSocket), .Dial = config.Dial, .Head = config.Head,
        .MaxWriteBytes = config.MaxWriteBytes, .MaxInformationalResponses = config.MaxInformationalResponses,
        .Auth = auth
    };
    return 1;
}

static XL6XmqttByteRange wsUriRange(xstrview input, xstrview part)
{
    return (XL6XmqttByteRange){part.Data ? (size_t)(part.Data - input.Data) : 0, part.Size};
}

int xl6XmqttWsUriParse(xstrview input, XL6XmqttWsUriParts* output)
{
    xmqttwsuri result = {.Size = sizeof(result)};
    if (!xmqttWsUriParse(input, &result)) return 0;
    *output = (XL6XmqttWsUriParts){
        .Secure = result.Secure, .HasQuery = result.HasQuery, .Port = result.Port, .HostKind = result.HostKind,
        .Authority = wsUriRange(input, result.Authority), .Host = wsUriRange(input, result.Host),
        .Path = wsUriRange(input, result.Path), .Query = wsUriRange(input, result.Query),
        .RouteBytes = result.RouteBytes, .TargetBytes = result.TargetBytes
    };
    return 1;
}

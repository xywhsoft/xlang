#ifndef XLANG_XSSH_TRANSPORT_STATE_H
#define XLANG_XSSH_TRANSPORT_STATE_H

#include "xlang_xssh_kexinit.h"

static inline void xl6SshTransportStateInit(uint32 role, bool* ok, xsshtransportstate* result)
{
    *result = (xsshtransportstate){0};
    *ok = xrtSshTransportStateInit(result, (xsshrole)role);
}

static inline void xl6SshTransportKexRulesInit(bool* ok, xsshtransportkexrules* result)
{
    *result = (xsshtransportkexrules){0};
    *ok = xrtSshTransportKexRulesInit(result);
}

static inline void xl6SshTransportKexRuleSet(const xsshtransportkexrules* rules, uint32 direction,
                                            uint8 message, uint8 count, bool* ok, xsshtransportkexrules* result)
{
    *result = *rules;
    *ok = xrtSshTransportKexRuleSet(result, (xsshtransportdirection)direction, message, count);
}

static inline int xl6SshTransportIdentificationCommit(const xsshtransportstate* state, xsshtransportdirection direction,
    xsshtransportstate* result)
{
    *result = *state;
    return xrtSshTransportIdentificationCommit(result, direction);
}

static inline int xl6SshTransportKexInitCommit(const xsshtransportstate* state, xsshtransportdirection direction, bool follows,
    xsshtransportstate* result)
{
    *result = *state;
    return xrtSshTransportKexInitCommit(result, direction, follows);
}

static inline int xl6SshTransportMessageCommit(const xsshtransportstate* state, xsshtransportdirection direction, uint8 message,
    xsshtransportstate* result)
{
    *result = *state;
    return xrtSshTransportMessageCommit(result, direction, message);
}

static inline int xl6SshTransportNewKeysCommit(const xsshtransportstate* state, xsshtransportdirection direction,
    xsshtransportstate* result, uint32* actions)
{
    *result = *state;
    *actions = 0;
    return xrtSshTransportNewKeysCommit(result, direction, actions);
}

static inline int xl6SshTransportAuthSuccessCommit(const xsshtransportstate* state, xsshtransportdirection direction,
    xsshtransportstate* result)
{
    *result = *state;
    return xrtSshTransportAuthSuccessCommit(result, direction);
}

static inline void xl6SshTransportStateClear(const xsshtransportstate* state,
    xsshtransportstate* result)
{
    *result = *state;
    xrtSshTransportStateClear(result);
}

static inline void xl6SshTransportClose(const xsshtransportstate* state,
    xsshtransportstate* result)
{
    *result = *state;
    xrtSshTransportClose(result);
}

static inline bool xl6SshTransportName(xbytesview input, size_t base, XL6SshRange field, xstrview* result)
{
    if (!field.Size && !field.Offset) {
        *result = (xstrview){0};
        return true;
    }
    if (field.Offset < base) return false;
    size_t index = field.Offset - base;
    if (index > input.Size || field.Size > input.Size - index) return false;
    *result = (xstrview){(const char*)input.Data + index, field.Size};
    return true;
}

static inline int xl6SshTransportProposals(
    const void* client, size_t clientSize, const XL6SshRange* clientRange,
    const void* server, size_t serverSize, const XL6SshRange* serverRange,
    const XL6SshKexSelection* selection, xsshkexinit* left, xsshkexinit* right, xsshkexnegotiation* chosen)
{
    xbytesview a, b;
    if (!xl6SshMessagePayload(client, clientSize, clientRange, &a) ||
        !xl6SshMessagePayload(server, serverSize, serverRange, &b)) return XSSH_ERROR_ARGUMENT;
    int code = xrtSshKexInitRead(a, left);
    if (code != XSSH_OK) return code;
    code = xrtSshKexInitRead(b, right);
    if (code != XSSH_OK) return code;
    const size_t base = clientRange ? clientRange->Offset : 0;
    if (!xl6SshTransportName(a, base, selection->KexAlgorithm, &chosen->KexAlgorithm) ||
        !xl6SshTransportName(a, base, selection->ServerHostKeyAlgorithm, &chosen->ServerHostKeyAlgorithm) ||
        !xl6SshTransportName(a, base, selection->CipherClientToServer, &chosen->CipherClientToServer) ||
        !xl6SshTransportName(a, base, selection->CipherServerToClient, &chosen->CipherServerToClient) ||
        !xl6SshTransportName(a, base, selection->MacClientToServer, &chosen->MacClientToServer) ||
        !xl6SshTransportName(a, base, selection->MacServerToClient, &chosen->MacServerToClient) ||
        !xl6SshTransportName(a, base, selection->CompressionClientToServer, &chosen->CompressionClientToServer) ||
        !xl6SshTransportName(a, base, selection->CompressionServerToClient, &chosen->CompressionServerToClient)) return XSSH_ERROR_ARGUMENT;
    return XSSH_OK;
}

static inline int xl6SshTransportKexConfigure(
    const xsshtransportstate* state, const void* client, size_t clientSize, const XL6SshRange* clientRange,
    const void* server, size_t serverSize, const XL6SshRange* serverRange,
    const XL6SshKexSelection* selection, const xsshtransportkexrules* rules, xsshtransportstate* result)
{
    *result = *state;
    xsshkexinit left, right;
    xsshkexnegotiation chosen;
    int code = xl6SshTransportProposals(client, clientSize, clientRange, server, serverSize, serverRange,
                                       selection, &left, &right, &chosen);
    if (code != XSSH_OK) return code;
    const bool localClient = state->Role == XSSH_ROLE_CLIENT;
    return xrtSshTransportKexConfigure(result, localClient ? &left : &right, localClient ? &right : &left,
                                       &chosen, rules);
}

static inline int xl6SshTransportKexConfigureAll(
    const xsshtransportstate* state, const void* client, size_t clientSize, const void* server, size_t serverSize,
    const XL6SshKexSelection* selection, const xsshtransportkexrules* rules, xsshtransportstate* result)
{
    return xl6SshTransportKexConfigure(state, client, clientSize, NULL, server, serverSize, NULL,
                                      selection, rules, result);
}

#endif

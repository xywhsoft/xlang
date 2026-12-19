#ifndef XLANG_XSSH_REKEY_H
#define XLANG_XSSH_REKEY_H

#include "xlang_xssh_wire.h"

static inline void xl6SshRekeyInit(const xsshrekeypolicy* policy, double timer,
                                   bool* ok, xsshrekeystate* result)
{
    *result = (xsshrekeystate){0};
    *ok = xrtSshRekeyInit(result, policy, timer);
}

static inline void xl6SshRekeyInitDefault(double timer, bool* ok, xsshrekeystate* result)
{
    xl6SshRekeyInit(NULL, timer, ok, result);
}

static inline void xl6SshRekeyRequest(const xsshrekeystate* state,
    bool* ok, xsshrekeystate* result)
{
    *result = *state;
    *ok = xrtSshRekeyRequest(result);
}

static inline void xl6SshRekeyResetSend(const xsshrekeystate* state, double timer,
    bool* ok, xsshrekeystate* result)
{
    *result = *state;
    *ok = xrtSshRekeyResetSend(result, timer);
}

static inline void xl6SshRekeyResetReceive(const xsshrekeystate* state, double timer,
    bool* ok, xsshrekeystate* result)
{
    *result = *state;
    *ok = xrtSshRekeyResetReceive(result, timer);
}

static inline void xl6SshRekeyReset(const xsshrekeystate* state, double timer,
    bool* ok, xsshrekeystate* result)
{
    *result = *state;
    *ok = xrtSshRekeyReset(result, timer);
}

static inline void xl6SshRekeyComplete(const xsshrekeystate* state,
    bool* ok, xsshrekeystate* result)
{
    *result = *state;
    *ok = xrtSshRekeyComplete(result);
}

static inline int xl6SshRekeyCheck(const xsshrekeystate* state, double timer, uint32* decision)
{
    xsshrekeydecision value = XSSH_REKEY_NONE;
    int code = xrtSshRekeyCheck(state, timer, &value);
    *decision = (uint32)value;
    return code;
}

static inline int xl6SshRekeyReserveSend(const xsshrekeystate* state, uint64 wireBytes,
    uint64 cipherBlocks, double timer, xsshrekeystate* result, uint32* decision)
{
    *result = *state;
    xsshrekeydecision value = XSSH_REKEY_NONE;
    int code = xrtSshRekeyReserveSend(result, wireBytes, cipherBlocks, timer, &value);
    *decision = (uint32)value;
    return code;
}

static inline int xl6SshRekeyReserveReceive(const xsshrekeystate* state, uint64 wireBytes,
    uint64 cipherBlocks, double timer, xsshrekeystate* result, uint32* decision)
{
    *result = *state;
    xsshrekeydecision value = XSSH_REKEY_NONE;
    int code = xrtSshRekeyReserveReceive(result, wireBytes, cipherBlocks, timer, &value);
    *decision = (uint32)value;
    return code;
}

#endif

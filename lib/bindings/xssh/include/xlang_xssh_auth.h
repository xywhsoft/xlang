#ifndef XLANG_XSSH_AUTH_H
#define XLANG_XSSH_AUTH_H

#include "xlang_xssh_messages.h"

typedef struct XL6SshAuthRequest {
    XL6SshRange User;
    XL6SshRange Service;
    XL6SshRange Method;
    XL6SshRange Fields;
} XL6SshAuthRequest;

typedef struct XL6SshAuthFailure {
    XL6SshRange Methods;
    bool PartialSuccess;
} XL6SshAuthFailure;

typedef struct XL6SshAuthBanner {
    XL6SshRange Message;
    XL6SshRange Language;
} XL6SshAuthBanner;

typedef struct XL6SshAuthKeyboard {
    XL6SshRange User;
    XL6SshRange Language;
    XL6SshRange Submethods;
} XL6SshAuthKeyboard;

typedef struct XL6SshAuthKeyboardPrompt {
    XL6SshRange Prompt;
    bool Echo;
} XL6SshAuthKeyboardPrompt;

typedef struct XL6SshAuthKeyboardChallenge {
    XL6SshRange Name;
    XL6SshRange Instruction;
    XL6SshRange Language;
    uint32 Count;
    uint32 Index;
    XL6SshRange Range;
    size_t Position;
} XL6SshAuthKeyboardChallenge;

typedef struct XL6SshAuthKeyboardResponses {
    uint32 Count;
    uint32 Index;
    XL6SshRange Range;
    size_t Position;
} XL6SshAuthKeyboardResponses;

static inline int xl6SshAuthRequestSize(xstrview user, xstrview service, xstrview method,
                                        size_t fieldsSize, size_t* required)
{
    *required = 0;
    return xrtSshAuthRequestSize(user, service, method, fieldsSize, required);
}

static inline int xl6SshAuthRequestWrite(void* output, size_t capacity,
    xstrview user, xstrview service, xstrview method, xbytesview fields, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int status = xrtSshAuthRequestWrite(&writer, user, service, method, fields);
    *next = writer.Size;
    return status;
}

static inline int xl6SshAuthRequestRead(const void* input, size_t length,
    const XL6SshRange* range, XL6SshAuthRequest* result)
{
    xbytesview payload;
    xsshauthrequest value;
    *result = (XL6SshAuthRequest){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    int status = xrtSshAuthRequestRead(payload, &value);
    if (status != XSSH_OK) return status;
    result->User = xl6SshMessageRange(input, value.User.Data, value.User.Size);
    result->Service = xl6SshMessageRange(input, value.Service.Data, value.Service.Size);
    result->Method = xl6SshMessageRange(input, value.Method.Data, value.Method.Size);
    result->Fields = xl6SshMessageRange(input, value.Fields.Data, value.Fields.Size);
    return XSSH_OK;
}

static inline int xl6SshAuthRequestReadAll(const void* input, size_t length, XL6SshAuthRequest* result)
{
    return xl6SshAuthRequestRead(input, length, NULL, result);
}

static inline int xl6SshAuthNoneWrite(void* output, size_t capacity,
    xstrview user, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int status = xrtSshAuthNoneWrite(&writer, user);
    *next = writer.Size;
    return status;
}

static inline int xl6SshAuthNoneRead(const void* input, size_t length,
    const XL6SshRange* range, XL6SshRange* result)
{
    xbytesview payload;
    xstrview value;
    *result = (XL6SshRange){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    int status = xrtSshAuthNoneRead(payload, &value);
    if (status != XSSH_OK) return status;
    *result = xl6SshMessageRange(input, value.Data, value.Size);
    return XSSH_OK;
}

static inline int xl6SshAuthNoneReadAll(const void* input, size_t length, XL6SshRange* result)
{
    return xl6SshAuthNoneRead(input, length, NULL, result);
}

static inline int xl6SshAuthFailureWrite(void* output, size_t capacity,
    xstrview methods, bool partial, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int status = xrtSshAuthFailureWrite(&writer, methods, partial);
    *next = writer.Size;
    return status;
}

static inline int xl6SshAuthFailureRead(const void* input, size_t length,
    const XL6SshRange* range, XL6SshAuthFailure* result)
{
    xbytesview payload;
    xsshauthfailure value;
    *result = (XL6SshAuthFailure){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    int status = xrtSshAuthFailureRead(payload, &value);
    if (status != XSSH_OK) return status;
    result->Methods = xl6SshMessageRange(input, value.Methods.Data, value.Methods.Size);
    result->PartialSuccess = value.PartialSuccess;
    return XSSH_OK;
}

static inline int xl6SshAuthFailureReadAll(const void* input, size_t length, XL6SshAuthFailure* result)
{
    return xl6SshAuthFailureRead(input, length, NULL, result);
}

static inline int xl6SshAuthSuccessWrite(void* output, size_t capacity,
    size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int status = xrtSshAuthSuccessWrite(&writer);
    *next = writer.Size;
    return status;
}

static inline int xl6SshAuthSuccessRead(const void* input, size_t length,
    const XL6SshRange* range)
{
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xrtSshAuthSuccessRead(payload);
}

static inline int xl6SshAuthSuccessReadAll(const void* input, size_t length)
{
    return xl6SshAuthSuccessRead(input, length, NULL);
}

static inline int xl6SshAuthBannerWrite(void* output, size_t capacity,
    xstrview message, xstrview language, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int status = xrtSshAuthBannerWrite(&writer, message, language);
    *next = writer.Size;
    return status;
}

static inline int xl6SshAuthBannerRead(const void* input, size_t length,
    const XL6SshRange* range, XL6SshAuthBanner* result)
{
    xbytesview payload;
    xsshauthbanner value;
    *result = (XL6SshAuthBanner){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    int status = xrtSshAuthBannerRead(payload, &value);
    if (status != XSSH_OK) return status;
    result->Message = xl6SshMessageRange(input, value.Message.Data, value.Message.Size);
    result->Language = xl6SshMessageRange(input, value.Language.Data, value.Language.Size);
    return XSSH_OK;
}

static inline int xl6SshAuthBannerReadAll(const void* input, size_t length, XL6SshAuthBanner* result)
{
    return xl6SshAuthBannerRead(input, length, NULL, result);
}

static inline int xl6SshAuthKeyboardWrite(void* output, size_t capacity,
    xstrview user, xstrview submethods, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int status = xrtSshAuthKeyboardWrite(&writer, user, submethods);
    *next = writer.Size;
    return status;
}

static inline int xl6SshAuthKeyboardRead(const void* input, size_t length,
    const XL6SshRange* range, XL6SshAuthKeyboard* result)
{
    xbytesview payload;
    xsshauthkeyboard value;
    *result = (XL6SshAuthKeyboard){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    int status = xrtSshAuthKeyboardRead(payload, &value);
    if (status != XSSH_OK) return status;
    result->User = xl6SshMessageRange(input, value.User.Data, value.User.Size);
    result->Language = xl6SshMessageRange(input, value.Language.Data, value.Language.Size);
    result->Submethods = xl6SshMessageRange(input, value.Submethods.Data, value.Submethods.Size);
    return XSSH_OK;
}

static inline int xl6SshAuthKeyboardReadAll(const void* input, size_t length, XL6SshAuthKeyboard* result)
{
    return xl6SshAuthKeyboardRead(input, length, NULL, result);
}

static inline int xl6SshAuthKeyboardWriteLanguage(void* output, size_t capacity,
    xstrview user, xstrview language, xstrview submethods, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int status = xrtSshAuthKeyboardWriteLanguage(&writer, user, language, submethods);
    *next = writer.Size;
    return status;
}

static inline int xl6SshAuthKeyboardChallengeWrite(void* output, size_t capacity,
    xstrview name, xstrview instruction, xstrview language, const xsshauthkeyboardprompt* prompts,
    size_t count, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int status = xrtSshAuthKeyboardChallengeWrite(&writer, name, instruction, language, prompts, count);
    *next = writer.Size;
    return status;
}

static inline int xl6SshAuthKeyboardResponseWrite(void* output, size_t capacity,
    const xstrview* responses, size_t count, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int status = xrtSshAuthKeyboardResponseWrite(&writer, responses, count);
    *next = writer.Size;
    return status;
}

static inline int xl6SshAuthKeyboardChallengeRead(const void* input, size_t length,
    const XL6SshRange* range, XL6SshAuthKeyboardChallenge* result)
{
    xbytesview payload;
    xsshauthkeyboardchallenge value;
    *result = (XL6SshAuthKeyboardChallenge){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    int status = xrtSshAuthKeyboardChallengeRead(payload, &value);
    if (status != XSSH_OK) return status;
    result->Name = xl6SshMessageRange(input, value.Name.Data, value.Name.Size);
    result->Instruction = xl6SshMessageRange(input, value.Instruction.Data, value.Instruction.Size);
    result->Language = xl6SshMessageRange(input, value.Language.Data, value.Language.Size);
    result->Count = value.Count;
    result->Index = value.Index;
    result->Range = range ? *range : (XL6SshRange){0, length};
    result->Position = value.Reader.Position;
    return XSSH_OK;
}

static inline int xl6SshAuthKeyboardChallengeReadAll(const void* input, size_t length, XL6SshAuthKeyboardChallenge* result)
{
    return xl6SshAuthKeyboardChallengeRead(input, length, NULL, result);
}

static inline int xl6SshAuthKeyboardResponseRead(const void* input, size_t length,
    const XL6SshRange* range, XL6SshAuthKeyboardResponses* result)
{
    xbytesview payload;
    xsshauthkeyboardresponses value;
    *result = (XL6SshAuthKeyboardResponses){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    int status = xrtSshAuthKeyboardResponseRead(payload, &value);
    if (status != XSSH_OK) return status;
    result->Count = value.Count;
    result->Index = value.Index;
    result->Range = range ? *range : (XL6SshRange){0, length};
    result->Position = value.Reader.Position;
    return XSSH_OK;
}

static inline int xl6SshAuthKeyboardResponseReadAll(const void* input, size_t length, XL6SshAuthKeyboardResponses* result)
{
    return xl6SshAuthKeyboardResponseRead(input, length, NULL, result);
}

static inline void xl6SshAuthKeyboardChallengeNext(const void* input, size_t length,
    const XL6SshAuthKeyboardChallenge* cursor, bool* found, XL6SshAuthKeyboardPrompt* result, XL6SshAuthKeyboardChallenge* next)
{
    *found = false;
    *next = *cursor;
    *result = (XL6SshAuthKeyboardPrompt){0};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, &cursor->Range, &payload) ||
        cursor->Position < 17 || cursor->Position > payload.Size ||
        payload.Data[0] != XSSH_MSG_USERAUTH_INFO_REQUEST || cursor->Index >= cursor->Count ||
        cursor->Index > (cursor->Position - 17) / 6 ||
        cursor->Count - cursor->Index > (payload.Size - cursor->Position) / 6) return;
    xsshauthkeyboardchallenge value = {
        .Count = cursor->Count, .Index = cursor->Index, .Reader = {payload, cursor->Position}
    };
    xsshauthkeyboardprompt entry;
    if (!xrtSshAuthKeyboardChallengeNext(&value, &entry)) return;
    next->Position = value.Reader.Position;
    next->Index = value.Index;
    result->Prompt = xl6SshMessageRange(input, entry.Prompt.Data, entry.Prompt.Size);
    result->Echo = entry.Echo;
    *found = true;
}

static inline void xl6SshAuthKeyboardResponseNext(const void* input, size_t length,
    const XL6SshAuthKeyboardResponses* cursor, bool* found, XL6SshRange* result, XL6SshAuthKeyboardResponses* next)
{
    *found = false;
    *next = *cursor;
    *result = (XL6SshRange){0};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, &cursor->Range, &payload) ||
        cursor->Position < 5 || cursor->Position > payload.Size ||
        payload.Data[0] != XSSH_MSG_USERAUTH_INFO_RESPONSE || cursor->Index >= cursor->Count ||
        cursor->Index > (cursor->Position - 5) / 4 ||
        cursor->Count - cursor->Index > (payload.Size - cursor->Position) / 4) return;
    xsshauthkeyboardresponses value = {
        .Count = cursor->Count, .Index = cursor->Index, .Reader = {payload, cursor->Position}
    };
    xstrview entry;
    if (!xrtSshAuthKeyboardResponseNext(&value, &entry)) return;
    next->Position = value.Reader.Position;
    next->Index = value.Index;
    *result = xl6SshMessageRange(input, entry.Data, entry.Size);
    *found = true;
}

static inline void xl6SshAuthGuardInit(const xsshauthguardpolicy* policy, double timer,
                                       bool* ok, xsshauthguard* state)
{
    *state = (xsshauthguard){0};
    *ok = xrtSshAuthGuardInit(state, policy, timer);
}

static inline void xl6SshAuthGuardInitDefault(double timer, bool* ok, xsshauthguard* state)
{
    xl6SshAuthGuardInit(NULL, timer, ok, state);
}

static inline int xl6SshAuthGuardCheck(const xsshauthguard* state, double timer,
                                       uint32* decision, xsshauthguard* next)
{
    xsshauthguarddecision value = XSSH_AUTH_GUARD_DISCONNECT;
    *next = *state;
    int code = xrtSshAuthGuardCheck(next, timer, &value);
    *decision = value;
    return code;
}

static inline int xl6SshAuthGuardReserve(const xsshauthguard* state, uint32 kind, uint64 bytes, double timer,
                                         uint32* decision, xsshauthguard* next)
{
    xsshauthguarddecision value = XSSH_AUTH_GUARD_DISCONNECT;
    *next = *state;
    int code = xrtSshAuthGuardReserve(next, (xsshauthevent)kind, bytes, timer, &value);
    *decision = value;
    return code;
}

static inline void xl6SshAuthGuardComplete(const xsshauthguard* state, bool* ok, xsshauthguard* next)
{
    *next = *state;
    *ok = xrtSshAuthGuardComplete(next);
}

#endif

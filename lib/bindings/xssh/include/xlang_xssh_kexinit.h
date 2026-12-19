#ifndef XLANG_XSSH_KEXINIT_H
#define XLANG_XSSH_KEXINIT_H

#include "xlang_xssh_messages.h"

typedef struct XL6SshKexProposal {
    XL6SshRange Cookie;
    XL6SshRange KexAlgorithms;
    XL6SshRange ServerHostKeyAlgorithms;
    XL6SshRange EncryptionClientToServer;
    XL6SshRange EncryptionServerToClient;
    XL6SshRange MacClientToServer;
    XL6SshRange MacServerToClient;
    XL6SshRange CompressionClientToServer;
    XL6SshRange CompressionServerToClient;
    XL6SshRange LanguagesClientToServer;
    XL6SshRange LanguagesServerToClient;
    bool FirstKexPacketFollows;
} XL6SshKexProposal;

typedef struct XL6SshKexSelection {
    XL6SshRange KexAlgorithm;
    XL6SshRange ServerHostKeyAlgorithm;
    XL6SshRange CipherClientToServer;
    XL6SshRange CipherServerToClient;
    XL6SshRange MacClientToServer;
    XL6SshRange MacServerToClient;
    XL6SshRange CompressionClientToServer;
    XL6SshRange CompressionServerToClient;
} XL6SshKexSelection;

static inline int xl6SshKexParse(const void* input, size_t length, const XL6SshRange* range,
                                 xsshkexinit* result)
{
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xrtSshKexInitRead(payload, result);
}

/* XRT defaults are symmetric and do not set language preferences. */
static inline void xl6SshKexDefaults(uint32 role, bool initial, int* code, xstrview* algorithms, xstrview* host,
                                    xstrview* cipher, xstrview* mac, xstrview* compression)
{
    xsshkexinitconfig config = {0};
    bool valid = xrtSshKexInitConfigInit(&config, (xsshrole)role, initial);
    if (!valid) {
        *algorithms = *host = *cipher = *mac = *compression = (xstrview){"", 0};
        *code = XSSH_ERROR_ARGUMENT;
        return;
    }
    *algorithms = config.KexAlgorithms;
    *host = config.ServerHostKeyAlgorithms;
    *cipher = config.EncryptionClientToServer;
    *mac = config.MacClientToServer;
    *compression = config.CompressionClientToServer;
    *code = XSSH_OK;
}

static inline int xl6SshKexInitWrite(void* output,
    size_t capacity,
    xbytesview cookie,
    uint32 role,
    bool initial,
    size_t size,
    size_t* next)
{
    xsshkexinitconfig config;
    *next = size;
    if (!xrtSshKexInitConfigInit(&config, (xsshrole)role, initial)) return XSSH_ERROR_ARGUMENT;
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshKexInitWrite(&writer, cookie, &config);
    *next = writer.Size;
    return code;
}

static inline int xl6SshKexInitWriteCustom(void* output,
    size_t capacity,
    xbytesview cookie,
    uint32 role,
    bool initial,
    xstrview kexAlgorithms,
    xstrview serverHostKeyAlgorithms,
    xstrview encryptionClientToServer,
    xstrview encryptionServerToClient,
    xstrview macClientToServer,
    xstrview macServerToClient,
    xstrview compressionClientToServer,
    xstrview compressionServerToClient,
    xstrview languagesClientToServer,
    xstrview languagesServerToClient,
    bool follows,
    size_t size,
    size_t* next)
{
    xsshkexinitconfig config;
    *next = size;
    config = (xsshkexinitconfig){0};
    config.Role = (xsshrole)role;
    config.Initial = initial;
    config.KexAlgorithms = kexAlgorithms;
    config.ServerHostKeyAlgorithms = serverHostKeyAlgorithms;
    config.EncryptionClientToServer = encryptionClientToServer;
    config.EncryptionServerToClient = encryptionServerToClient;
    config.MacClientToServer = macClientToServer;
    config.MacServerToClient = macServerToClient;
    config.CompressionClientToServer = compressionClientToServer;
    config.CompressionServerToClient = compressionServerToClient;
    config.LanguagesClientToServer = languagesClientToServer;
    config.LanguagesServerToClient = languagesServerToClient;
    config.FirstKexPacketFollows = follows;
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshKexInitWrite(&writer, cookie, &config);
    *next = writer.Size;
    return code;
}

static inline int xl6SshKexInitWriteSecure(void* output,
    size_t capacity,
    uint32 role,
    bool initial,
    size_t size,
    size_t* next)
{
    xsshkexinitconfig config;
    *next = size;
    if (!xrtSshKexInitConfigInit(&config, (xsshrole)role, initial)) return XSSH_ERROR_ARGUMENT;
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshKexInitWriteSecure(&writer, &config);
    *next = writer.Size;
    return code;
}

static inline int xl6SshKexInitWriteSecureCustom(void* output,
    size_t capacity,
    uint32 role,
    bool initial,
    xstrview kexAlgorithms,
    xstrview serverHostKeyAlgorithms,
    xstrview encryptionClientToServer,
    xstrview encryptionServerToClient,
    xstrview macClientToServer,
    xstrview macServerToClient,
    xstrview compressionClientToServer,
    xstrview compressionServerToClient,
    xstrview languagesClientToServer,
    xstrview languagesServerToClient,
    bool follows,
    size_t size,
    size_t* next)
{
    xsshkexinitconfig config;
    *next = size;
    config = (xsshkexinitconfig){0};
    config.Role = (xsshrole)role;
    config.Initial = initial;
    config.KexAlgorithms = kexAlgorithms;
    config.ServerHostKeyAlgorithms = serverHostKeyAlgorithms;
    config.EncryptionClientToServer = encryptionClientToServer;
    config.EncryptionServerToClient = encryptionServerToClient;
    config.MacClientToServer = macClientToServer;
    config.MacServerToClient = macServerToClient;
    config.CompressionClientToServer = compressionClientToServer;
    config.CompressionServerToClient = compressionServerToClient;
    config.LanguagesClientToServer = languagesClientToServer;
    config.LanguagesServerToClient = languagesServerToClient;
    config.FirstKexPacketFollows = follows;
    xsshwriter writer = {output, capacity, size};
    int code = xrtSshKexInitWriteSecure(&writer, &config);
    *next = writer.Size;
    return code;
}

static inline int xl6SshKexInitRead(const void* input, size_t length, const XL6SshRange* range,
                                    XL6SshKexProposal* result)
{
    *result = (XL6SshKexProposal){0};
    xsshkexinit value;
    int code = xl6SshKexParse(input, length, range, &value);
    if (code != XSSH_OK) return code;
    result->Cookie = xl6SshMessageRange(input, value.Cookie.Data, value.Cookie.Size);
    result->KexAlgorithms = xl6SshMessageRange(input, value.KexAlgorithms.Data, value.KexAlgorithms.Size);
    result->ServerHostKeyAlgorithms = xl6SshMessageRange(input, value.ServerHostKeyAlgorithms.Data, value.ServerHostKeyAlgorithms.Size);
    result->EncryptionClientToServer = xl6SshMessageRange(input, value.EncryptionClientToServer.Data, value.EncryptionClientToServer.Size);
    result->EncryptionServerToClient = xl6SshMessageRange(input, value.EncryptionServerToClient.Data, value.EncryptionServerToClient.Size);
    result->MacClientToServer = xl6SshMessageRange(input, value.MacClientToServer.Data, value.MacClientToServer.Size);
    result->MacServerToClient = xl6SshMessageRange(input, value.MacServerToClient.Data, value.MacServerToClient.Size);
    result->CompressionClientToServer = xl6SshMessageRange(input, value.CompressionClientToServer.Data, value.CompressionClientToServer.Size);
    result->CompressionServerToClient = xl6SshMessageRange(input, value.CompressionServerToClient.Data, value.CompressionServerToClient.Size);
    result->LanguagesClientToServer = xl6SshMessageRange(input, value.LanguagesClientToServer.Data, value.LanguagesClientToServer.Size);
    result->LanguagesServerToClient = xl6SshMessageRange(input, value.LanguagesServerToClient.Data, value.LanguagesServerToClient.Size);
    result->FirstKexPacketFollows = value.FirstKexPacketFollows;
    return XSSH_OK;
}

static inline int xl6SshKexInitReadAll(const void* input, size_t length, XL6SshKexProposal* result)
{
    return xl6SshKexInitRead(input, length, NULL, result);
}

static inline int xl6SshKexNegotiate(
    const void* client, size_t clientSize, const XL6SshRange* clientRange,
    const void* server, size_t serverSize, const XL6SshRange* serverRange, XL6SshKexSelection* result)
{
    *result = (XL6SshKexSelection){0};
    xsshkexinit left, right;
    int code = xl6SshKexParse(client, clientSize, clientRange, &left);
    if (code != XSSH_OK) return code;
    code = xl6SshKexParse(server, serverSize, serverRange, &right);
    if (code != XSSH_OK) return code;
    xsshkexnegotiation value;
    code = xrtSshKexNegotiate(&left, &right, &value);
    if (code != XSSH_OK) return code;
    /* Matching uses the client list. An unused MAC has no backing bytes. */
    if (value.KexAlgorithm.Size)
        result->KexAlgorithm = xl6SshMessageRange(client, value.KexAlgorithm.Data, value.KexAlgorithm.Size);
    if (value.ServerHostKeyAlgorithm.Size)
        result->ServerHostKeyAlgorithm = xl6SshMessageRange(client, value.ServerHostKeyAlgorithm.Data, value.ServerHostKeyAlgorithm.Size);
    if (value.CipherClientToServer.Size)
        result->CipherClientToServer = xl6SshMessageRange(client, value.CipherClientToServer.Data, value.CipherClientToServer.Size);
    if (value.CipherServerToClient.Size)
        result->CipherServerToClient = xl6SshMessageRange(client, value.CipherServerToClient.Data, value.CipherServerToClient.Size);
    if (value.MacClientToServer.Size)
        result->MacClientToServer = xl6SshMessageRange(client, value.MacClientToServer.Data, value.MacClientToServer.Size);
    if (value.MacServerToClient.Size)
        result->MacServerToClient = xl6SshMessageRange(client, value.MacServerToClient.Data, value.MacServerToClient.Size);
    if (value.CompressionClientToServer.Size)
        result->CompressionClientToServer = xl6SshMessageRange(client, value.CompressionClientToServer.Data, value.CompressionClientToServer.Size);
    if (value.CompressionServerToClient.Size)
        result->CompressionServerToClient = xl6SshMessageRange(client, value.CompressionServerToClient.Data, value.CompressionServerToClient.Size);
    return XSSH_OK;
}

static inline int xl6SshKexNegotiateAll(
    const void* client, size_t clientSize, const void* server, size_t serverSize, XL6SshKexSelection* result)
{
    return xl6SshKexNegotiate(client, clientSize, NULL, server, serverSize, NULL, result);
}

static inline int xl6SshKexFeatures(
    const void* client, size_t clientSize, const XL6SshRange* clientRange,
    const void* server, size_t serverSize, const XL6SshRange* serverRange, uint32 role, bool initial, xsshkexfeatures* result)
{
    *result = (xsshkexfeatures){0};
    if (role != XSSH_ROLE_CLIENT && role != XSSH_ROLE_SERVER) return XSSH_ERROR_ARGUMENT;
    xsshkexinit left, right;
    int code = xl6SshKexParse(client, clientSize, clientRange, &left);
    if (code != XSSH_OK) return code;
    code = xl6SshKexParse(server, serverSize, serverRange, &right);
    if (code != XSSH_OK) return code;
    const bool localClient = role == XSSH_ROLE_CLIENT;
    return xrtSshKexFeatures(localClient ? &left : &right, localClient ? &right : &left,
                             (xsshrole)role, initial, result);
}

static inline int xl6SshKexFeaturesAll(
    const void* client, size_t clientSize, const void* server, size_t serverSize, uint32 role, bool initial, xsshkexfeatures* result)
{
    return xl6SshKexFeatures(client, clientSize, NULL, server, serverSize, NULL, role, initial, result);
}

static inline int xl6SshKexGuessSkip(
    const void* client, size_t clientSize, const XL6SshRange* clientRange,
    const void* server, size_t serverSize, const XL6SshRange* serverRange, uint32 role, bool* result)
{
    *result = (bool){0};
    if (role != XSSH_ROLE_CLIENT && role != XSSH_ROLE_SERVER) return XSSH_ERROR_ARGUMENT;
    xsshkexinit left, right;
    int code = xl6SshKexParse(client, clientSize, clientRange, &left);
    if (code != XSSH_OK) return code;
    code = xl6SshKexParse(server, serverSize, serverRange, &right);
    if (code != XSSH_OK) return code;
    xsshkexnegotiation value;
    code = xrtSshKexNegotiate(&left, &right, &value);
    if (code != XSSH_OK) return code;
    return xrtSshKexGuessSkip(role == XSSH_ROLE_CLIENT ? &right : &left, &value, result);
}

static inline int xl6SshKexGuessSkipAll(
    const void* client, size_t clientSize, const void* server, size_t serverSize, uint32 role, bool* result)
{
    return xl6SshKexGuessSkip(client, clientSize, NULL, server, serverSize, NULL, role, result);
}

#endif

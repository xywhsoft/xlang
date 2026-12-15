#include "xlang_xmail.h"
#include <stdio.h>
#include <string.h>

/* Each native call observes NULL, non-NULL zero capacity, one byte short,
 * and the exact capacity. Keep both canaries and distinguish binary lengths. */
#define STR_LIT(s) ((xstrview){s, sizeof(s) - 1})
#define BIN_LIT(s) ((xbytesview){(const unsigned char*)(s), sizeof(s) - 1})
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, #expr); return false; } } while (0)
#define OUTPUT dst, cap, &length
#define PROBE(text, expected, failure, domain, call) do { \
    size_t required = 0; \
    for (int step = 0; step < 4; ++step) { \
        char guard[256]; \
        memset(guard, '!', sizeof(guard)); \
        char* dst = step == 0 ? NULL : guard + 1; \
        size_t cap = step < 2 ? 0 : required + (text) - (step == 2); \
        size_t length = SIZE_MAX; \
        CHECK(!xrtGetError()); \
        int status = (call); \
        const xerror* reason = xrtGetError(); \
        if (step == 0) { required = length; CHECK(required == (expected)); } \
        CHECK(length == required); \
        if (step == 1 || step == 2) { \
            CHECK(status == (failure) && reason); \
            CHECK(xrtErrorKind(reason) == XERR_RANGE && xrtErrorDomain(reason)); \
            CHECK(strcmp(xrtErrorDomain(reason), (domain)) == 0); \
            bool core = strcmp((domain), "xrt.core") == 0; \
            CHECK(xrtErrorCode(reason) == (core ? 2 : 0)); \
            CHECK(xrtErrorMessage(reason) && strcmp(xrtErrorMessage(reason), \
                  core ? "index or range is out of bounds" : "value out of range") == 0); \
            xrtClearError(); \
        } else { CHECK(status == 1 && !reason); } \
        CHECK(guard[0] == '!'); \
        for (size_t i = step == 3 ? cap + 1 : 1; i < sizeof(guard); ++i) CHECK(guard[i] == '!'); \
        if (step == 3 && (text)) CHECK(dst[required] == 0); \
    } \
} while (0)

bool mailWriteMatrix(void)
{
    const xstrview params = STR_LIT("; name*=utf-8'en'caf%C3%A9.txt");
    xmailparamcursor cursor;
    xmailparamview param;
    xmailparaminfo info;
    xstrview charset, language;
    xmailmessageview message;
    xtime time;
    int offset;
    CHECK(xrtMailDateParse(STR_LIT("Tue, 02 Jan 2024 03:04:05 +0800"), XMAIL_DATE_STRICT, &time, &offset));
    xmailaddress address = {STR_LIT("Alice"), STR_LIT("alice@example.org")};
    CHECK(xrtMailParamCursorInit(&cursor, params));
    CHECK(xrtMailParamNext(&cursor, &param) == XMAIL_NEXT_ITEM);
    CHECK(xrtMailMessageParse(STR_LIT("Subject: A\r\n\r\nQQA=\r\n"), 0, 0, &message));

    PROBE(1, 4, 0, "xrt.mail", xrtMailCrlfWrite(STR_LIT("a\nb"), OUTPUT));
    PROBE(1, 4, 0, "xrt.mail", xrtMailCharsetToUtf8Write(STR_LIT("utf-8"), BIN_LIT("body"), OUTPUT));
    PROBE(1, 4, 0, "xrt.mail", xrtMailQpWrite("A\0", 2, 0, XMAIL_QP_BINARY, OUTPUT));
    PROBE(0, 2, 0, "xrt.mail", xrtMailQpDecodeWrite(STR_LIT("A=00"), XMAIL_QP_BINARY, OUTPUT));
    PROBE(1, 6, 0, "xrt.mail", xrtMailBase64Write("A", 1, 0, OUTPUT));
    PROBE(0, 2, 0, "xrt.core", xrtMailBase64DecodeWrite(STR_LIT("QQA=\r\n"), OUTPUT));
    PROBE(1, 3, 0, "xrt.mail", xrtMailHeaderUnfoldWrite(STR_LIT("A\r\n B"), OUTPUT));
    PROBE(1, 12, 0, "xrt.mail", xrtMailHeaderWrite(STR_LIT("Subject"), STR_LIT("A"), 0, OUTPUT));
    PROBE(1, 1, 0, "xrt.mail", xrtMailWordEncodeWrite(STR_LIT("A"), XMAIL_WORD_BASE64, OUTPUT));
    PROBE(1, 1, 0, "xrt.mail", xrtMailWordDecodeWrite(STR_LIT("=?UTF-8?B?QQ==?="), XMAIL_WORD_STRICT, OUTPUT));
    PROBE(1, 25, 0, "xrt.mail", xrtMailAddressWrite(address.Name, address.Address, XMAIL_WORD_Q, 0, OUTPUT));
    PROBE(1, 25, 0, "xrt.mail", xrtMailAddressListWrite(&address, 1, XMAIL_WORD_Q, 0, OUTPUT));
    PROBE(1, 31, 0, "xrt.mail", xrtMailDateWrite(time, offset, OUTPUT));
    PROBE(1, 46, 0, "xrt.mail", xrtMailMessageIdWrite(STR_LIT("example.org"), OUTPUT));
    PROBE(1, 44, 0, "xrt.mail", xrtMailBoundaryWrite(OUTPUT));
    PROBE(1, 9, 0, "xrt.mail", xrtMailParamDecodeWrite(&param, OUTPUT, &charset, &language));
    PROBE(1, 9, XMAIL_NEXT_ERROR, "xrt.mail", xrtMailParamFindWrite(params, STR_LIT("name"), OUTPUT, &info));
    PROBE(1, 15, 0, "xrt.mail",
          xrtMailParamWrite(STR_LIT("name"), STR_LIT("file.txt"), XMAIL_PARAM_ENCODING_AUTO, OUTPUT));
    PROBE(1, 12, 0, "xrt.mail", xrtMailMultipartMarkWrite(STR_LIT("Part"), XMAIL_MULTIPART_CLOSE, OUTPUT));
    PROBE(0, 8, 0, "xrt.mail", xrtMailDotWrite(STR_LIT(".A\r\n"), true, OUTPUT));
    PROBE(0, 4, 0, "xrt.mail", xrtMailDotDecodeWrite(STR_LIT("..A\r\n.\r\n"), true, OUTPUT));
    PROBE(0, 2, 0, "xrt.core", xrtMailMessageBodyWrite(&message, XMAIL_TRANSFER_BASE64, 0, OUTPUT));
    CHECK(charset.Size == 5 && memcmp(charset.Data, "utf-8", 5) == 0);
    CHECK(language.Size == 2 && memcmp(language.Data, "en", 2) == 0);
    CHECK(info.Extended && !info.Continued && info.Sections == 1);
    CHECK(info.Charset.Data == charset.Data && info.Language.Data == language.Data);
    size_t length = SIZE_MAX;
    CHECK(xrtMailParamFindWrite(params, STR_LIT("missing"), NULL, 0, &length, &info) == XMAIL_NEXT_END);
    CHECK(!xrtGetError());
    char tiny[2] = {'!', '!'};
    CHECK(xrtMailBase64Write(NULL, 0, 0, tiny, 1, &length) && !length && !tiny[0] && tiny[1] == '!');
    CHECK(xrtMailBase64DecodeWrite(STR_LIT(""), tiny + 1, 0, &length) && !length && tiny[1] == '!');
    CHECK(xrtMailMessageBodyWrite(&message, XMAIL_TRANSFER_BASE64, 0, tiny, 2, &length));
    CHECK(length == 2 && tiny[0] == 'A' && !tiny[1]);
    return !xrtGetError();
}

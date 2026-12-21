#ifndef XL_EXAMPLE_REDIS_RESP_H
#define XL_EXAMPLE_REDIS_RESP_H

#define XRT_MODULE_ALL
#include "xrt.h"
#define XREDIS_MODULE_XREDIS_COMMAND
#define XREDIS_MODULE_XREDIS_READER
#define XREDIS_MODULE_XREDIS_REPLY
#define XREDIS_IMPLEMENTATION
#include "../../../extlibs/xredis/vendor/xredis.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(expr) do { if (!(expr)) { \
    fprintf(stderr, "Redis example failed at line %d: %s\n", __LINE__, #expr); \
    exit(1); \
} } while (0)

#define LITERAL(s) ((xbytesview){(cbytes)(s), sizeof(s) - 1})

static xredisreplyreader* new_reader(void)
{
    xredisreplyreaderconfig config;
    xredisreplyreader* reader;
    REQUIRE(xredisReplyReaderConfigInit(&config));
    config.Reader.Protocol = XREDIS_RESP2;
    config.Reader.MaxValues = 100000;
    REQUIRE(xredisReplyReaderCreate(&config, &reader));
    return reader;
}

/* One reply at a time. The reader copies the data into an owned reply. */
static xredisreply* feed(xredisreplyreader* reader, xbytesview input)
{
    size_t used;
    xredisreply* result = NULL;
    xredisreplystatus status = xredisReplyReaderFeed(reader, input, &used, &result);
    REQUIRE(status == XREDIS_REPLY_READY || status == XREDIS_REPLY_MORE);
    REQUIRE(used == input.Size);
    return result;
}

/* Views of a node remain valid until the reply is released. */
static xredisreplyvalue root_value(xredisreply* reply)
{
    xredisreplyinfo info = {sizeof(xredisreplyinfo)};
    xredisreplyvalue value;
    REQUIRE(reply && xredisReplyInfo(reply, &info));
    REQUIRE(xredisReplyGet(reply, info.Root, &value));
    return value;
}

#endif

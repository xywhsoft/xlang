/* Run against a disposable loopback fixture. Set REDIS_LIVE_PORT explicitly.
 * REDIS_LIVE_PREFIX and REDIS_LIVE_PASSWORD work as in redis_live.xl. */
#include "redis_resp.h"

static xbytesview text(const char* word)
{
    return (xbytesview){(cbytes)word, strlen(word)};
}

/* This example sends the next request only after checking the previous reply. */
static void command(xnetstream* stream, xredisreplyreader* reader,
    const char* verb, const char* key, const char* argument,
    xredisreplytype type, const char* expected, int64 integer)
{
    xbytesview args[3];
    size_t count = 0;
    args[count++] = text(verb);
    if (key) args[count++] = text(key);
    if (argument) args[count++] = text(argument);
    uint8 wire[4096];
    size_t size;
    REQUIRE(xredisCommandWrite(wire, sizeof(wire), args, count, &size));
    REQUIRE(xrtNetStreamSend(stream, wire, size) == XNET_RESULT_OK);

    xredisreply* reply = NULL;
    while (!reply) {
        xnetbytes* bytes = xrtNetStreamRecv(stream, 4096, 3000, NULL);
        REQUIRE(bytes != NULL);
        xbytesview chunk = xrtNetBytesView(bytes);
        REQUIRE(chunk.Size > 0);
        reply = feed(reader, chunk);
        xrtNetBytesDestroy(bytes);
    }
    xredisreplyvalue result = root_value(reply);
    REQUIRE(result.Type == type && !(result.Flags & XREDIS_REPLY_NULL_VALUE));
    if (type == XREDIS_REPLY_INTEGER) {
        REQUIRE(result.Integer == integer);
    } else {
        REQUIRE(result.Data.Size == strlen(expected));
        REQUIRE(memcmp(result.Data.Data, expected, result.Data.Size) == 0);
    }
    xredisReplyRelease(reply);
}

int main(void)
{
    const char* port = getenv("REDIS_LIVE_PORT");
    if (!port || !*port) {
        fputs("Set REDIS_LIVE_PORT to the port of a disposable local Redis instance.\n", stderr);
        return 2;
    }
    char* end;
    long number = strtol(port, &end, 10);
    REQUIRE(*end == '\0' && number > 0 && number <= 65535);
    const char* prefix = getenv("REDIS_LIVE_PREFIX");
    if (!prefix) prefix = "xlang:example";
    char key[512], counter[512];
    REQUIRE(strlen(prefix) + sizeof(":counter") <= sizeof(counter));
    snprintf(key, sizeof(key), "%s:live", prefix);
    snprintf(counter, sizeof(counter), "%s:counter", prefix);

    xnetengineconfig config;
    xnetstreamconfig settings;
    xnetaddr address;
    xrtNetEngineConfigInit(&config);
    config.Workers = 1;
    xnetengine* engine = xrtNetEngineCreate(&config);
    REQUIRE(engine && xrtNetEngineStart(engine));
    xrtNetStreamConfigInit(&settings);
    REQUIRE(xrtNetAddrLoopback(&address, XNET_FAMILY_IPV4, (uint16)number));
    xnetstream* stream = xrtNetStreamConnect(engine, &address, 0, &settings, NULL, NULL);
    REQUIRE(stream && xrtNetStreamWait(stream, XNET_STREAM_WAIT_OPEN, 3000, NULL));

    xredisreplyreader* reader = new_reader();
    const char* password = getenv("REDIS_LIVE_PASSWORD");
    if (password && *password)
        command(stream, reader, "AUTH", password, NULL, XREDIS_REPLY_SIMPLE_STRING, "OK", 0);
    command(stream, reader, "PING", NULL, NULL, XREDIS_REPLY_SIMPLE_STRING, "PONG", 0);
    puts("PING: PONG");
    command(stream, reader, "SET", key, "hello", XREDIS_REPLY_SIMPLE_STRING, "OK", 0);
    command(stream, reader, "GET", key, NULL, XREDIS_REPLY_BULK_STRING, "hello", 0);
    puts("GET: hello");
    command(stream, reader, "SET", counter, "0", XREDIS_REPLY_SIMPLE_STRING, "OK", 0);
    command(stream, reader, "EXISTS", counter, NULL, XREDIS_REPLY_INTEGER, NULL, 1);
    puts("EXISTS: 1");
    command(stream, reader, "INCR", counter, NULL, XREDIS_REPLY_INTEGER, NULL, 1);
    puts("INCR: 1");
    command(stream, reader, "DEL", counter, NULL, XREDIS_REPLY_INTEGER, NULL, 1);
    command(stream, reader, "EXISTS", counter, NULL, XREDIS_REPLY_INTEGER, NULL, 0);
    puts("EXISTS after DEL: 0");
    command(stream, reader, "DEL", key, NULL, XREDIS_REPLY_INTEGER, NULL, 1);

    xredisReplyReaderDestroy(reader);
    REQUIRE(xrtNetStreamClose(stream));
    xrtNetStreamDestroy(stream);
    for (int i = 0; ; ++i) {
        xnetenginestats stats;
        REQUIRE(xrtNetEngineStats(engine, &stats));
        if (!stats.LiveObjects) break;
        REQUIRE(i < 5000);
        xrtSleep(1);
    }
    REQUIRE(xrtNetEngineStop(engine) && xrtNetEngineDestroy(engine));
    return 0;
}

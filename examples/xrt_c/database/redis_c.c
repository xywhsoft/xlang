/* Run next to redis.xl with xl run redis_c.c. No server is needed. */
#include "redis_resp.h"

int main(void)
{
    uint8 wire[256];
    size_t size;
    xbytesview args[] = {LITERAL("SET"), LITERAL("a\0b"), LITERAL("hello")};
    REQUIRE(xredisCommandWrite(wire, sizeof(wire), args, 3, &size));
    printf("encoded bytes: %u\n", (unsigned)size);

    /* RESP lengths count bytes, including NULs and multi-byte UTF-8. */
    xbytesview utf8[] = {LITERAL("你好abcd")};
    xbytesview expected = LITERAL("*1\r\n$10\r\n你好abcd\r\n");
    REQUIRE(xredisCommandWrite(wire, sizeof(wire), utf8, 1, &size));
    REQUIRE(size == expected.Size && memcmp(wire, expected.Data, size) == 0);

    xredisreplyreader* reader = new_reader();
    xredisreply* reply = feed(reader, LITERAL("$3\r\na\0b\r\n"));
    xredisreplyvalue value = root_value(reply);
    REQUIRE(value.Type == XREDIS_REPLY_BULK_STRING && value.Data.Size == 3);
    REQUIRE(memcmp(value.Data.Data, "a\0b", 3) == 0);
    printf("bulk value bytes: %u\n", (unsigned)value.Data.Size);
    xredisReplyRelease(reply);

    reply = feed(reader, LITERAL("*2\r\n$3\r\none\r\n$3\r\ntwo\r\n"));
    value = root_value(reply);
    REQUIRE(value.Type == XREDIS_REPLY_ARRAY);
    printf("array reply: %u items\n", (unsigned)value.ChildCount);
    xredisReplyRelease(reply);

    xbytesview binary[] = {LITERAL("SET"), LITERAL("k"), LITERAL("\0\xff" "A")};
    REQUIRE(xredisCommandWrite(wire, sizeof(wire), binary, 3, &size));
    printf("binary request bytes: %u\n", (unsigned)size);
    REQUIRE(!feed(reader, LITERAL("$3\r\na\xff" "b")));
    reply = feed(reader, LITERAL("\r\n"));
    value = root_value(reply);
    REQUIRE(value.Data.Size == 3 && memcmp(value.Data.Data, "a\xff" "b", 3) == 0);
    xredisReplyRelease(reply);
    puts("binary decode: true");

    /* The array itself uses one of the 100000 available nodes. */
    REQUIRE(!feed(reader, LITERAL("*99999\r\n")));
    REQUIRE(xredisReplyReaderReset(reader));
    size_t used;
    REQUIRE(xredisReplyReaderFeed(reader, LITERAL("*100000\r\n"), &used, &reply) == XREDIS_REPLY_ERROR);
    xredisReplyReaderDestroy(reader);
    puts("redis C/XL example: PASS");
    return 0;
}

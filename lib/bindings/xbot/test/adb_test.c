/* Self-hosting fake adb: no real adb or device is ever contacted.
 * Example (Windows MinGW; XRT checkout at D:/GIT/xrt):
 * gcc -std=c11 -DXRT_MODULE_PROCESS_RUN -ID:/GIT/xrt/single -Ilib/bindings/xbot/include \
 *   lib/bindings/xbot/native/xbot_adb.c lib/bindings/xbot/test/adb_test.c \
 *   build/tmp/xbot-xrt-impl.c -o build/tmp/xbot-adb-test.exe -lws2_32 -lbcrypt -lcrypt32 -ladvapi32
 * xbot-xrt-impl.c contains: #define XRT_IMPLEMENTATION followed by #include <xrt.h>
 */
#include "xbot_adb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#endif

#define REQUIRE(expr) do { if (!(expr)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); exit(1); } } while (0)
static const unsigned char png[] = {0x89,'P','N','G',13,10,26,10,0,1,2,255};

static int fake(int argc, char **argv)
{
    int i;
#if defined(_WIN32)
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    if (argc < 5 || strcmp(argv[1], "-s")) return 90;
    if (!strcmp(argv[3], "shell") && argc == 8 &&
        !strcmp(argv[4], "settings") && !strcmp(argv[5], "get") &&
        !strcmp(argv[6], "secure") && !strcmp(argv[7], "default_input_method")) {
        if (!strcmp(argv[2], "queryfail")) return 7;
        if (!strcmp(argv[2], "mismatch")) fputs("another/.Ime\n", stdout);
        else fputs("com.android.adbkeyboard/.AdbIME\r\n", stdout);
        return 0;
    }
    if (!strcmp(argv[2], "timeout") || !strcmp(argv[2], "utf8timeout")) {
        fputs("executed-once", stdout); fflush(stdout);
        /* Leave time for a slow Windows process launch before the timeout.
         * The fake action must still be pending when the caller stops it. */
        xrtSleep(15000);
        return 0;
    }
    if (!strcmp(argv[2], "fail")) { fputs("adb failed", stderr); return 7; }
    if (!strcmp(argv[2], "badpng")) { fputs("not png", stdout); return 0; }
    if (!strcmp(argv[2], "overflow")) {
        char block[1024]; memset(block, 'e', sizeof(block));
        for (i = 0; i < 2048; ++i) fwrite(block, 1, sizeof(block), stderr);
        return 0;
    }
    if (!strcmp(argv[2], "flood")) {
        char block[1024]; memset(block, 'e', sizeof(block));
        for (i = 0; i < 256; ++i) fwrite(block, 1, sizeof(block), stderr);
        for (i = 0; i < 256; ++i) fwrite(block, 1, sizeof(block), stdout);
        return 0;
    }
    if (!strcmp(argv[3], "exec-out")) {
        if (argc != 6 || strcmp(argv[4], "screencap") || strcmp(argv[5], "-p")) return 91;
        fwrite(png, 1, sizeof(png), stdout); return 0;
    }
    for (i = 1; i < argc; ++i) printf("[%s]", argv[i]);
    return 0;
}

static void check_output(xbot_adb_result *r, const char *s)
{
    REQUIRE(r->process.StdoutSize == strlen(s));
    REQUIRE(!memcmp(r->process.Stdout, s, strlen(s)));
    xbot_adb_result_unit(r);
}

int main(int argc, char **argv)
{
    xbot_adb_device d;
    xbot_adb_result r;
    if (argc > 1 && !strcmp(argv[1], "-s")) return fake(argc, argv);
    d.adb_path = argv[0]; d.serial = "abc ;$() quote\" slash\\"; d.timeout_ms = 5000;
    REQUIRE(xbot_adb_screenshot(&d, &r) == XBOT_ADB_OK);
    REQUIRE(r.process.StdoutSize == sizeof(png) && !memcmp(r.process.Stdout, png, sizeof(png)));
    xbot_adb_result_unit(&r);
    REQUIRE(xbot_adb_tap(&d, 12, 34, &r) == XBOT_ADB_OK);
    check_output(&r, "[-s][abc ;$() quote\" slash\\][shell][input][tap][12][34]");
    REQUIRE(xbot_adb_swipe(&d, 1, 2, 3, 4, 50, &r) == XBOT_ADB_OK);
    check_output(&r, "[-s][abc ;$() quote\" slash\\][shell][input][swipe][1][2][3][4][50]");
    REQUIRE(xbot_adb_key(&d, 66, &r) == XBOT_ADB_OK);
    check_output(&r, "[-s][abc ;$() quote\" slash\\][shell][input][keyevent][66]");
    REQUIRE(xbot_adb_text(&d, "hello world-1", &r) == XBOT_ADB_OK);
    check_output(&r, "[-s][abc ;$() quote\" slash\\][shell][input][text][hello%sworld-1]");
    REQUIRE(xbot_adb_text(&d, "x;reboot", &r) == XBOT_ADB_ARGUMENT); xbot_adb_result_unit(&r);
    REQUIRE(xbot_adb_text(&d, "%s", &r) == XBOT_ADB_ARGUMENT); xbot_adb_result_unit(&r);
    REQUIRE(xbot_adb_text_utf8(&d, "com.android.adbkeyboard/.AdbIME", "\xe4\xbd\xa0\xe5\xa5\xbd \xf0\x9f\x98\x80;$(x)\n", &r) == XBOT_ADB_OK);
    check_output(&r, "[-s][abc ;$() quote\" slash\\][shell][am][broadcast][-p][com.android.adbkeyboard][-a][ADB_INPUT_B64][--es][msg][5L2g5aW9IPCfmIA7JCh4KQo=]");
    REQUIRE(xbot_adb_text_utf8(&d, "com.android.adbkeyboard/.AdbIME", "f", &r) == XBOT_ADB_OK);
    check_output(&r, "[-s][abc ;$() quote\" slash\\][shell][am][broadcast][-p][com.android.adbkeyboard][-a][ADB_INPUT_B64][--es][msg][Zg==]");
    REQUIRE(xbot_adb_text_utf8(&d, "com.android.adbkeyboard/.AdbIME", "fo", &r) == XBOT_ADB_OK);
    check_output(&r, "[-s][abc ;$() quote\" slash\\][shell][am][broadcast][-p][com.android.adbkeyboard][-a][ADB_INPUT_B64][--es][msg][Zm8=]");
    REQUIRE(xbot_adb_text_utf8(&d, NULL, "test", &r) == XBOT_ADB_ARGUMENT); xbot_adb_result_unit(&r);
    REQUIRE(xbot_adb_text_utf8(&d, "com.android.adbkeyboard/.AdbIME;reboot", "test", &r) == XBOT_ADB_ARGUMENT); xbot_adb_result_unit(&r);
    REQUIRE(xbot_adb_text_utf8(&d, "com.android.adbkeyboard/.AdbIME", "\xc0\x80", &r) == XBOT_ADB_ARGUMENT); xbot_adb_result_unit(&r);
    REQUIRE(xbot_adb_text_utf8(&d, "com.android.adbkeyboard/.AdbIME", "\xed\xa0\x80", &r) == XBOT_ADB_ARGUMENT); xbot_adb_result_unit(&r);
    REQUIRE(xbot_adb_text_utf8(&d, "com.android.adbkeyboard/.AdbIME", "\xf4\x90\x80\x80", &r) == XBOT_ADB_ARGUMENT); xbot_adb_result_unit(&r);
    REQUIRE(xbot_adb_text_utf8(&d, "com.android.adbkeyboard/.AdbIME", "\xe4\xbd", &r) == XBOT_ADB_ARGUMENT); xbot_adb_result_unit(&r);
    { char text[4098]; memset(text, 'a', sizeof(text)); text[4096] = 0;
      REQUIRE(xbot_adb_text_utf8(&d, "com.android.adbkeyboard/.AdbIME", text, &r) == XBOT_ADB_OK); xbot_adb_result_unit(&r);
      text[4096] = 'a'; text[4097] = 0;
      REQUIRE(xbot_adb_text_utf8(&d, "com.android.adbkeyboard/.AdbIME", text, &r) == XBOT_ADB_ARGUMENT); xbot_adb_result_unit(&r); }
    d.serial = "mismatch";
    REQUIRE(xbot_adb_text_utf8(&d, "com.android.adbkeyboard/.AdbIME", "hello", &r) == XBOT_ADB_IME_MISMATCH); check_output(&r, "another/.Ime\n");
    d.serial = "queryfail";
    REQUIRE(xbot_adb_text_utf8(&d, "com.android.adbkeyboard/.AdbIME", "hello", &r) == XBOT_ADB_EXIT_ERROR); xbot_adb_result_unit(&r);
    d.serial = "utf8timeout"; d.timeout_ms = 3000;
    REQUIRE(xbot_adb_text_utf8(&d, "com.android.adbkeyboard/.AdbIME", "hello", &r) == XBOT_ADB_TIMEOUT); check_output(&r, "executed-once");
    d.serial = "abc ;$() quote\" slash\\"; d.timeout_ms = 5000;
    REQUIRE(xbot_adb_tap(&d, -1, 0, &r) == XBOT_ADB_ARGUMENT); xbot_adb_result_unit(&r);
    REQUIRE(xbot_adb_swipe(&d, 0, 0, 1, 1, 0, &r) == XBOT_ADB_ARGUMENT); xbot_adb_result_unit(&r);
    d.serial = ""; REQUIRE(xbot_adb_key(&d, 1, &r) == XBOT_ADB_ARGUMENT); xbot_adb_result_unit(&r);
    d.serial = "fail"; REQUIRE(xbot_adb_key(&d, 1, &r) == XBOT_ADB_EXIT_ERROR);
    REQUIRE(r.process.Status.Code == 7 && r.process.StderrSize == 10); xbot_adb_result_unit(&r);
    d.serial = "badpng"; REQUIRE(xbot_adb_screenshot(&d, &r) == XBOT_ADB_BAD_IMAGE); xbot_adb_result_unit(&r);
    d.serial = "flood"; REQUIRE(xbot_adb_key(&d, 1, &r) == XBOT_ADB_OK);
    REQUIRE(r.process.StdoutSize == 256u * 1024u && r.process.StderrSize == 256u * 1024u); xbot_adb_result_unit(&r);
    d.serial = "overflow"; REQUIRE(xbot_adb_key(&d, 1, &r) == XBOT_ADB_PROCESS_ERROR);
    xbot_adb_result_unit(&r);
    d.serial = "timeout"; d.timeout_ms = 3000;
    REQUIRE(xbot_adb_tap(&d, 1, 2, &r) == XBOT_ADB_TIMEOUT);
    check_output(&r, "executed-once");
    d.adb_path = "no-such-xbot-adb-executable";
    REQUIRE(xbot_adb_key(&d, 1, &r) == XBOT_ADB_PROCESS_ERROR); xbot_adb_result_unit(&r);
    puts("adb backend mock tests passed");
    return 0;
}

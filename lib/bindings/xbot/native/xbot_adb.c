#include "xbot_adb.h"
#include <stdio.h>
#include <string.h>

#define XBOT_ADB_STDOUT_LIMIT (16u * 1024u * 1024u)
#define XBOT_ADB_STDERR_LIMIT (1024u * 1024u)
#define XBOT_ADB_TEXT_LIMIT 4096u

void xbot_adb_result_unit(xbot_adb_result *result)
{
    if (!result) return;
    xrtProcessResultUnit(&result->process);
    memset(result, 0, sizeof(*result));
}

static xbot_adb_status invalid(xbot_adb_result *result)
{
    if (result) {
        memset(result, 0, sizeof(*result));
        result->status = XBOT_ADB_ARGUMENT;
    }
    return XBOT_ADB_ARGUMENT;
}

static xbot_adb_status run(const xbot_adb_device *device, xbot_adb_result *result,
                           const char *const *command, size_t count, int screenshot)
{
    const char *args[12];
    xprocessconfig config;
    xprocessrunoptions options;
    size_t i;
    static const unsigned char png[] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    if (!result) return XBOT_ADB_ARGUMENT;
    memset(result, 0, sizeof(*result));
    if (!device || !device->adb_path || !*device->adb_path ||
        !device->serial || !*device->serial || device->timeout_ms <= 0 || count > 10)
        return invalid(result);
    args[0] = "-s";
    args[1] = device->serial;
    for (i = 0; i < count; ++i) args[i + 2] = command[i];
    if (!xrtProcessConfigInit(&config) || !xrtProcessRunOptionsInit(&options)) {
        result->status = XBOT_ADB_PROCESS_ERROR;
        return result->status;
    }
    config.Target = XPROCESS_EXEC;
    config.Program = device->adb_path;
    config.Args = args;
    config.ArgCount = count + 2;
    config.Stdin.Mode = XPROCESS_IO_NULL;
    config.HideWindow = true;
    options.Timeout = device->timeout_ms;
    options.StdoutLimit = XBOT_ADB_STDOUT_LIMIT;
    options.StderrLimit = XBOT_ADB_STDERR_LIMIT;
    options.Overflow = XPROCESS_OVERFLOW_ERROR;
    if (!xrtProcessRun(&config, &options, &result->process))
        result->status = XBOT_ADB_PROCESS_ERROR;
    else if (result->process.Wait == XWAIT_TIMEOUT)
        result->status = XBOT_ADB_TIMEOUT;
    else if (!xrtProcessResultSuccess(&result->process))
        result->status = XBOT_ADB_EXIT_ERROR;
    else if (screenshot && (result->process.StdoutSize < sizeof(png) ||
             memcmp(result->process.Stdout, png, sizeof(png)) != 0))
        result->status = XBOT_ADB_BAD_IMAGE;
    else result->status = XBOT_ADB_OK;
    return result->status;
}

xbot_adb_status xbot_adb_screenshot(const xbot_adb_device *d, xbot_adb_result *r)
{
    const char *args[] = {"exec-out", "screencap", "-p"};
    return run(d, r, args, 3, 1);
}

xbot_adb_status xbot_adb_tap(const xbot_adb_device *d, int x, int y, xbot_adb_result *r)
{
    char a[32], b[32];
    const char *args[] = {"shell", "input", "tap", a, b};
    if (x < 0 || y < 0) return invalid(r);
    snprintf(a, sizeof(a), "%d", x); snprintf(b, sizeof(b), "%d", y);
    return run(d, r, args, 5, 0);
}

xbot_adb_status xbot_adb_swipe(const xbot_adb_device *d, int x1, int y1, int x2, int y2, int ms, xbot_adb_result *r)
{
    char a[32], b[32], c[32], e[32], f[32];
    const char *args[] = {"shell", "input", "swipe", a, b, c, e, f};
    if (x1 < 0 || y1 < 0 || x2 < 0 || y2 < 0 || ms <= 0) return invalid(r);
    snprintf(a, sizeof(a), "%d", x1); snprintf(b, sizeof(b), "%d", y1);
    snprintf(c, sizeof(c), "%d", x2); snprintf(e, sizeof(e), "%d", y2);
    snprintf(f, sizeof(f), "%d", ms);
    return run(d, r, args, 8, 0);
}

xbot_adb_status xbot_adb_key(const xbot_adb_device *d, int keycode, xbot_adb_result *r)
{
    char code[32];
    const char *args[] = {"shell", "input", "keyevent", code};
    if (keycode < 0) return invalid(r);
    snprintf(code, sizeof(code), "%d", keycode);
    return run(d, r, args, 4, 0);
}

xbot_adb_status xbot_adb_text(const xbot_adb_device *d, const char *text, xbot_adb_result *r)
{
    char encoded[XBOT_ADB_TEXT_LIMIT * 2u + 1u];
    size_t i = 0, n = 0;
    const char *args[] = {"shell", "input", "text", encoded};
    if (!text || !*text) return invalid(r);
    while (text[i]) {
        unsigned char ch = (unsigned char)text[i++];
        if (i > XBOT_ADB_TEXT_LIMIT) return invalid(r);
        if (ch == ' ') { encoded[n++] = '%'; encoded[n++] = 's'; }
        else if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                 (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '.' || ch == ',')
            encoded[n++] = (char)ch;
        else return invalid(r);
    }
    encoded[n] = 0;
    return run(d, r, args, 4, 0);
}

/* Android shell arguments must remain safe after adb joins them into a shell
 * command. Restrict the component to Android identifier characters. */
static int ime_package(const char *ime, char *package, size_t capacity)
{
    size_t i = 0, slash = 0, component = 0;
    int dots = 0, segment_start = 1;
    unsigned char c;
    if (!ime) return 0;
    while ((c = (unsigned char)ime[i]) != 0) {
        if (i >= 255) return 0;
        if (c == '/') {
            if (slash || segment_start || !dots || i + 1 >= capacity) return 0;
            slash = i; component = i + 1; segment_start = 1;
        } else if (c == '.') {
            /* A leading dot is legal in the class part only. */
            if (segment_start && (!slash || i != component)) return 0;
            if (!slash) ++dots;
            segment_start = 1;
        } else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                   c == '_' || c == '$' || (c >= '0' && c <= '9' && !segment_start)) {
            /* '$' is meaningful to Android class names but not shell-safe. */
            if (c == '$') return 0;
            segment_start = 0;
        } else return 0;
        ++i;
    }
    if (!slash || segment_start) return 0;
    memcpy(package, ime, slash);
    package[slash] = 0;
    return 1;
}

static int utf8_length(const char *text, size_t *length)
{
    size_t n = 0;
    xstrview view;
    if (!text || !*text) return 0;
    while (n <= XBOT_ADB_TEXT_LIMIT && text[n]) ++n;
    if (n > XBOT_ADB_TEXT_LIMIT) return 0;
    view.Data = text; view.Size = n;
    if (!xrtUtf8Valid(view, NULL)) return 0;
    *length = n;
    return 1;
}

xbot_adb_status xbot_adb_text_utf8(const xbot_adb_device *d, const char *ime,
                                   const char *text, xbot_adb_result *r)
{
    char package[256], encoded[((XBOT_ADB_TEXT_LIMIT + 2u) / 3u) * 4u + 1u];
    const char *query[] = {"shell", "settings", "get", "secure", "default_input_method"};
    const char *broadcast[] = {"shell", "am", "broadcast", "-p", package, "-a",
                               "ADB_INPUT_B64", "--es", "msg", encoded};
    size_t len, n = 0, start, end;
    xbot_adb_status status;
    if (!r) return XBOT_ADB_ARGUMENT;
    if (!ime_package(ime, package, sizeof(package)) || !utf8_length(text, &len)) return invalid(r);
    if (!xrtBase64Encode(text, len, encoded, sizeof(encoded), &n, NULL)) return invalid(r);
    status = run(d, r, query, 5, 0);
    if (status != XBOT_ADB_OK) return status;
    start = 0; end = r->process.StdoutSize;
    while (start < end && (r->process.Stdout[start] == ' ' || r->process.Stdout[start] == '\t' ||
                           r->process.Stdout[start] == '\r' || r->process.Stdout[start] == '\n')) ++start;
    while (end > start && (r->process.Stdout[end - 1] == ' ' || r->process.Stdout[end - 1] == '\t' ||
                           r->process.Stdout[end - 1] == '\r' || r->process.Stdout[end - 1] == '\n')) --end;
    if (end - start != strlen(ime) || memcmp(r->process.Stdout + start, ime, end - start)) {
        r->status = XBOT_ADB_IME_MISMATCH;
        return r->status;
    }
    xbot_adb_result_unit(r);
    return run(d, r, broadcast, 10, 0);
}

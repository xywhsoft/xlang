#include "xl6_process_config.h"

/* Keep the config, options and result records on the stack. Use the same pipes
 * and bounded stdout/stderr capture as ProcessCommand.run, even when callers
 * only need the exit status. */
static bool runShell(xstrview command, int64_t timeoutMs, int64_t size, xprocessresult* result)
{
    xprocessconfig config;
    if (!xrtProcessConfigInit(&config)) return false;
    XL6_PROCESS_CONFIG_PIPES(config);
    config.Target = XPROCESS_SHELL;
    config.Command = xl6ProcessCString(command, size, true);
    if (!config.Command) return false;

    bool ok = false;
    xprocessrunoptions options;
    if (timeoutMs < -1) {
        xrtSetErrorKind(XERR_RANGE);
    } else if (xrtProcessRunOptionsInit(&options)) {
        options.Timeout = timeoutMs;
        ok = xrtProcessRun(&config, &options, result);
    }
    xl6ProcessConfigUnit(&config);
    return ok;
}

xstrview xl6ProcessExecV1(xstrview command, int64_t timeoutMs, int64_t size)
{
    xprocessresult result = {0};
    xstrview text = xl6TextFailure;
    if (runShell(command, timeoutMs, size, &result)) {
        xstrview output = {(const char*)result.Stdout, result.StdoutSize};
        if (xl6TextSelect(&output, -1)) text = xl6TextCopy(output);
    }
    xrtProcessResultUnit(&result);
    return text;
}

bool xl6ProcessSuccessV1(xstrview command, int64_t timeoutMs, int64_t size)
{
    xprocessresult result = {0};
    bool success = runShell(command, timeoutMs, size, &result) && xrtProcessResultSuccess(&result);
    xrtProcessResultUnit(&result);
    return success;
}

int64_t xl6ProcessExitCodeV1(xstrview command, int64_t timeoutMs, int64_t size)
{
    xprocessresult result = {0};
    int64_t code = 0;
    if (runShell(command, timeoutMs, size, &result)) {
        if (result.Status.Kind == XPROCESS_EXIT_CODE) code = result.Status.Code;
        else xrtSetErrorKind(XERR_STATE);
    }
    xrtProcessResultUnit(&result);
    return code;
}

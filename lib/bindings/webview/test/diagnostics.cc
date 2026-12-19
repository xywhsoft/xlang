// Compile separately with the same SDK and platform libraries as the runtime.
#include "../native/webview_runtime.cc"
#include <cassert>
#include <cstdio>

struct capture {
    std::vector<std::pair<int, std::string>> details;
    bool stop = false;
};

static int record(void *data, void *context)
{
    auto &out = *static_cast<capture *>(context);
    const auto &d = *static_cast<const xl_webview_detail *>(data);
    out.details.emplace_back(d.code, d.message);
    return out.stop ? -1 : 0;
}

int main()
{
    capture out;
    {
        auto inner = std::make_exception_ptr(std::runtime_error("platform"));
        auto middle = std::make_exception_ptr(webview::exception(WEBVIEW_ERROR_INVALID_STATE, "host", inner));
        auto top = std::make_exception_ptr(webview::exception(WEBVIEW_ERROR_CANCELED, "browser", middle));
        report_exception(top, record, &out);
    }
    assert(out.details.size() == 3);
    assert(out.details[0].first == WEBVIEW_ERROR_CANCELED && out.details[0].second == "browser");
    assert(out.details[1].first == WEBVIEW_ERROR_INVALID_STATE && out.details[1].second == "host");
    assert(out.details[2].first == WEBVIEW_ERROR_UNSPECIFIED && out.details[2].second == "platform");
    out.stop = true;
    auto nested = std::make_exception_ptr(webview::exception(WEBVIEW_ERROR_MISSING_DEPENDENCY, "runtime",
                                                            std::make_exception_ptr(3)));
    report_exception(nested, record, &out);
    assert(out.details.size() == 4 && out.details.back().first == WEBVIEW_ERROR_MISSING_DEPENDENCY);
    report_exception(std::make_exception_ptr(7), record, &out);
    assert(out.details.size() == 5 && out.details.back().first == WEBVIEW_ERROR_UNSPECIFIED);
    std::puts("WebView diagnostic causes and cancellation ok");
}

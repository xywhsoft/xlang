struct JiebaInput {
    // Keep the buffer alive until the ifstream used by HMMModel is destroyed.
    std::stringbuf buffer{std::ios::in};
    std::ifstream stream;
    std::string line;
    std::string partial;
    bool chunks = false;
};

XL_EXPORT void *xl_jieba_input_buffer(xbytesview source, int chunks)
{
    if ((source.Size && !source.Data) || (chunks && source.Size)) return nullptr;
    return read_result<JiebaInput>([&](JiebaInput &input) {
        if (source.Size)
            input.buffer.str(std::string(reinterpret_cast<const char *>(source.Data), source.Size));
        static_cast<std::istream &>(input.stream).rdbuf(&input.buffer);
        input.chunks = chunks != 0;
    });
}

// Do not let getline or the model parser see half a line. Each accepted
// block replaces the exhausted part of the stream. Keep only the unfinished
// suffix between calls, even if a multibyte character crosses a boundary.
XL_EXPORT int xl_jieba_input_feed(void *handle, xbytesview source, int finished)
{
    auto &input = *static_cast<JiebaInput *>(handle);
    if (!input.chunks || !input.stream.eof() || (source.Size && !source.Data)) return 0;
    try {
        if (finished) {
            if (source.Size) return 0;
            input.buffer.str(input.partial);
            input.partial.clear();
            input.stream.clear();
            input.chunks = false;
            return 1;
        }
        if (!source.Size) return 0;
        const char *data = reinterpret_cast<const char *>(source.Data);
        size_t split = source.Size;
        while (split && data[split - 1] != '\n') --split;
        if (!split) {
            input.partial.append(data, source.Size);
            return 1;
        }
        std::string suffix(data + split, source.Size - split);
        std::string ready(input.partial);
        ready.append(data, split);
        input.buffer.str(ready);
        input.stream.clear();
        input.partial.swap(suffix);
        return 1;
    } catch (...) {
        return 0;
    }
}

XL_EXPORT void *xl_jieba_input_open(const char *path)
{
    return read_result<JiebaInput>([&](JiebaInput &input) {
        cppjieba::OpenInputFile(input.stream, path);
        if (!input.stream.is_open()) throw DictionaryError();
    });
}

XL_EXPORT void xl_jieba_input_close(void *handle)
{
    delete static_cast<JiebaInput *>(handle);
}

XL_EXPORT int xl_jieba_input_reset(void *handle)
{
    auto &input = *static_cast<JiebaInput *>(handle);
    try {
        input.stream.clear();
        input.stream.seekg(0);
        input.line.clear();
        return input.stream.good();
    } catch (...) {
        return 0;
    }
}

XL_EXPORT int xl_jieba_input_next(void *handle, void *model, int strip_cr)
{
    auto &input = *static_cast<JiebaInput *>(handle);
    try {
        input.line.clear();
        bool ok = model ? (*static_cast<Model *>(model))->GetLine(input.stream, input.line)
                        : static_cast<bool>(std::getline(input.stream, input.line));
        if (input.stream.bad()) return -1;
        if (!ok) return input.stream.eof() ? 0 : -1;
        if (!model && strip_cr && !input.line.empty() && input.line.back() == '\r')
            input.line.pop_back();
        return 1;
    } catch (...) {
        return -1;
    }
}

XL_EXPORT xstrview xl_jieba_input_value(void *handle)
{
    auto &line = static_cast<JiebaInput *>(handle)->line;
    return {line.data(), line.size()};
}

XL_EXPORT int xl_jieba_wide_path(const char *path, void **output)
{
    *output = nullptr;
#ifdef _WIN32
    static_assert(sizeof(wchar_t) == 2, "Windows UTF-16 path units");
    *output = read_result<std::wstring>([&](std::wstring &wide) {
        if (!cppjieba::Utf8ToWidePath(path, wide)) throw DictionaryError();
    });
    return *output ? 1 : -1;
#else
    (void)path;
    return 0;
#endif
}

XL_EXPORT size_t xl_jieba_wide_count(void *handle)
{
    return static_cast<std::wstring *>(handle)->size();
}

XL_EXPORT unsigned xl_jieba_wide_unit(void *handle, size_t index)
{
    auto &units = *static_cast<std::wstring *>(handle);
    return index < units.size() ? static_cast<unsigned>(units[index]) : 0;
}

XL_EXPORT void xl_jieba_wide_free(void *handle)
{
    delete static_cast<std::wstring *>(handle);
}

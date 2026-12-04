/* Admit the plain Windows SDK import catalogs emitted by impdef. Keep more
 * general PE import definitions on the ordinary checked ownership path. */
static xstrview xlImportDefinitionToken(xstrview* line)
{
    while (line->Size && (unsigned char)line->Data[0] <= ' ') {
        ++line->Data;
        --line->Size;
    }
    size_t size = 0;
    while (size < line->Size && (unsigned char)line->Data[size] > ' ') ++size;
    xstrview token = {line->Data, size};
    line->Data += size;
    line->Size -= size;
    return token;
}

static bool xlSystemImportLibrary(xstrview name)
{
    static const char* libraries[] = {
        "advapi32.dll", "avrt.dll", "dwrite.dll", "gdi32.dll", "imm32.dll",
        "iphlpapi.dll", "kernel32.dll", "msvcrt.dll", "ole32.dll", "oleaut32.dll",
        "shell32.dll", "user32.dll", "winmm.dll", "ws2_32.dll"
    };
    for (size_t i = 0; i < name.Size; ++i)
        if ((unsigned char)name.Data[i] >= 0x80) return false;
    for (size_t i = 0; i < sizeof(libraries) / sizeof(libraries[0]); ++i)
        if (xrtStrCaseEqual(name, xrtStrView(libraries[i]))) return true;
    return false;
}

/* PE lookup can use an underscore, an import-pointer prefix or an
 * undecorated stdcall name. Treat these spellings as possible collisions. */
static xstrview xlImportDefinitionSymbolKey(xstrview name)
{
    if (name.Size >= 6 && (!memcmp(name.Data, "__imp_", 6) ||
                           !memcmp(name.Data, "_imp__", 6))) {
        name.Data += 6;
        name.Size -= 6;
    }
    while (name.Size && name.Data[0] == '_') {
        ++name.Data;
        --name.Size;
    }
    const char* decoration = memchr(name.Data, '@', name.Size);
    if (decoration) name.Size = (size_t)(decoration - name.Data);
    return name;
}

static int xlCompareImportDefinitionSymbol(const void* a, const void* b)
{
    const xstrview* left = a;
    const xstrview* right = b;
    size_t common = left->Size < right->Size ? left->Size : right->Size;
    int result = memcmp(left->Data, right->Data, common);
    if (result) return result;
    return (left->Size > right->Size) - (left->Size < right->Size);
}

static bool xlSystemImportDefinitionDisjoint(xstrview text,
    const xstrview* targets, size_t count)
{
    if (!text.Size || memchr(text.Data, '\0', text.Size)) return false;
    unsigned header = 0;
    while (text.Size) {
        const char* newline = memchr(text.Data, '\n', text.Size);
        size_t size = newline ? (size_t)(newline - text.Data) : text.Size;
        const char* comment = memchr(text.Data, ';', size);
        xstrview line = {text.Data, comment ? (size_t)(comment - text.Data) : size};
        text.Data += size + (newline != NULL);
        text.Size -= size + (newline != NULL);

        if (memchr(line.Data, '"', line.Size)) return false;
        const char* equal = memchr(line.Data, '=', line.Size);
        xstrview alias = {0};
        if (equal) {
            if (header != 2) return false;
            size_t localSize = (size_t)(equal - line.Data);
            alias = (xstrview){equal + 1, line.Size - localSize - 1};
            line.Size = localSize;
        }
        xstrview word = xlImportDefinitionToken(&line);
        if (!word.Size) {
            if (equal) return false;
            continue;
        }
        if (header == 0) {
            if (!xrtStrCaseEqual(word, xrtStrView("LIBRARY")) ||
                !xlSystemImportLibrary(xlImportDefinitionToken(&line))) return false;
            ++header;
        } else if (header == 1) {
            if (!xrtStrCaseEqual(word, xrtStrView("EXPORTS"))) return false;
            ++header;
        } else {
            if (equal) {
                if (xlImportDefinitionToken(&line).Size ||
                    memchr(alias.Data, '=', alias.Size) || !xlImportDefinitionToken(&alias).Size)
                    return false;
                line = alias;
            }
            /* A PE alias is indexed by its local spelling. The DLL export
             * only supplies the name used to fill that local import slot. */
            xstrview key = xlImportDefinitionSymbolKey(word);
            if (count && bsearch(&key, targets, count, sizeof(*targets),
                                 xlCompareImportDefinitionSymbol)) return false;
            xstrview kind = xlImportDefinitionToken(&line);
            if (kind.Size && !xrtStrCaseEqual(kind, xrtStrView("DATA")) &&
                             !xrtStrCaseEqual(kind, xrtStrView("CONSTANT"))) return false;
        }
        if (xlImportDefinitionToken(&line).Size) return false;
    }
    return header == 2;
}

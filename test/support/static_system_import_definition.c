#include "src/common/xl6_xrt.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/api/xl_static_import_definition.inc"

int main(void)
{
    xstrview targets[] = {
        xlImportDefinitionSymbolKey(xrtStrView("xgeShapeExCreate")),
        xlImportDefinitionSymbolKey(xrtStrView("xgeShapeExDestroy")),
        xlImportDefinitionSymbolKey(xrtStrView("__imp__fixture_status"))
    };
    const size_t count = sizeof(targets) / sizeof(targets[0]);
    qsort(targets, count, sizeof(targets[0]), xlCompareImportDefinitionSymbol);
    const char* approved[] = {
        "LIBRARY Kernel32.DLL\r\nEXPORTS\r\nTlsGetValue\r\n",
        "; catalog\n\nlibrary msvcrt.dll\nexports\n\t_HUGE DATA ; data\n_strdup",
        "LIBRARY msvcrt.dll\nEXPORTS\nHUGE=_HUGE DATA\n__ms_printf = printf\n",
        "LIBRARY oleaut32.dll\nEXPORTS\n??0fixture@@QEAA@XZ\n"
    };
    for (size_t i = 0; i < sizeof(approved) / sizeof(approved[0]); ++i)
        assert(xlSystemImportDefinitionDisjoint(xrtStrView(approved[i]), targets, count));

    const char* rejected[] = {
        "LIBRARY provider.dll\nEXPORTS\nunused\n",
        "LIBRARY path/kernel32.dll\nEXPORTS\nTlsGetValue\n",
        "LIBRARY \xe2\x84\xaa" "ernel32.dll\nEXPORTS\nTlsGetValue\n",
        "LIBRARY \"kernel32.dll\"\nEXPORTS\nTlsGetValue\n",
        "LIBRARY kernel32.dll\n",
        "LIBRARY kernel32.dll\nEXPORTS\nxgeShapeExCreate\n",
        "LIBRARY kernel32.dll\nEXPORTS\n_xgeShapeExDestroy@8\n",
        "LIBRARY kernel32.dll\nEXPORTS\nfixture_status\n",
        "LIBRARY kernel32.dll\nEXPORTS\nTlsGetValue @5 NONAME\n",
        "LIBRARY kernel32.dll\nEXPORTS\nxgeShapeExCreate=TlsGetValue\n",
        "LIBRARY kernel32.dll\nEXPORTS\nUnusedAlias=First=Second\n",
        "LIBRARY kernel32.dll\nEXPORTS\nTlsGetValue DATA PRIVATE\n"
    };
    for (size_t i = 0; i < sizeof(rejected) / sizeof(rejected[0]); ++i)
        assert(!xlSystemImportDefinitionDisjoint(xrtStrView(rejected[i]), targets, count));
    static const char binary[] = "LIBRARY kernel32.dll\nEXPORTS\nTlsGetValue\0\nxgeShapeExCreate";
    assert(!xlSystemImportDefinitionDisjoint((xstrview){binary, sizeof(binary) - 1}, targets, count));
    puts("Windows system import eligibility and native symbol disjointness passed");
    return 0;
}

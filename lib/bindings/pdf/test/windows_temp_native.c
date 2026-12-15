#include "../native/pdfio_windows_file.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

/* Run in a scratch directory with the prepared Windows PDFio library. */
int main(void)
{
    wchar_t folder[80];
    swprintf(folder, 80, L"\u4e34\u65f6\U0001f4c4-%lu", (unsigned long)GetCurrentProcessId());
    assert(CreateDirectoryW(folder, NULL));
    assert(SetEnvironmentVariableW(L"TEMP", folder));
    char name[4096], dir[4096];
    assert(xl_pdfio_temp_directory(dir, sizeof(dir)));
    assert(!strncmp(dir, "\xe4\xb8\xb4\xe6\x97\xb6\xf0\x9f\x93\x84-", 11));
    assert(!xl_pdfio_temp_directory(name, 3) && errno == ENAMETOOLONG);
    pdfio_file_t *pdf = pdfioFileCreateTemporary(name, sizeof(name), "1.7", NULL, NULL, NULL, NULL);
    assert(pdf && !strncmp(dir, name, strlen(dir)) && name[strlen(dir)] == '/');
    assert(!strcmp(name, pdfioFileGetName(pdf)));
    assert(pdfioFileClose(pdf));
    assert(xl_pdfio_unlink_utf8(name) == 0);
    assert(RemoveDirectoryW(folder));
    assert(SetEnvironmentVariableW(L"TEMP", NULL));
    assert(xl_pdfio_temp_directory(dir, sizeof(dir)) && *dir);
    puts("PDF Windows Unicode temporary directory, cleanup and fallback ok");
    return 0;
}

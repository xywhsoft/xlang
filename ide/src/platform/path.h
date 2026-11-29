#ifndef XLANG_IDE_PATH_H
#define XLANG_IDE_PATH_H
#include <stddef.h>
#ifdef _WIN32
#include <wchar.h>
typedef wchar_t xide_path_key;
#define xidePathNativeKey xidePathNativeWide
#define xidePathLexicalKey xidePathLexicalWide
#define xidePathKeyLength wcslen
#else
#include <string.h>
typedef char xide_path_key;
#define xidePathKeyLength strlen
xide_path_key* xidePathNativeKey(const char* path);
xide_path_key* xidePathLexicalKey(const char* path);
#endif
static inline size_t xidePathKeyBytes(const xide_path_key* key)
{ return (xidePathKeyLength(key)+1)*sizeof(*key); }
/* Returned strings use malloc/free. Paths are absolute UTF-8 with '/' separators. */
char* xideCreateId(const char* prefix);
/* An explicit base supplies the current directory/volume for ordinary,
   same-drive-relative and volume-root-relative paths. Other drives use their
   inherited =X: environment entry, or the drive root. No CWD changes. */
char* xidePathResolve(const char* baseDirectory, const char* path);
/* Preserve requested spelling for physical/case-only renames. */
char* xidePathResolveLexical(const char* baseDirectory,const char* path);
/* Absolute extended Win32 paths for I/O, with backslashes. malloc/free;
   lexical conversion only: callers still validate/pin ordinary files. */
#ifdef _WIN32
wchar_t* xidePathNativeWide(const char* path);
/* Exact prepared spelling used by LexicalEqual, including device prefixes. */
wchar_t* xidePathLexicalWide(const char* path);
#endif
/* Ordered comparison of prepared native keys under native case rules. No path
   normalization, filesystem access or allocation during sort/search. */
int xidePathNativeKeyCompare(const xide_path_key* left,const xide_path_key* right);
/* Compare a prepared prefix with the same case rules as native key lookup. */
int xidePathKeyPrefixEqual(const xide_path_key* key,const xide_path_key* prefix,size_t length);
char* xidePathNativeUtf8(const char* path);
char* xidePathDirectory(const char* absolutePath);
char* xidePathRelative(const char* baseDirectory, const char* absolutePath);
const char* xidePathFilename(const char* path);
int xidePathEqual(const char* left, const char* right);
#ifdef XLS_COMPILER_XRT
/* Same physical-identity/missing-path policy as pairwise xidePathEqual.
   Bounded request-local handles,one capture and one verification per path;
   uncertain or changing identities fall back to the original pairwise check.
   No persistent filesystem cache or atomic filesystem snapshot is implied. */
int xidePathsDistinct(const char* const* paths,size_t count,int (*cancelled)(void*),void* user);
/* Check an absolute UTF-8 path against its peers without comparing peers to
   one another. Reuse the new path's physical identity during this call only. */
int xidePathDistinctFrom(const char* path,const char* const* peers,size_t count);
#endif
/* Compiler overlays use absolute lexical paths under native case rules. */
int xidePathLexicalEqual(const char* left,const char* right);
int xidePathExists(const char* path);
int xidePathIsDirectory(const char* path);
int xidePathHasExtension(const char* path, const char* extension);
#endif

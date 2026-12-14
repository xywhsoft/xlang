#ifndef XIDE_RELEASE_LAYOUT_H
#define XIDE_RELEASE_LAYOUT_H
#include "model/workspace.h"

/* These paths describe the active compiler target, never the editor's cwd.
 * Add another target only with a matching compiler and runtime resolver. */
#define XIDE_RELEASE_TARGET "win_x64"
#define XIDE_RELEASE_DEFAULT "release"
int xideReleaseDirectoryValid(const char* name);
char* xideReleaseOutput(const char* manifest,const char* directory,const char* name,const char* kind);
int xideReleaseSettings(xide_project* project,xide_workspace* workspace,const char* projectFolder,
                        const char* workspaceFolder,xide_model_error* error);
#endif

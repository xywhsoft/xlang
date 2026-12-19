/* Path syntax lives in XRT; these adapters only own returned text and snapshots. */
static void xl6IrCgenEmitPathJoinViews(XL6_Output* out)
{
    xl6OutputPuts(
        "static xlir_string xlir_path_join_views(const xstrview* parts, size_t count)\n"
        "{\n"
        "  for (size_t i = 0; i < count; ++i)\n"
        "    if (xlir_string_cstr(parts[i]) == NULL) return (xlir_string){0};\n"
        "  char* joined = xrtPathBuild(parts, count, XPATH_NATIVE);\n"
        "  if (joined == NULL && !xrtGetError()) xrtSetErrorKind(XERR_MEMORY);\n"
        "  return xlir_string_take_cstr(joined);\n"
        "}\n", out);
}

static void xl6IrCgenEmitFsPathRuntime(XL6_Output* out, const XL6_IrCgenNeeds* needs)
{
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_CLEAN)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_clean(xlir_string path, int64_t style)\n"
        "{ if (style < 0 || style > 2 || xlir_string_cstr(path) == NULL)\n"
        "    { if (style < 0 || style > 2) xrtSetErrorKind(XERR_RANGE); return (xlir_string){0}; }\n"
        "  return xlir_string_take_cstr(xrtPathClean((xstrview){path.Data,path.Size},(xpathstyle)style)); }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_RELATIVE)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_relative(xlir_string base, xlir_string target, int64_t style)\n"
        "{ if (style < 0 || style > 2 || xlir_string_cstr(base) == NULL || xlir_string_cstr(target) == NULL)\n"
        "    { if (style < 0 || style > 2) xrtSetErrorKind(XERR_RANGE); return (xlir_string){0}; }\n"
        "  return xlir_string_take_cstr(xrtPathRelative((xstrview){base.Data,base.Size},(xstrview){target.Data,target.Size},(xpathstyle)style)); }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_BUILD)) xl6OutputPuts(
        "#include <__xl_runtime/xl6_path_build.h>\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_IS_ABS)) xl6OutputPuts(
        "bool xl6_xrt_fs_path_is_abs(xlir_string path)\n"
        "{ const char* text = xlir_string_cstr(path); return text != NULL && xrtPathIsAbs(text); }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_IS_ROOT)) xl6OutputPuts(
        "bool xl6_xrt_fs_path_is_root(xlir_string path)\n"
        "{ const char* text = xlir_string_cstr(path); return text != NULL && xrtPathIsRoot(text); }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_IS_ROOTED)) xl6OutputPuts(
        "bool xl6_xrt_fs_path_is_rooted(xlir_string path)\n"
        "{ const char* text = xlir_string_cstr(path); return text != NULL && xrtPathIsRooted(text); }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_IS_LOCAL)) xl6OutputPuts(
        "bool xl6_xrt_fs_path_is_local(xlir_string path, int64_t style)\n"
        "{ if (style < 0 || style > 2 || xlir_string_cstr(path) == NULL)\n"
        "    { if (style < 0 || style > 2) xrtSetErrorKind(XERR_RANGE); return false; }\n"
        "  return xrtPathIsLocal((xstrview){path.Data,path.Size},(xpathstyle)style); }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_IS_SAFE)) xl6OutputPuts(
        "bool xl6_xrt_fs_path_is_safe(xlir_string path, bool directory)\n"
        "{ return xlir_string_cstr(path) != NULL && xrtPathIsSafeEntry((xstrview){path.Data,path.Size},directory); }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_NAME)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_name(xlir_string path)\n"
        "{ const char* text = xlir_string_cstr(path); return text != NULL ? xlir_string_take_cstr(xrtPathName(text)) : (xlir_string){0}; }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_STEM)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_stem(xlir_string path)\n"
        "{ const char* text = xlir_string_cstr(path); return text != NULL ? xlir_string_take_cstr(xrtPathStem(text)) : (xlir_string){0}; }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_EXT)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_ext(xlir_string path)\n"
        "{ const char* text = xlir_string_cstr(path); return text != NULL ? xlir_string_take_cstr(xrtPathExt(text)) : (xlir_string){0}; }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_PARENT)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_parent(xlir_string path)\n"
        "{ const char* text = xlir_string_cstr(path); return text != NULL ? xlir_string_take_cstr(xrtPathParent(text)) : (xlir_string){0}; }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_ABS)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_abs(xlir_string path)\n"
        "{ const char* text = xlir_string_cstr(path); return text != NULL ? xlir_string_take_cstr(xrtPathAbs(text)) : (xlir_string){0}; }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_REAL)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_real(xlir_string path)\n"
        "{ const char* text = xlir_string_cstr(path); return text != NULL ? xlir_string_take_cstr(xrtPathReal(text)) : (xlir_string){0}; }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_REL)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_rel(xlir_string left, xlir_string right)\n"
        "{ const char* a = xlir_string_cstr(left); const char* b = xlir_string_cstr(right);\n"
        "  return a != NULL && b != NULL ? xlir_string_take_cstr(xrtPathRel(a,b)) : (xlir_string){0}; }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_JOIN)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_join(xlir_string left, xlir_string right)\n"
        "{ const char* a = xlir_string_cstr(left); const char* b = xlir_string_cstr(right);\n"
        "  if (a == NULL || b == NULL) return (xlir_string){0};\n"
        "  const xstrview parts[] = {{a,left.Size},{b,right.Size}};\n"
        "  char* joined = xrtPathBuild(parts, 2, XPATH_NATIVE);\n"
        "  if (joined == NULL && !xrtGetError()) xrtSetErrorKind(XERR_MEMORY);\n"
        "  return xlir_string_take_cstr(joined); }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_WITH_NAME)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_with_name(xlir_string left, xlir_string right)\n"
        "{ const char* a = xlir_string_cstr(left); const char* b = xlir_string_cstr(right);\n"
        "  return a != NULL && b != NULL ? xlir_string_take_cstr(xrtPathWithName(a,b)) : (xlir_string){0}; }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_WITH_EXT)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_with_ext(xlir_string left, xlir_string right)\n"
        "{ const char* a = xlir_string_cstr(left); const char* b = xlir_string_cstr(right);\n"
        "  return a != NULL && b != NULL ? xlir_string_take_cstr(xrtPathWithExt(a,b)) : (xlir_string){0}; }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_CWD)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_cwd(void)\n"
        "{ return xlir_string_take_cstr(xrtPathCwd()); }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_HOME)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_home(void)\n"
        "{ return xlir_string_take_cstr(xrtPathHome()); }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_TEMP)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_temp(void)\n"
        "{ return xlir_string_take_cstr(xrtPathTemp()); }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_EXECUTABLE)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_executable(void)\n"
        "{ return xlir_string_take_cstr(xrtPathExecutable()); }\n", out);
    int app=0;
    for (int k=XL6_IR_RUNTIME_BRIDGE_FS_APP_RESOURCE_DIR;k<=XL6_IR_RUNTIME_BRIDGE_FS_APP_LIFECYCLE_STATE;k++)
        if (xl6IrCgenFsSelected(needs,(XL6_IrRuntimeBridgeKind)k)) app=1;
    if (app) {
        if (xl6IrCgenFsSelected(needs,XL6_IR_RUNTIME_BRIDGE_FS_APP_OPEN_URI))
            xl6OutputPuts("#define XL_APP_URI\n",out);
        xl6OutputPuts("#define XL_APP_IMPLEMENTATION\n#include <__xl_runtime/xl_app_host.h>\n",out);
    }
    if (xl6IrCgenFsSelected(needs,XL6_IR_RUNTIME_BRIDGE_FS_APP_RESOURCE_DIR)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_app_resource_dir(void)\n{ return xlir_string_take_cstr(xl_app_directory(\"resourceDir\",0)); }\n",out);
    if (xl6IrCgenFsSelected(needs,XL6_IR_RUNTIME_BRIDGE_FS_APP_DATA_DIR)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_app_data_dir(bool portable)\n{ return xlir_string_take_cstr(xl_app_directory(\"dataDir\",portable)); }\n",out);
    if (xl6IrCgenFsSelected(needs,XL6_IR_RUNTIME_BRIDGE_FS_APP_CACHE_DIR)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_app_cache_dir(void)\n{ return xlir_string_take_cstr(xl_app_directory(\"cacheDir\",0)); }\n",out);
    if (xl6IrCgenFsSelected(needs,XL6_IR_RUNTIME_BRIDGE_FS_APP_HAS_SERVICE)) xl6OutputPuts(
        "bool xl6_xrt_fs_app_has_service(xlir_string name)\n{ return xl_app_has(xlir_string_cstr(name)) != 0; }\n",out);
    if (xl6IrCgenFsSelected(needs,XL6_IR_RUNTIME_BRIDGE_FS_APP_OPEN_URI)) xl6OutputPuts(
        "bool xl6_xrt_fs_app_open_uri(xlir_string uri)\n{ return xl_app_uri(xlir_string_cstr(uri)) != 0; }\n",out);
    if (xl6IrCgenFsSelected(needs,XL6_IR_RUNTIME_BRIDGE_FS_APP_CONFIG_DIR)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_app_config_dir(void)\n{ return xlir_string_take_cstr(xl_app_directory(\"configDir\",0)); }\n",out);
    if (xl6IrCgenFsSelected(needs,XL6_IR_RUNTIME_BRIDGE_FS_APP_TEMP_DIR)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_app_temp_dir(void)\n{ return xlir_string_take_cstr(xl_app_directory(\"tempDir\",0)); }\n",out);
    if (xl6IrCgenFsSelected(needs,XL6_IR_RUNTIME_BRIDGE_FS_APP_CLIPBOARD_TEXT)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_app_clipboard_text(void)\n{ return xlir_string_take_cstr(xl_app_read(\"clipboardText\")); }\n",out);
    if (xl6IrCgenFsSelected(needs,XL6_IR_RUNTIME_BRIDGE_FS_APP_SET_CLIPBOARD_TEXT)) xl6OutputPuts(
        "bool xl6_xrt_fs_app_set_clipboard_text(xlir_string text)\n{ return xl_app_set_clipboard(xlir_string_cstr(text)) != 0; }\n",out);
    if (xl6IrCgenFsSelected(needs,XL6_IR_RUNTIME_BRIDGE_FS_APP_PICK_FILE)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_app_pick_file(void)\n{ return xlir_string_take_cstr(xl_app_read(\"pickFile\")); }\n",out);
    if (xl6IrCgenFsSelected(needs,XL6_IR_RUNTIME_BRIDGE_FS_APP_HAS_PERMISSION)) xl6OutputPuts(
        "bool xl6_xrt_fs_app_has_permission(xlir_string name)\n{ return xl_app_permission(xlir_string_cstr(name)) != 0; }\n",out);
    if (xl6IrCgenFsSelected(needs,XL6_IR_RUNTIME_BRIDGE_FS_APP_LIFECYCLE_STATE)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_app_lifecycle_state(void)\n{ return xlir_string_take_cstr(xl_app_state()); }\n",out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_APP_DIR)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_app_dir(void)\n"
        "{ return xlir_string_take_cstr(xrtPathAppDir()); }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_SET_CWD)) xl6OutputPuts(
        "bool xl6_xrt_fs_path_set_cwd(xlir_string path)\n"
        "{ const char* text = xlir_string_cstr(path); return text != NULL && xrtPathSetCwd(text); }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_SEP)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_sep(void)\n"
        "{ char text[1] = {xrtPathSep()}; return xlir_string_from_utf8(text,1); }\n", out);
    if (xl6IrCgenFsSelected(needs, XL6_IR_RUNTIME_BRIDGE_FS_PATH_LIST_SEP)) xl6OutputPuts(
        "xlir_string xl6_xrt_fs_path_list_sep(void)\n"
        "{ char text[1] = {xrtPathListSep()}; return xlir_string_from_utf8(text,1); }\n", out);
}


[CmdletBinding()]
param([ValidateSet('Debug','Release')][string]$Configuration='Debug', [switch]$Tests, [string]$FrontendRoot='', [string]$ReleaseDirectory='', [switch]$GuiOnly, [string]$LanguageServerPath='', [switch]$EnableCLsp, [string]$CppLsArchive='', [string]$CppLsHeaderRoot='', [switch]$CandidateOnly, [string]$XgeSdkRoot='', [switch]$PinnedFrontend)
$ErrorActionPreference='Stop'
if ($PinnedFrontend -and ($FrontendRoot -or $GuiOnly)) { throw 'PinnedFrontend cannot be combined with FrontendRoot or GuiOnly.' }
if ($CandidateOnly -and -not ($GuiOnly -or $PinnedFrontend)) { throw 'CandidateOnly requires GuiOnly or PinnedFrontend.' }
if ($PinnedFrontend -and $CandidateOnly -and $Tests) { throw 'The pinned candidate build does not publish the runtime needed by Tests.' }
function Get-XideSha256([string]$Path) {
    $stream=[IO.File]::OpenRead($Path)
    $hasher=[Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($hasher.ComputeHash($stream)).Replace('-','').ToLowerInvariant() }
    finally { $hasher.Dispose(); $stream.Dispose() }
}
$ideRoot = Split-Path -Parent $PSScriptRoot
$sdkRoot = if ($XgeSdkRoot) { (Resolve-Path -LiteralPath $XgeSdkRoot).Path } else { Join-Path $ideRoot 'third_party\xge_sdk' }
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'verify_xge_sdk.ps1') -SdkRoot $sdkRoot
if ($LASTEXITCODE -ne 0) { throw 'SDK verification failed.' }
$compiler = (Get-Command gcc -ErrorAction Stop).Source
$resourceCompiler = (Get-Command windres -ErrorAction Stop).Source
$objectRoot = Join-Path $ideRoot ('build\' + $Configuration)
# Development tests stay private; the shared runtime never receives fixtures.
$releaseRoot = if ($ReleaseDirectory) { [IO.Path]::GetFullPath($ReleaseDirectory) } elseif ($Tests) { Join-Path $objectRoot 'release' } else { Join-Path (Split-Path -Parent $ideRoot) 'release\win_x64' }
if ($GuiOnly) {
    if (-not $LanguageServerPath) { throw 'GuiOnly requires an explicit qualified LanguageServerPath.' }
    $LanguageServerPath=(Resolve-Path -LiteralPath $LanguageServerPath).Path
    $languageServerHash=Get-XideSha256 $LanguageServerPath
} elseif ($LanguageServerPath) { throw 'LanguageServerPath is only valid with GuiOnly.' }
[void](New-Item -ItemType Directory -Path $objectRoot -Force)
if (-not $CandidateOnly) { [void](New-Item -ItemType Directory -Path $releaseRoot -Force) }
$versionPath=Join-Path $ideRoot 'data\version.json'
$displayVersion=(Get-Content -LiteralPath $versionPath -Raw | ConvertFrom-Json).displayVersion
if ($displayVersion -isnot [string] -or $displayVersion -notmatch '^\d{1,5}\.\d{1,5}\.\d{1,5}$') { throw 'Invalid IDE displayVersion in data/version.json.' }
$versionParts=@($displayVersion.Split('.') | ForEach-Object { [int]$_ })
if (@($versionParts | Where-Object { $_ -gt 65535 }).Count) { throw 'IDE version component exceeds Windows version resource limit.' }
$versionHeader=Join-Path $objectRoot 'xide_version.h'
[IO.File]::WriteAllText($versionHeader,"#define XIDE_VERSION `"$displayVersion`"`n#define XIDE_VERSION_RESOURCE $($versionParts -join ','),0`n",[Text.Encoding]::ASCII)
$flags = @('-std=c11','-Wall','-Wextra','-Werror','-Wno-unused-parameter','-DXGE_DLL','-DXUI_DLL','-DXGE_DEBUGMODE=0','-finput-charset=UTF-8','-fexec-charset=UTF-8','-I'+(Join-Path $ideRoot 'src'),'-I'+$sdkRoot,'-I'+(Join-Path $sdkRoot 'lib\xrt'))
$sdkManifest = Get-Content -LiteralPath (Join-Path $sdkRoot 'sdk_manifest.json') -Raw | ConvertFrom-Json
if ($sdkManifest.profile -ne 'xge-default') { $flags += '-DXGE_XRT_PROFILE_IDE=' }
if ($sdkManifest.xrtDirectory) { $flags += '-I' + (Join-Path $sdkRoot $sdkManifest.xrtDirectory) }
if ($sdkManifest.configurationHeader) { $flags += @('-include', (Join-Path $sdkRoot $sdkManifest.configurationHeader)) }
$xuiHeader = Get-Content -LiteralPath (Join-Path $sdkRoot 'xui.h') -Raw
$xuiInlays = $xuiHeader -match '\bxuiCodeEditGetVisibleLineRanges\s*\(' -and
    $xuiHeader -match '\bxuiCodeEditApplyInlayHints\s*\('
if ($xuiInlays) {
    $flags += '-DXIDE_ENABLE_XUI_INLAYS=1'
}
if ($xuiHeader -match '\bxuiCodeEditSetLineNumberLayout\s*\(' -and
    $xuiHeader -match '\bxuiCodeMarginModelGetState\s*\(') {
    $flags += '-DXIDE_XUI_CODE_LINE_NUMBER_LAYOUT=1'
}
$flags += ('-DXIDE_ENABLE_C_LSP='+[int][bool]$EnableCLsp)
$flags += '-I'+$objectRoot
if ($Configuration -eq 'Release') { $flags += '-O2' } else { $flags += @('-O0','-g') }
$sources = @('src\app\xide_app.c','src\app\actions.c','src\ui\workbench.c','src\platform\xide_input.c','src\lang\languages.c','src\theme\theme.c','src\platform\path.c','src\model\workspace.c','src\model\resources.c','src\model\resource_text.c','src\services\resource_creation.c','src\services\resource_inputs.c','src\services\resource_rebind.c','src\ui\resource_view.c','src\ui\workspace_view.c','src\platform\text_file.c','src\platform\file_rename.c','src\editor\documents.c','src\ui\editor_view.c','src\ui\find_view.c','src\ui\goto_view.c','src\platform\process.c','src\services\tasks.c','src\services\toolchain.c','src\protocol\lsp_wire.c','src\protocol\workspace_folders.c','src\services\workspace_discovery.c','src\services\language_check.c','src\services\language_snapshot.c','src\services\semantic_definition.c','src\services\semantic_completion.c','src\services\language_client.c','src\services\c_commands.c','src\services\c_language.c','src\services\c_completion_job.c','src\services\c_input_trace.c','tools\clangd_input_trace\NativeInput.c','src\services\c_bridge.c','src\services\c_bridge_map.c','src\ui\language_view.c','src\ui\completion_view.c','src\ui\c_completion_view.c','src\ui\c_analysis_inputs.c','src\ui\c_language_view.c','src\ui\toolchain_view.c','src\services\project_templates.c','src\services\template_registry.c','src\services\template_generation.c','src\services\file_rebind.c','src\services\rename_journal.c','src\services\project_migration.c','src\services\legacy_import.c','src\ui\task_view.c','src\ui\debug_view.c','src\ui\profile_view.c','src\ui\configuration_view.c','src\ui\references_view.c','src\ui\template_view.c','src\ui\import_view.c','src\ui\rename_view.c','src\platform\settings.c','src\services\command_catalog.c','src\services\catalog_lookup.c','src\services\library_info.c','src\ui\catalog_view.c','src\ui\help_document.c','src\platform\state_file.c','src\platform\state_repair.c','src\editor\coordinates.c','src\ui\layout_state.c','src\services\session.c','src\services\editor_font.c','src\ui\font_view.c','src\platform\window_state.c','src\services\ui_font.c','src\ui\reading_state.c','src\platform\recovery_store.c','src\platform\recovery_backup.c','src\services\recovery.c','src\ui\recovery_view.c','src\platform\file_watch.c','src\services\file_sync.c','src\ui\file_changes_view.c')
$sources += 'src\editor\lsp_coordinates.c'
$sources += 'src\platform\text_utf.c'
$sources += 'src\services\highlight_result.c'
$sources += 'src\services\semantic_color_result.c'
$sources += 'src\services\completion_result.c'
$sources += 'src\services\signature_result.c'
$sources += 'src\services\sync_plan.c'
$sources += 'src\services\diagnostic_dependencies.c'
$sources += 'src\services\diagnostic_notice.c'
$sources += 'src\services\diagnostic_stream.c'
$sources += 'src\platform\startup_alias.c'
$sources += 'src\platform\startup_stage.c'
$sources += 'src\platform\startup_cache.c'
$objects = @()
$sources += 'src\services\build_inputs.c'
$sources += 'src\platform\file_io.c'
$sources += 'src\platform\task_stage.c'
$sources += 'src\platform\runtime_failure.c'
$sources += 'src\services\catalog_sources.c'
$sources += 'src\ui\dialog.c'
$sources += 'src\ui\message_box.c'
$sources += 'src\ui\file_dialog.c'
$sources += 'src\platform\failure_window.c'
$sources += 'src\analysis\text.c'
$sources += 'src\protocol\workspace_edit.c'
$sources += 'src\editor\workspace_edit_positions.c'
$sources += 'src\editor\workspace_edit_documents.c'
$sources += 'src\editor\workspace_edit_transaction.c'
$sources += 'src\platform\workspace_edit_files.c'
$sources += 'src\platform\workspace_edit_spool.c'
$sources += 'src\platform\workspace_edit_write.c'
$sources += 'src\platform\workspace_edit_journal.c'
$sources += 'src\analysis\context.c'
$sources += 'src\services\analysis_context.c'
$sources += 'src\protocol\analysis_context_wire.c'
$sources += 'src\services\analysis_catalog.c'
$sources += 'src\services\rename_scope.c'
$sources += 'src\services\rename_prepare.c'
$sources += 'src\services\analysis_configuration.c'
$sources += 'src\protocol\document_sync.c'
$sources += 'src\protocol\input_state.c'
$sources += 'src\protocol\diagnostic_paths.c'
$sources += 'src\services\reference_results.c'
$sources += 'src\protocol\workspace_symbol_selection.c'
$sources += 'src\services\workspace_search_result.c'
$sources += 'src\services\execution_target.c'
$sources += 'src\services\update_client.c'
$sources += 'src\services\catalog_job.c'
$sources += 'src\services\source_jobs.c'
$sources += 'src\services\source_barrier.c'
$sources += 'src\services\edit_request.c'
$sources += 'src\services\edit_request_scope.c'
$sources += 'src\services\edit_call.c'
$sources += 'src\services\rename_evidence.c'
$sources += 'src\ui\package_view.c'
$sources += 'src\services\edit_candidate.c'
$sources += 'src\services\edit_controller.c'
$sources += 'src\editor\native_edit.c'
$sources += 'src\editor\native_edit_async.c'
$sources += 'src\services\native_edit_protection.c'
$sources += 'src\platform\workspace_edit_aliases.c'
$sources += 'src\platform\file_association.c'
$sources += 'src\ui\association_view.c'
$sources += 'src\services\program_version.c'
$sources += 'src\ui\about_view.c'
$sources += 'src\ui\main_toolbar.c'
$sources += 'src\services\preferences.c'
$sources += 'src\ui\settings_view.c'
$sources += 'src\designer\uid\uid_layout.c'
$sources += 'src\designer\uid\uid_common.c'
$sources += 'src\designer\uid\uid_button.c'
$sources += 'src\ui\form_common_view.c'
$sources += 'src\ui\form_layout_view.c'
$sources += 'src\ui\form_scroll_viewport.c'
$sources += 'src\ui\form_text_view.c'
$sources += 'src\ui\form_preview.c'
$sources += 'src\ui\form_batch_view.c'
$sources += @('src\designer\uid\uid_core.c','src\designer\uid\uid_json.c','src\designer\uid\uid_dock_layout.c','src\designer\uid\uid_codegen.c',
    'src\designer\uid\uid_xui_runtime.c','src\designer\uid\uid_file_dialog.c','src\designer\uid\uid_input_fields.c','src\designer\uid\uid_navigation.c','src\designer\uid\uid_picker.c','src\designer\uid\uid_cascader.c','src\designer\uid\uid_combo.c','src\designer\uid\uid_selection.c','src\designer\uid\uid_panel.c','src\designer\uid\uid_label.c','src\designer\uid\uid_message.c','src\designer\uid\uid_timeline.c','src\designer\uid\uid_property_grid.c','src\designer\uid\uid_terminal.c','src\designer\uid\uid_markdown.c','src\designer\uid\uid_code_edit.c','src\designer\uid\uid_game.c','src\designer\uid\uid_graph.c','src\designer\uid\uid_workflow.c','src\designer\uid\uid_editor.c','src\designer\form_codegen.c',
    'src\designer\form_events.c','src\designer\form_outputs.c','src\designer\form_save_journal.c','src\designer\form_legacy.c','src\designer\form_types.c','src\designer\form_assets.c',
    'src\ui\form_view.c','src\ui\form_list_view.c','src\ui\form_table_view.c','src\ui\form_asset_view.c','src\ui\form_split_view.c','src\ui\form_table_editors_view.c','src\ui\form_tree_view.c','src\ui\form_combo_view.c','src\ui\form_message_view.c','src\ui\form_timeline_view.c','src\ui\form_property_grid_view.c','src\ui\form_terminal_view.c','src\ui\form_markdown_view.c','src\ui\form_code_edit_view.c','src\ui\form_game_view.c','src\ui\form_graph_view.c','src\ui\form_sections_view.c','src\ui\form_window_view.c','src\ui\form_dock_view.c','src\ui\form_canvas_view.c','src\ui\form_chart_view.c','src\ui\form_bar_view.c','src\ui\form_menu_view.c','src\ui\form_popup_view.c','src\ui\form_toast_view.c','src\ui\form_msgbox_view.c','src\ui\form_file_dialog_view.c','src\ui\form_input_view.c','src\ui\form_input_decoration_view.c','src\ui\form_breadcrumb_view.c','src\ui\form_color_palette_view.c','src\ui\form_date_picker_view.c')
# C LSP implementations stay in the repository but are absent from default binaries.
$cLspSources=@('src\services\c_commands.c','src\services\c_language.c','src\services\c_completion_job.c','src\services\c_input_trace.c','tools\clangd_input_trace\NativeInput.c','src\services\c_bridge.c','src\ui\c_completion_view.c','src\ui\c_analysis_inputs.c','src\ui\c_language_view.c')
if (-not $EnableCLsp) { $sources=@($sources | Where-Object { $_ -notin $cLspSources }) }
$buildInputs=@{}
$guardPaths=@(Get-ChildItem -LiteralPath (Join-Path $ideRoot 'src') -Recurse -File | Where-Object { $_.Extension -in @('.c','.h','.inc') } | ForEach-Object { $_.FullName })
# Keep the shared DAP transport and profiler readers in the input receipt.
$guardPaths+=Join-Path (Split-Path -Parent $ideRoot) 'src\debug\xld_wire.h'
$guardPaths+=Join-Path (Split-Path -Parent $ideRoot) 'src\profile\xlp_reader.h'
$guardPaths+=Join-Path (Split-Path -Parent $ideRoot) 'src\profile\xlp_compare.h'
$guardPaths+=Join-Path $sdkRoot 'sdk_manifest.json'
$guardPaths+=@($sdkManifest.files | ForEach-Object { Join-Path $sdkRoot $_.path })
if ($EnableCLsp) {
    $guardPaths+=Join-Path $PSScriptRoot 'install_cpp_ls.py'
    $guardPaths+=Join-Path $PSScriptRoot 'cpp_ls.LICENSE'
    $headerRoot=if ($CppLsHeaderRoot) { (Resolve-Path -LiteralPath $CppLsHeaderRoot).Path } else { Join-Path (Split-Path -Parent $ideRoot) 'res\tcc\win64\x86_64\include' }
    $guardPaths+=@(Get-ChildItem -LiteralPath $headerRoot -File -Recurse | ForEach-Object { $_.FullName })
}
$guardPaths+=$PSCommandPath
$guardPaths+=Join-Path $PSScriptRoot 'ide_runtime_library.py'
$guardPaths+=Join-Path $PSScriptRoot 'publish_ide_runtime.py'
$guardPaths+=$versionPath
$guardPaths+=$versionHeader
$guardPaths+=Join-Path $ideRoot 'data\xlang_ide.rc'
$guardPaths+=Join-Path $ideRoot 'data\xlang_ide.ico'
$guardPaths+=@(Get-ChildItem -LiteralPath (Join-Path $ideRoot 'data\file-icons') -File | ForEach-Object { $_.FullName })
$guardPaths+=@(Get-ChildItem -LiteralPath (Join-Path $ideRoot 'data\template-icons') -File | ForEach-Object { $_.FullName })
$guardPaths+=@(Get-ChildItem -LiteralPath (Join-Path $ideRoot 'data\template-examples') -Recurse -File | ForEach-Object { $_.FullName })
foreach($guardPath in $guardPaths) { $buildInputs[$guardPath]=Get-XideSha256 $guardPath }
function Assert-XideBuildInputs([hashtable]$Inputs) {
    foreach($inputPath in $Inputs.Keys) {
        if((Get-XideSha256 $inputPath) -ne $Inputs[$inputPath]) { throw "IDE input changed during compilation; publication stopped: $inputPath" }
    }
}
function Assert-XideCatalog {
    $catalogArguments=@('--root',(Split-Path -Parent $ideRoot),'--catalog',(Join-Path $ideRoot 'data\commands.json'),'--release-directory',$releaseRoot)
    & python -X utf8 (Join-Path $PSScriptRoot 'check_catalog_coverage.py') @catalogArguments
    if ($LASTEXITCODE -ne 0) { throw 'IDE catalog is stale; regenerate it against the current accepted compiler release.' }
}
# Reject stale runtime assets before compiling or replacing any program.
if (-not $CandidateOnly) { Assert-XideCatalog }
$appResources = Join-Path $objectRoot 'xlang_ide.res.o'
& $resourceCompiler '-I' (Join-Path $ideRoot 'data') '-I' $objectRoot '-i' (Join-Path $ideRoot 'data\xlang_ide.rc') '-O' 'coff' '-o' $appResources
if ($LASTEXITCODE -ne 0) { throw 'Application icon resource compilation failed.' }
foreach ($source in $sources) {
    $object = Join-Path $objectRoot (($source.Replace('\','_')) + '.o')
    & $compiler @flags -c (Join-Path $ideRoot $source) -o $object
    if ($LASTEXITCODE -ne 0) { throw "Compile failed: $source" }
    $objects += $object
}
$xgeImport = Join-Path $objectRoot 'xide-runtime.lib'
& python -X utf8 -B (Join-Path $PSScriptRoot 'ide_runtime_library.py') --ide $ideRoot --sdk $sdkRoot --output $xgeImport --cc $compiler
if ($LASTEXITCODE -ne 0) { throw 'Public XGE import verification failed.' }
$runtimeLibrary = Get-Content -LiteralPath ([IO.Path]::ChangeExtension($xgeImport,'json')) -Raw | ConvertFrom-Json
$libraries = @($xgeImport,'-lm','-lws2_32','-lwinhttp','-liphlpapi','-lgdi32','-luser32','-lshell32','-lopengl32','-lole32','-lwinmm','-lavrt','-lversion','-lbcrypt','-ladvapi32')
if (-not $PinnedFrontend -and -not $FrontendRoot) {
    $portableInputs=Join-Path $ideRoot 'data\portable-build-inputs.json'
    if (Test-Path -LiteralPath $portableInputs) {
        $portableConfig=Get-Content -LiteralPath $portableInputs -Raw | ConvertFrom-Json
        if ($portableConfig.compiler_root) { $candidateFrontend=Split-Path -Parent (Join-Path $ideRoot $portableConfig.compiler_root); if (Test-Path -LiteralPath (Join-Path $candidateFrontend 'src\parser\xl6_parser.c')) { $FrontendRoot=$candidateFrontend } }
    }
    if (-not $FrontendRoot) {
        $shippedFrontend=Join-Path (Split-Path -Parent $ideRoot) 'dev\release-materials\sources\xlang'
        $FrontendRoot=if (Test-Path -LiteralPath (Join-Path $shippedFrontend 'src\parser\xl6_parser.c')) { $shippedFrontend } else { Split-Path -Parent $ideRoot }
    }
}
$nativeBuildReceipt=$null
if ($GuiOnly) {
    Assert-XideBuildInputs $buildInputs
    # Build the GUI independently; require the explicitly qualified CLI server.
    $pendingServer=$LanguageServerPath
} else {
$nativeRoot=Join-Path $objectRoot ('lsp-'+[Guid]::NewGuid().ToString('N'))
$nativeArguments=@('-X','utf8','-B',(Join-Path $PSScriptRoot 'build_lsp_core.py'),'--server','--output',$nativeRoot,'--cc',$compiler,'--configuration',$Configuration)
if ($PinnedFrontend) {
    $nativeArguments+='--pinned-frontend'
    $FrontendRoot=Join-Path $nativeRoot 'frontend-inputs'
} else { $nativeArguments+=@('--frontend-root',$FrontendRoot) }
if (-not $Tests) { $nativeArguments+='--skip-tests' }
& python @nativeArguments
if ($LASTEXITCODE -ne 0) { throw 'Standalone language server/core build failed.' }
$pendingServer=Join-Path $nativeRoot 'xlangs.exe'
$languageServerHash=Get-XideSha256 $pendingServer
$nativeReport=Join-Path $nativeRoot 'build-result.json'
$nativeBuildReceipt=@{report=$nativeReport;reportSha256=(Get-XideSha256 $nativeReport);frontendRoot=[IO.Path]::GetFullPath($FrontendRoot)}
}
$guiStaging=Join-Path $objectRoot 'xlang_ide.link.exe'
& $compiler @flags '-DXIDE_GUI=1' -mwindows (Join-Path $ideRoot 'src\main.c') @objects $appResources @libraries -o $guiStaging
if ($LASTEXITCODE -ne 0) { throw 'GUI link failed.' }
Assert-XideBuildInputs $buildInputs
if ($CandidateOnly) {
    if ((Get-XideSha256 $pendingServer) -ne $languageServerHash) { throw 'Language server changed during the candidate build.' }
    $candidate=@{configuration=$Configuration;cLspEnabled=[bool]$EnableCLsp;candidateOnly=$true;inputs=$buildInputs;languageServerSha256=$languageServerHash;compiler=$compiler;flags=$flags;objects=$objects;resources=$appResources;libraries=$libraries;runtime=$releaseRoot;runtimeLibrary=$runtimeLibrary;outputs=@{xlang_ide=(Get-XideSha256 $guiStaging)}}
    if ($nativeBuildReceipt) {
        $candidate.languageServerBuild=$nativeBuildReceipt
        $candidate.languageServerPath=$pendingServer
    }
    $candidate | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $objectRoot 'gui-candidate-build-inputs.json') -Encoding utf8
    Write-Host "GUI candidate compiled; no runtime files published: $guiStaging"
    return
}
Assert-XideCatalog
[void](New-Item -ItemType Directory -Path (Join-Path $releaseRoot 'data') -Force)
[void](New-Item -ItemType Directory -Path (Join-Path $releaseRoot 'data\template-icons') -Force)
Copy-Item -Path (Join-Path $ideRoot 'data\template-icons\*.png') -Destination (Join-Path $releaseRoot 'data\template-icons') -Force
[void](New-Item -ItemType Directory -Path (Join-Path $releaseRoot 'examples\templates') -Force)
Copy-Item -LiteralPath (Join-Path $ideRoot 'data\template-examples\hello') -Destination (Join-Path $releaseRoot 'examples\templates') -Recurse -Force
Copy-Item -LiteralPath $versionPath -Destination (Join-Path $releaseRoot 'data\version.json') -Force
& python -X utf8 (Join-Path $PSScriptRoot 'catalog_publish.py') --pair (Join-Path $ideRoot 'data') --data (Join-Path $releaseRoot 'data') --work (Join-Path $objectRoot 'catalog-publications')
if ($LASTEXITCODE -ne 0) { throw 'Verified catalog/source pair publication failed.' }
& python -X utf8 (Join-Path $PSScriptRoot 'font_resources.py') --source (Join-Path $ideRoot 'data\fonts') --destination (Join-Path $releaseRoot 'data\fonts')
if ($LASTEXITCODE -ne 0) { throw 'Pinned offline font resource verification failed.' }
Assert-XideBuildInputs $buildInputs
Assert-XideCatalog
if ((Get-XideSha256 $pendingServer) -ne $languageServerHash) { throw 'Qualified language server changed before publication.' }
$serverTarget=Join-Path $releaseRoot 'xlangs.exe'
$sdkDll=Join-Path $sdkRoot 'xge.dll'
$releaseDll=Join-Path $releaseRoot $runtimeLibrary.runtimeBasename
$guiExe=Join-Path $releaseRoot 'xlang_ide.exe'
if ($EnableCLsp) {
    $cppArgs=@('-X','utf8','-B',(Join-Path $PSScriptRoot 'install_cpp_ls.py'),'--release',$releaseRoot)
    $cppArgs+=@('--headers',$headerRoot)
    if ($CppLsArchive) { $cppArgs+=@('--archive',$CppLsArchive) }
    & python @cppArgs
    if ($LASTEXITCODE -ne 0) { throw 'Failed to install verified cpp_ls runtime.' }
    Assert-XideBuildInputs $buildInputs
}
$publicationRoot=Join-Path $objectRoot ('publication-'+[Guid]::NewGuid().ToString('N'))
& python -X utf8 -B (Join-Path $PSScriptRoot 'publish_ide_runtime.py') --ide $ideRoot --sdk $sdkRoot --runtime $releaseRoot --gui $guiStaging --server $pendingServer --dll $sdkDll --output $publicationRoot --objdump (Join-Path (Split-Path -Parent $compiler) 'objdump.exe')
if ($LASTEXITCODE -ne 0) { throw "Matched IDE/LS runtime publication failed; see $publicationRoot" }
if ($nativeBuildReceipt) { $nativeBuildReceipt | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $objectRoot 'language-server-build.json') -Encoding utf8 }
@{configuration=$Configuration;cLspEnabled=[bool]$EnableCLsp;compiler=$compiler;resourceCompiler=$resourceCompiler;flags=$flags;libraries=$libraries;objects=$objects;resources=@($appResources);inputs=$buildInputs;release=$releaseRoot;runtimeLibrary=$runtimeLibrary;outputs=@{xlang_ide=(Get-XideSha256 $guiExe);xlang_ls=(Get-XideSha256 $serverTarget);xge=(Get-XideSha256 $releaseDll)}} | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $objectRoot 'gui-build-inputs.json') -Encoding utf8
if ($Tests) {
    & $compiler @flags (Join-Path $ideRoot 'tests\sha256_test.c') @objects @libraries -o (Join-Path $releaseRoot 'sha256_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'XRT SHA-256 integration test link failed.' }
    foreach ($fixture in @('diagnostic_dependencies_test','diagnostic_notice_test','startup_values_test')) {
        & $compiler @flags (Join-Path $ideRoot ('tests\'+$fixture+'.c')) @objects @libraries -o (Join-Path $releaseRoot ($fixture+'.exe'))
        if ($LASTEXITCODE -ne 0) { throw "$fixture link failed." }
    }
    foreach ($test in @('dpi_text_paint_test','dpi_mesh_test','xui_document_batch_dll_test')) {
        & $compiler @flags (Join-Path $ideRoot ('tests\'+$test+'.c')) @objects @libraries -o (Join-Path $releaseRoot ($test+'.exe'))
        if ($LASTEXITCODE -ne 0) { throw "$test link failed." }
    }
    # The stream fixture owns the implementation for deterministic worker gates.
    $diagnosticStreamObjects = $objects | Where-Object { $_ -notmatch 'src_services_diagnostic_stream\.c\.o$' }
    & $compiler @flags (Join-Path $ideRoot 'tests\diagnostic_stream_test.c') @diagnosticStreamObjects @libraries -o (Join-Path $releaseRoot 'diagnostic_stream_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Diagnostic background stream fixture link failed.' }
    & $compiler @flags (Join-Path $ideRoot 'tests\diagnostic_paths_test.c') @objects @libraries -o (Join-Path $releaseRoot 'diagnostic_paths_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Diagnostic dependency digest fixture link failed.' }
    # This boundary fixture owns the real snapshot implementation.
    $reportObjects = $objects | Where-Object { $_ -notmatch 'src_services_language_snapshot\.c\.o$' }
    & $compiler @flags (Join-Path $ideRoot 'tests\snapshot_report_test.c') @reportObjects @libraries -o (Join-Path $releaseRoot 'snapshot_report_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Snapshot report boundary fixture link failed.' }
    & $compiler @flags (Join-Path $ideRoot 'tests\build_inputs_test.c') @objects @libraries -o (Join-Path $releaseRoot 'build_inputs_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Build input receipt test link failed.' }
    & $compiler @flags (Join-Path $ideRoot 'tests\task_path_test.c') @objects @libraries -o (Join-Path $releaseRoot 'task_path_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Task long path I/O test link failed.' }
    & $compiler @flags (Join-Path $ideRoot 'tests\task_history_test.c') @objects @libraries '-lpsapi' -o (Join-Path $releaseRoot 'task_history_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Task history retention test link failed.' }
    & $compiler @flags (Join-Path $ideRoot 'tests\task_stage_test.c') @objects @libraries -o (Join-Path $releaseRoot 'task_stage_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Task stage ownership test link failed.' }
    & $compiler @flags (Join-Path $ideRoot 'tests\package_stage_test.c') @objects @libraries -o (Join-Path $releaseRoot 'package_stage_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Package path stage protection test link failed.' }
    & $compiler '-std=c11' '-Wall' '-Wextra' '-Werror' '-O2' (Join-Path $ideRoot 'tests\task_program.c') '-lshell32' -o (Join-Path $releaseRoot 'xide_task_program.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Task program fixture compile failed.' }
    $resourceCompiler = (Get-Command windres -ErrorAction Stop).Source
    $toolchainResource = Join-Path $objectRoot 'toolchain_program.res.o'
    & $resourceCompiler (Join-Path $ideRoot 'tests\toolchain_program.rc') '-O' 'coff' '-o' $toolchainResource
    if ($LASTEXITCODE -ne 0) { throw 'Toolchain version resource fixture failed.' }
    & $compiler '-std=c11' '-Wall' '-Wextra' '-Werror' '-O2' (Join-Path $ideRoot 'tests\toolchain_program.c') $toolchainResource '-lshell32' '-o' (Join-Path $releaseRoot 'xide_toolchain_program.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Toolchain fixture compile failed.' }
    & $compiler '-std=c11' '-Wall' '-Wextra' '-Werror' '-O2' (Join-Path $ideRoot 'tests\language_program.c') '-lshell32' -o (Join-Path $releaseRoot 'xide_language_program.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Language protocol fixture compile failed.' }
    if ($EnableCLsp) {
    & $compiler @flags (Join-Path $ideRoot 'tests\c_language_program.c') @libraries -o (Join-Path $releaseRoot 'c_language_program.exe')
    if ($LASTEXITCODE -ne 0) { throw 'C transport fixture compile failed.' }
    }
    foreach ($test in @('native_edit_protection_test','rename_provider_test','language_input_batch_test','edit_candidate_test','native_edit_test','native_edit_async_test','native_edit_view_test','rename_prepare_view_test','edit_controller_test','edit_cancel_test','language_input_import_test','language_disk_guard_test','language_client_binding_test','edit_call_test','edit_request_scope_test','edit_request_test','edit_request_view_test','workspace_edit_aliases_test','source_barrier_view_test','source_jobs_lease_test','source_jobs_view_test','document_source_lease_test','toolchain_lease_test','language_client_lease_test','language_source_lease_test','tasks_lease_test','file_watch_lease_test','file_sync_lease_test','workspace_edit_transaction_test','workspace_edit_select_test','workspace_edit_journal_test','workspace_edit_write_test','workspace_edit_spool_test','workspace_edit_spool_guard_test','workspace_edit_file_export_test','workspace_edit_documents_test','document_publication_test','workspace_edit_positions_test','workspace_edit_positions_fault_test','document_revision_test','document_revision_view_test','document_revision_language_view_test','semantic_color_view_test','semantic_color_result_test','semantic_color_fault_test','semantic_color_worker_test','workspace_lifecycle_view_test','workspace_search_view_test','reference_results_test','references_view_test','call_hierarchy_view_test','generic_navigation_view_test','references_frame_test','analysis_catalog_test','analysis_configuration_view_test','analysis_context_test','analysis_project_context_test','semantic_lookup_test','language_refresh_test','automatic_diagnostics_view_test','completion_frame_test','lsp_receive_test','completion_result_test','signature_result_test','signature_view_test','signature_frame_test','sync_view_test','sync_plan_test','highlight_view_test','sdk_background_index_test','sdk_background_layout_test','sdk_background_view_test','highlight_result_test','editor_lsp_coordinates_test','document_sync_test','analysis_text_test','standalone_task_test','file_dialog_test','dialog_message_test','modal_open_latency_test','dialog_layout_test','catalog_source_view_test','path_context_test','state_repair_test','global_recovery_view_test','c_input_trace_test','c_record_layout_test','c_extension_test','c_input_directory_test','c_input_trace_view_test','c_header_context_view_test','find_view_test','find_follow_view_test','find_escape_test','find_options_view_test','find_boundaries_test','find_boundary_view_test','goto_view_test','c_draft_test','portable_view_test','c_bridge_map_test','c_bridge_definition_view_test','c_bridge_test','c_bridge_view_test','c_environment_test','c_language_test','c_language_view_test','c_completion_view_test','cpp_ls_view_test','completion_view_test','symbol_view_test','definition_view_test','snapshot_view_test','snapshot_check_test','lsp_test','language_view_test','toolchain_test','language_test','workbench_test','model_test','workspace_view_test','document_test','editor_view_test','editor_minimap_test','toolbar_test','process_test','process_workdir_test','task_test','project_test_test','project_test_view_test','task_view_test','task_responsiveness_test','task_pending_input_view_test','configuration_test','settings_test','settings_view_test','settings_menu_frame_test','dock_tabs_view_test','dock_windows_view_test','catalog_test','catalog_view_test','catalog_follow_test','help_document_test','state_test','session_test','input_test','font_test','window_test','dpi_test','ui_font_test','reading_test','recovery_test','recovery_backup_test','recovery_view_test','file_watch_test','source_watch_test','file_sync_test','task_save_watch_test','file_changes_view_test','actions_test','references_test','template_test','template_registry_test','template_view_test','file_rebind_test','rename_test','tree_rename_test','project_migration_test','project_migration_view_test','legacy_import_test','import_view_test','resource_view_test','resource_creation_test','resource_inputs_test','resource_text_test','resource_rebind_test','rename_checkpoint_test','migration_checkpoint_test','migration_store_test','help_render_test','help_viewport_test','frame_failure_test','runtime_failure_test','font_fallback_test','startup_alias_test','startup_stage_test','startup_cache_test') + @('form_codegen_test','form_property_roundtrip_test','form_view_test') + @('workspace_folders_test','rename_prepare_test','workspace_file_scope_test','language_optional_fields_test','file_association_test','catalog_job_test','startup_catalog_view_test','association_view_test','startup_services_test','data_language_test','data_language_view_test')) {
        if (-not $EnableCLsp -and $test -in @('c_input_trace_test','c_record_layout_test','c_extension_test','c_input_directory_test','c_input_trace_view_test','c_header_context_view_test','c_draft_test','c_bridge_definition_view_test','c_bridge_test','c_bridge_view_test','c_environment_test','c_language_test','c_language_view_test','c_completion_view_test','cpp_ls_view_test')) { continue }
        $testObjects = $objects
        if ($test -eq 'task_save_watch_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_services_file_sync\.c\.o$' } }
        if ($test -eq 'source_watch_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_platform_file_watch\.c\.o$' } }
        if ($test -eq 'analysis_context_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_analysis_context\.c\.o$' } }
        # The annotation oracle owns a local module and must never pass its handles to GUI controls.
        if ($test -eq 'language_client_binding_test') { $testObjects=@($objects | Where-Object { $_ -notlike '*src_services_language_client.c.o' }) }
        if ($test -eq 'lsp_receive_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_services_language_client\.c\.o$' } }
        if ($test -eq 'semantic_lookup_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_services_semantic_definition\.c\.o$' } }
        if ($test -eq 'signature_result_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_services_signature_result\.c\.o$' } }
        if ($test -in @('signature_view_test','signature_frame_test')) { $testObjects = $objects | Where-Object { $_ -notmatch 'src_ui_completion_view\.c\.o$' } }
        if ($test -eq 'completion_result_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_services_completion_result\.c\.o$' } }
        if ($test -eq 'sync_plan_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_services_(language_client|sync_plan)\.c\.o$' } }
        if ($test -eq 'sdk_background_index_test') { $testObjects = @() }
        if ($test -eq 'font_fallback_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_services_editor_font\.c\.o$' } }
        if ($test -in @('actions_test','help_viewport_test','frame_failure_test')) { $testObjects = $objects | Where-Object { $_ -notmatch 'src_app_xide_app\.c\.o$' } }
        if ($test -in @('rename_checkpoint_test','migration_checkpoint_test')) { $testObjects = $objects | Where-Object { $_ -notmatch 'src_ui_rename_view\.c\.o$' } }
        if ($test -eq 'resource_rebind_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_services_resource_rebind\.c\.o$' } }
        if ($test -eq 'source_jobs_lease_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_services_(template_generation|recovery)\.c\.o$' } }
        if ($test -eq 'source_jobs_view_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_ui_template_view\.c\.o$' } }
        if ($test -eq 'state_repair_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_platform_state_repair\.c\.o$' } }
        if ($test -eq 'file_association_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_platform_file_association\.c\.o$' } }
        if ($test -eq 'association_view_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_ui_association_view\.c\.o$' } }
        if ($test -eq 'startup_services_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_services_update_client\.c\.o$' } }
        # The native snapshot test compiles the real view to replay malformed responses.
        if ($test -eq 'reference_results_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_services_reference_results\.c\.o$' } }
        if ($test -in @('semantic_color_fault_test','semantic_color_worker_test')) { $testObjects = $objects | Where-Object { $_ -notmatch 'src_services_semantic_color_result\.c\.o$' } }
        if ($test -in @('document_revision_language_view_test','semantic_color_view_test','workspace_lifecycle_view_test','workspace_search_view_test','language_optional_fields_test','automatic_diagnostics_view_test','settings_menu_frame_test','snapshot_view_test','definition_view_test','symbol_view_test','highlight_view_test','sync_view_test','references_view_test','call_hierarchy_view_test','generic_navigation_view_test','references_frame_test')) { $testObjects = $objects | Where-Object { $_ -notmatch 'src_ui_language_view\.c\.o$' } }
        if ($test -eq 'c_record_layout_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_services_c_bridge\.c\.o$' } }
        if ($test -in @('c_bridge_test','c_extension_test')) { $testObjects = $objects | Where-Object { $_ -notmatch 'src_services_c_completion_job\.c\.o$' } }
        if ($test -in @('c_bridge_view_test','cpp_ls_view_test')) { $testObjects = $objects | Where-Object { $_ -notmatch 'src_ui_c_(language|completion)_view\.c\.o$' } }
        if ($test -in @('c_language_view_test','c_input_trace_view_test','c_header_context_view_test','c_bridge_definition_view_test','portable_view_test')) { $testObjects = $objects | Where-Object { $_ -notmatch 'src_ui_c_language_view\.c\.o$' } }
        if ($test -eq 'c_completion_view_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_ui_c_completion_view\.c\.o$' } }
        if ($test -in @('c_language_test','c_draft_test')) { $testObjects = $objects | Where-Object { $_ -notmatch 'src_services_c_language\.c\.o$' } }
        if ($test -eq 'language_refresh_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_lang_languages\.c\.o$' } }
        if ($test -eq 'completion_frame_test') { $testObjects = $objects | Where-Object { $_ -notmatch 'src_ui_completion_view\.c\.o$' } }
        if ($test -in @('completion_view_test','analysis_configuration_view_test','document_revision_view_test')) { $testObjects = $objects | Where-Object { $_ -notmatch 'src_ui_completion_view\.c\.o$' } }
        if ($test -eq 'model_test') { $testObjects = $objects | Where-Object { $_ -match 'src_(platform_path|platform_file_io|model_workspace)\.c\.o$' } }
        $extraTestFlags=@(); $extraTestSources=@()
        if ($test -eq 'document_source_lease_test') { $testObjects=@($objects | Where-Object { $_ -notlike '*src_editor_documents.c.o' }); $extraTestFlags=@('-Wl,--wrap=malloc','-Wl,--wrap=calloc','-Wl,--wrap=realloc','-Wl,--wrap=free','-Wl,--wrap=xideTextFileRead','-Wl,--wrap=xidePathResolve','-Wl,--wrap=__imp_xrtFileReadAllLimit','-Wl,--wrap=__imp_xrtFileWriteAtomic') }
        if ($test -eq 'source_jobs_lease_test') { $extraTestFlags=@('-Wl,--wrap=malloc','-Wl,--wrap=calloc','-Wl,--wrap=free','-Wl,--wrap=__imp_CreateThread','-Wl,--wrap=__imp_ReadFile','-Wl,--wrap=__imp_WriteFile') }
        if ($test -eq 'source_jobs_view_test') { $extraTestFlags=@('-Wl,--wrap=__imp_CreateThread') }
        if ($test -eq 'toolchain_lease_test') { $testObjects=@($objects | Where-Object { $_ -notmatch 'src_(services_toolchain|ui_toolchain_view)\.c\.o$' }); $extraTestFlags=@('-Wl,--wrap=malloc','-Wl,--wrap=calloc','-Wl,--wrap=free','-Wl,--wrap=__imp_CreateThread','-Wl,--wrap=__imp_ReadFile') }
        if ($test -eq 'workspace_edit_positions_fault_test') { $extraTestFlags=@('-DXIDE_GUI_DLL_ALLOCATION_PROBE=1','-Wl,--wrap=__imp_xrtMalloc','-Wl,--wrap=__imp_xrtCalloc') }
        if ($test -eq 'workspace_edit_documents_test') { $extraTestFlags=@('-Wl,--wrap=__imp_xrtMalloc','-Wl,--wrap=__imp_xrtCalloc') }
        if ($test -eq 'workspace_edit_file_export_test') { $extraTestFlags=@('-Wl,--wrap=__imp_ReadFile','-Wl,--wrap=__imp_WriteFile') }
        if ($test -eq 'language_client_lease_test') { $testObjects=@($objects | Where-Object { $_ -notlike '*src_services_language_client.c.o' }); $extraTestFlags=@('-Wl,--wrap=malloc','-Wl,--wrap=calloc','-Wl,--wrap=free','-Wl,--wrap=__imp_CreateThread','-Wl,--wrap=xideProcessWrite','-Wl,--wrap=__imp_xrtValueRelease') }
        if ($test -eq 'source_barrier_view_test') { $testObjects=@($objects | Where-Object { $_ -notmatch 'src_ui_(language_view|completion_view)\.c\.o$' }); $extraTestSources=@((Join-Path $ideRoot 'tests\language_source_completion_probe.c')); $extraTestFlags=@('-Wl,--wrap=malloc','-Wl,--wrap=__imp_CreateThread','-Wl,--wrap=xideDocumentsSuspendSources','-Wl,--wrap=xideSourceJobsSuspend','-Wl,--wrap=xideTasksSuspend','-Wl,--wrap=xideToolchainsSuspend','-Wl,--wrap=xideFileSyncSuspend','-Wl,--wrap=xideLanguageSourcesSuspend','-Wl,--wrap=xideFileSyncResume','-Wl,--wrap=xideLanguageSourcesRelease') }
        if ($test -eq 'language_source_lease_test') { $testObjects=@($objects | Where-Object { $_ -notmatch 'src_ui_(language_view|completion_view)\.c\.o$' }); $extraTestSources=@((Join-Path $ideRoot 'tests\language_source_completion_probe.c')); $extraTestFlags=@('-Wl,--wrap=__imp_xrtReadFull') }
        if ($test -eq 'tasks_lease_test') { $testObjects=@($objects | Where-Object { $_ -notlike '*src_services_tasks.c.o' }); $extraTestFlags=@('-Wl,--wrap=malloc','-Wl,--wrap=calloc','-Wl,--wrap=free','-Wl,--wrap=__imp_CreateThread') }
        if ($test -eq 'file_watch_lease_test') { $extraTestFlags=@('-Wl,--wrap=malloc','-Wl,--wrap=free','-Wl,--wrap=__imp_ReadFile') }
        if ($test -eq 'file_sync_lease_test') { $testObjects=@($objects | Where-Object { $_ -notlike '*src_services_file_sync.c.o' }); $extraTestFlags=@('-Wl,--wrap=malloc','-Wl,--wrap=__imp_ReadFile') }
        if ($test -eq 'rename_provider_test') { $testObjects=@($objects | Where-Object { $_ -notlike '*src_services_rename_scope.c.o' }) }
        if ($test -eq 'workspace_folders_test') { $testObjects=@($objects | Where-Object { $_ -notlike '*src_protocol_workspace_folders.c.o' }) }
        if ($test -eq 'rename_prepare_test') { $testObjects=@($objects | Where-Object { $_ -notlike '*src_services_rename_prepare.c.o' }) }
        if ($test -in @('language_disk_guard_test','language_input_import_test','language_input_batch_test')) { $testObjects=@($objects | Where-Object { $_ -notlike '*src_services_language_snapshot.c.o' }) }
        if ($test -in @('native_edit_view_test','rename_prepare_view_test')) { $testObjects=@($objects | Where-Object { $_ -notlike '*src_ui_language_view.c.o' }); $extraTestFlags=@('-Wl,--wrap=__imp_xgeRequestQuit','-Wl,--wrap=xideWorkspaceQuitRequest','-Wl,--wrap=__imp_xuiTreeViewCreate','-Wl,--wrap=__imp_xuiTreeViewSetNodes','-Wl,--wrap=xideEditControllerSend','-Wl,--wrap=xideNativeEditPrepare','-Wl,--wrap=xideNativeEditApply','-Wl,--wrap=xideNativeEditFinish','-Wl,--wrap=xideSourceJobsSuspend','-Wl,--wrap=xideSourceBarrierResume','-Wl,--wrap=xideFileSyncResume','-Wl,--wrap=__imp_xrtReadFull','-Wl,--wrap=__imp_xrtCondWait','-Wl,--wrap=__imp_WriteFile','-Wl,--wrap=__imp_FlushFileBuffers') }
        if ($test -eq 'native_edit_async_test') { $extraTestFlags=@('-Wl,--wrap=xideNativeEditPrepare','-Wl,--wrap=xideNativeEditStage','-Wl,--wrap=xideNativeEditApply','-Wl,--wrap=xideNativeEditFinish','-Wl,--wrap=xideNativeEditDestroy','-Wl,--wrap=__imp_xrtReadFull','-Wl,--wrap=__imp_xrtCondWait','-Wl,--wrap=__imp_WriteFile','-Wl,--wrap=__imp_FlushFileBuffers') }
        if ($test -eq 'native_edit_test') { $extraTestFlags=@('-Wl,--wrap=__imp_xrtReadFull','-Wl,--wrap=__imp_WriteFile','-Wl,--wrap=__imp_FlushFileBuffers') }
        if ($test -eq 'edit_controller_test') { $extraTestFlags=@('-Wl,--wrap=xideEditCallCreate','-Wl,--wrap=xideEditCandidatePrepare','-Wl,--wrap=__imp_xrtReadFull') }
        if ($test -eq 'edit_cancel_test') { $extraTestFlags=@('-Wl,--wrap=xideLanguageBatchSendBound','-Wl,--wrap=xideLspFrame') }
        if ($test -eq 'edit_request_test') { $extraTestFlags=@('-Wl,--wrap=__imp_xrtMalloc','-Wl,--wrap=__imp_xrtCalloc','-Wl,--wrap=xlsTextCreate') }
        if ($test -eq 'edit_request_view_test') { $extraTestFlags=@('-Wl,--wrap=xideEditControllerSend') }
        if ($test -eq 'edit_request_view_test') { $testObjects=@($objects | Where-Object { $_ -notlike '*src_ui_language_view.c.o' }) }
        if ($test -eq 'native_edit_protection_test') { $extraTestFlags=@('-Wl,--wrap=malloc','-Wl,--wrap=calloc','-Wl,--wrap=__imp_xrtCalloc','-Wl,--wrap=__imp_CreateFileW') }
        if ($test -eq 'workspace_edit_aliases_test') { $extraTestFlags=@('-Wl,--wrap=malloc','-Wl,--wrap=calloc','-Wl,--wrap=__imp_xrtMalloc','-Wl,--wrap=__imp_xrtCalloc','-Wl,--wrap=__imp_ReadFile') }
        if ($test -eq 'workspace_edit_transaction_test') { $extraTestFlags=@('-Wl,--wrap=__imp_xrtMalloc','-Wl,--wrap=__imp_xrtCalloc','-Wl,--wrap=__imp_UnlockFileEx','-Wl,--wrap=__imp_WriteFile','-Wl,--wrap=__imp_FlushFileBuffers') }
        if ($test -eq 'workspace_edit_select_test') { $extraTestFlags=@('-Wl,--wrap=malloc','-Wl,--wrap=xrtCalloc','-Wl,--wrap=xrtArrayResize','-Wl,--wrap=xlsTextCreate','-Wl,--wrap=xlsTextData') }
        if ($test -eq 'workspace_edit_journal_test') { $extraTestFlags=@('-Wl,--wrap=__imp_WriteFile','-Wl,--wrap=__imp_FlushFileBuffers','-Wl,--wrap=__imp_ReadFile') }
        if ($test -eq 'workspace_edit_write_test') { $extraTestFlags=@('-Wl,--wrap=__imp_WriteFile','-Wl,--wrap=__imp_FlushFileBuffers','-Wl,--wrap=__imp_SetEndOfFile','-Wl,--wrap=__imp_SetFileTime') }
        if ($test -eq 'workspace_edit_spool_guard_test') { $extraTestFlags=@('-Wl,--wrap=__imp_xrtFileWriteAtomic','-Wl,--wrap=__imp_FlushFileBuffers','-Wl,--wrap=__imp_WriteFile') }
        if ($test -eq 'document_publication_test') { $extraTestFlags=@('-Wl,--wrap=__imp_xrtMalloc','-Wl,--wrap=__imp_xrtCalloc','-Wl,--wrap=__imp_xrtRefRetain','-Wl,--wrap=__imp_xrtRefRelease') }
        & $compiler @flags (Join-Path $ideRoot ('tests\'+$test+'.c')) @extraTestSources @testObjects @libraries @extraTestFlags -o (Join-Path $releaseRoot ($test+'.exe'))
        if ($LASTEXITCODE -ne 0) { throw "Test link failed: $test" }
    }
    $languageViewObjects = $objects | Where-Object { $_ -notmatch 'src_ui_language_view\.c\.o$' }
    foreach ($fixture in @('formatting_view_test','selection_view_test')) {
        & $compiler @flags (Join-Path $ideRoot ('tests\'+$fixture+'.c')) @languageViewObjects @libraries -o (Join-Path $releaseRoot ($fixture+'.exe'))
        if ($LASTEXITCODE -ne 0) { throw "IDE fixture link failed: $fixture" }
    }
    if ($xuiInlays) {
        & $compiler @flags (Join-Path $ideRoot 'tests\inlay_view_test.c') @languageViewObjects @libraries -o (Join-Path $releaseRoot 'inlay_view_test.exe')
        if ($LASTEXITCODE -ne 0) { throw 'IDE inlay hint fixture link failed.' }
    }
}
Write-Output "Built: $(Join-Path $releaseRoot 'xlang_ide.exe') ($Configuration)"

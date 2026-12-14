[CmdletBinding()]
param([ValidateSet('Debug','Release')][string]$Configuration='Debug', [switch]$SkipBuild, [switch]$SkipRender, [string]$CompilerPath, [string]$CompletionCompilerPath, [string]$CServerPath, [string]$CInputTraceServerPath, [string]$BridgeCompilerPath, [string]$MappingCompilerPath, [string]$PortablePackagePath, [string]$BuildInputCompilerPath, [string]$TestRoot, [string]$TypeFactsCompilerPath, [string]$PublicTypeCompilerPath, [string]$ClassScalarCompilerPath, [string]$NativeScalarCompilerPath, [switch]$NativeDebugTrace, [string]$CServerMaterialsManifest, [string]$NativeAggregateCompilerPath, [string]$NativeExtensionCompilerPath, [string]$ReleaseDirectory='', [switch]$EnableCLsp)
$ErrorActionPreference='Stop'
$ideRoot=Split-Path -Parent $PSScriptRoot
$releaseRoot=if ($ReleaseDirectory) { [IO.Path]::GetFullPath($ReleaseDirectory) } else { Join-Path $ideRoot ('build\'+$Configuration+'\release') }
$testRoot=if ($TestRoot) { [IO.Path]::GetFullPath($TestRoot) } else { Join-Path $ideRoot 'build\tests' }
[void](New-Item -ItemType Directory -Path $testRoot -Force)
$projectTestRoot = Join-Path $testRoot ('project-tests-'+[Guid]::NewGuid().ToString('N'))
if (-not $SkipBuild) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'build.ps1') -Configuration $Configuration -Tests -ReleaseDirectory $releaseRoot -EnableCLsp:$EnableCLsp
    if ($LASTEXITCODE -ne 0) { throw 'Build failed.' }
}
& python -X utf8 -B (Join-Path $PSScriptRoot 'check_lsp_folding.py') --server (Join-Path $releaseRoot 'xlang-ls.exe') --output (Join-Path $testRoot ('resident-folding-'+[Guid]::NewGuid().ToString('N')))
if ($LASTEXITCODE -ne 0) { throw 'Resident native folding, cache and cancellation gate failed.' }
& python -X utf8 -B (Join-Path $PSScriptRoot 'check_lsp_native_completion.py') --server (Join-Path $releaseRoot 'xlang-ls.exe') --output (Join-Path $testRoot ('native-completion-'+[Guid]::NewGuid().ToString('N')))
if ($LASTEXITCODE -ne 0) { throw 'Native semantic completion, source guards and cancellation gate failed.' }
& python -X utf8 -B (Join-Path $PSScriptRoot 'check_lsp_namespace_completion.py') --server (Join-Path $releaseRoot 'xlang-ls.exe') --output (Join-Path $testRoot ('namespace-completion-'+[Guid]::NewGuid().ToString('N')))
if ($LASTEXITCODE -ne 0) { throw 'Native namespace exports, semantic overloads and source guards gate failed.' }
& python -X utf8 -B (Join-Path $PSScriptRoot 'check_lsp_analysis_configuration.py') --server (Join-Path $releaseRoot 'xlang-ls.exe') --output (Join-Path $testRoot ('analysis-configuration-'+[Guid]::NewGuid().ToString('N')))
if ($LASTEXITCODE -ne 0) { throw 'Configured native analysis, disk entry and configuration fencing gate failed.' }
& (Join-Path $releaseRoot 'analysis_catalog_test.exe')
if ($LASTEXITCODE -ne 0) { throw 'Analysis context wire/catalog ownership and selection gate failed.' }
$configurationCompiler = if ($CompilerPath) { $CompilerPath } else { Join-Path $releaseRoot 'absent-executor\xl.exe' }
& (Join-Path $releaseRoot 'analysis_configuration_view_test.exe') (Join-Path $testRoot ('analysis-configuration-view-'+[Guid]::NewGuid().ToString('N'))) $configurationCompiler
if ($LASTEXITCODE -ne 0) { throw 'IDE project/configuration analysis routing gate failed.' }
& python -X utf8 -B (Join-Path $PSScriptRoot 'check_lsp_native_analysis.py') --server (Join-Path $releaseRoot 'xlang-ls.exe') --output (Join-Path $testRoot ('native-analysis-'+[Guid]::NewGuid().ToString('N')))
if ($LASTEXITCODE -ne 0) { throw 'Native semantic/IR diagnostics, guarded index and navigation gate failed.' }
& python -X utf8 -B (Join-Path $PSScriptRoot 'check_lsp_diagnostic_dependencies.py') --server (Join-Path $releaseRoot 'xlang-ls.exe') --receiver (Join-Path $releaseRoot 'diagnostic_dependencies_test.exe') --receiver (Join-Path $releaseRoot 'diagnostic_stream_test.exe') --output (Join-Path $testRoot ('diagnostic-dependencies-'+[Guid]::NewGuid().ToString('N')))
if ($LASTEXITCODE -ne 0) { throw 'Shared exact diagnostic dependency dictionary gate failed.' }
& python -X utf8 -B (Join-Path $PSScriptRoot 'check_lsp_overlay_proofs.py') --server (Join-Path $releaseRoot 'xlang-ls.exe') --output (Join-Path $testRoot ('diagnostic-overlay-proofs-'+[Guid]::NewGuid().ToString('N')))
if ($LASTEXITCODE -ne 0) { throw 'Causal diagnostic overlay input proof gate failed.' }
if ($NativeExtensionCompilerPath -and $EnableCLsp) {
    if (-not $CServerPath) { throw 'Native extension checks require CServerPath.' }
    & python -X utf8 (Join-Path $PSScriptRoot 'check_c_extensions.py') --compiler $NativeExtensionCompilerPath --server $CServerPath --fixture (Join-Path $releaseRoot 'c_extension_test.exe') --output (Join-Path $testRoot 'c-extensions')
    if ($LASTEXITCODE -ne 0) { throw 'Actual extension imports, stdio execution and IDE C context checks failed.' }
}
if ($NativeAggregateCompilerPath -and $EnableCLsp) {
    if (-not $CServerPath -or -not $CompilerPath) { throw 'Native aggregate checks require CServerPath and the legacy CompilerPath.' }
    & python -X utf8 (Join-Path $PSScriptRoot 'check_c_native_aggregates.py') --compiler $NativeAggregateCompilerPath --server $CServerPath --fixture (Join-Path $releaseRoot 'c_bridge_test.exe') --legacy $CompilerPath --output (Join-Path $testRoot 'c-native-aggregates')
    if ($LASTEXITCODE -ne 0) { throw 'Actual TCC aggregate layout and IDE C bridge comparison failed.' }
}
if ($NativeScalarCompilerPath -and $EnableCLsp) {
    if (-not $CServerPath -or -not $CompilerPath) { throw 'Native C scalar checks require CServerPath and the legacy CompilerPath.' }
    & python (Join-Path $PSScriptRoot 'check_c_native_scalars.py') --compiler $NativeScalarCompilerPath --server $CServerPath --fixture (Join-Path $releaseRoot 'c_bridge_test.exe') --legacy $CompilerPath --output (Join-Path $testRoot 'c-native-scalars')
    if ($LASTEXITCODE -ne 0) { throw 'Actual TCC scalar target and IDE C bridge comparison failed.' }
}
if ($CServerMaterialsManifest -and $EnableCLsp) {
    & python -X utf8 (Join-Path $PSScriptRoot 'check_c_server_materials.py') --manifest $CServerMaterialsManifest --output (Join-Path $testRoot 'c-server-materials')
    if ($LASTEXITCODE -ne 0) { throw 'Selected C server material integrity gate failed.' }
}
if ($CInputTraceServerPath -and $EnableCLsp) {
    & (Join-Path $releaseRoot 'c_input_trace_test.exe') (Join-Path $testRoot 'c-input-trace') $CInputTraceServerPath
    if ($LASTEXITCODE -ne 0) { throw 'Real compiler-observed C input trace gate failed.' }
    & (Join-Path $releaseRoot 'c_input_trace_view_test.exe') (Join-Path $testRoot 'c-input-trace-ui') $CInputTraceServerPath
    if ($LASTEXITCODE -ne 0) { throw 'Native compiler-observed C input trace gate failed.' }
    & (Join-Path $releaseRoot 'c_header_context_view_test.exe') (Join-Path $testRoot 'c-header-context-ui') $CInputTraceServerPath
    if ($LASTEXITCODE -ne 0) { throw 'Native C navigation project context gate failed.' }
} else { Write-Output 'Real C input trace gates omitted: CInputTraceServerPath was not supplied.' }
if ($ClassScalarCompilerPath) {
    & python (Join-Path $PSScriptRoot 'check_class_scalar_abi.py') --compiler $ClassScalarCompilerPath
    if ($LASTEXITCODE -ne 0) { throw 'Actual class C scalar defaults, projection and mixed execution gate failed.' }
}
if ($NativeDebugTrace) {
    & python (Join-Path $PSScriptRoot 'check_native_test_debug.py') --output (Join-Path $testRoot ('native-debug-contracts-'+[Guid]::NewGuid().ToString('N')))
    if ($LASTEXITCODE -ne 0) { throw 'Native debugger observation contracts failed.' }
}
if ($TypeFactsCompilerPath) {
    & python (Join-Path $PSScriptRoot 'check_type_facts.py') --compiler $TypeFactsCompilerPath
    if ($LASTEXITCODE -ne 0) { throw 'Real compiler type declaration/reference fact gate failed.' }
    & python (Join-Path $PSScriptRoot 'check_type_navigation.py') --compiler $TypeFactsCompilerPath --type-facts
    if ($LASTEXITCODE -ne 0) { throw 'Extended compiler type navigation compatibility gate failed.' }
    & (Join-Path $releaseRoot 'definition_view_test.exe') (Join-Path $testRoot 'type-facts-ui') $TypeFactsCompilerPath 'type-facts'
    if ($LASTEXITCODE -ne 0) { throw 'Native protocol/base/generic type navigation gate failed.' }
}
if ($PublicTypeCompilerPath -and $EnableCLsp) {
    if (-not $CServerPath) { throw 'Public C type navigation gates require CServerPath.' }
    & python (Join-Path $PSScriptRoot 'check_public_type_map.py') --compiler $PublicTypeCompilerPath
    if ($LASTEXITCODE -ne 0) { throw 'Actual public C type emission and mixed execution gate failed.' }
    & (Join-Path $releaseRoot 'c_bridge_map_test.exe') (Join-Path $testRoot 'public-type-map') $PublicTypeCompilerPath 'public-types'
    if ($LASTEXITCODE -ne 0) { throw 'Public C type source identity validation gate failed.' }
    & (Join-Path $releaseRoot 'c_bridge_definition_view_test.exe') (Join-Path $testRoot 'public-type-definition-ui') $CServerPath $PublicTypeCompilerPath 'public-types'
    if ($LASTEXITCODE -ne 0) { throw 'Native C typedef/tag to xlang nominal type navigation gate failed.' }
} else { Write-Output 'Public C type navigation gates omitted: PublicTypeCompilerPath was not supplied.' }
if ($BridgeCompilerPath -and $EnableCLsp) {
    if (-not $CServerPath -or -not $CompilerPath) { throw 'Automatic bridge gates require CServerPath and a legacy CompilerPath.' }
    & (Join-Path $releaseRoot 'c_bridge_test.exe') (Join-Path $testRoot 'c-bridge') $CServerPath $BridgeCompilerPath $CompilerPath
    if ($LASTEXITCODE -ne 0) { throw 'Real automatic C/xlang bridge backend gate failed.' }
    & (Join-Path $releaseRoot 'c_bridge_view_test.exe') (Join-Path $testRoot 'c-bridge-ui') $CServerPath $BridgeCompilerPath
    if ($LASTEXITCODE -ne 0) { throw 'Native automatic C/xlang bridge gate failed.' }
} else { Write-Output 'Automatic C/xlang bridge gate omitted: BridgeCompilerPath was not supplied.' }
if ($MappingCompilerPath -and $EnableCLsp) {
    if (-not $CServerPath) { throw 'Cross-language definition gates require CServerPath.' }
    & (Join-Path $releaseRoot 'c_bridge_map_test.exe') (Join-Path $testRoot 'c-bridge-map') $MappingCompilerPath
    if ($LASTEXITCODE -ne 0) { throw 'Real C declaration source mapping gate failed.' }
    & (Join-Path $releaseRoot 'c_bridge_definition_view_test.exe') (Join-Path $testRoot 'c-bridge-definition-ui') $CServerPath $MappingCompilerPath
    if ($LASTEXITCODE -ne 0) { throw 'Native C to xlang definition navigation gate failed.' }
} else { Write-Output 'C to xlang definition gates omitted: MappingCompilerPath was not supplied.' }
if ($EnableCLsp) {
$cEnvironmentArguments=@((Join-Path $testRoot 'c-environment'))
if ($CServerPath) { $cEnvironmentArguments += $CServerPath; if ($CompilerPath) { $cEnvironmentArguments += $CompilerPath } }
& (Join-Path $releaseRoot 'c_environment_test.exe') @cEnvironmentArguments
if ($LASTEXITCODE -ne 0) { throw 'C analysis configuration and forced input gate failed.' }
$cArguments=@((Join-Path $testRoot 'c-language'))
if ($CServerPath) { $cArguments += $CServerPath }
& (Join-Path $releaseRoot 'c_language_test.exe') @cArguments
if ($LASTEXITCODE -ne 0) { throw 'C language session gate failed.' }
if ($CServerPath) {
    & (Join-Path $releaseRoot 'c_draft_test.exe') (Join-Path $testRoot 'c-drafts') $CServerPath
    if ($LASTEXITCODE -ne 0) { throw 'Real C immutable draft startup gate failed.' }
    & (Join-Path $releaseRoot 'c_language_view_test.exe') (Join-Path $testRoot 'c-semantic-ui') $CServerPath
    if ($LASTEXITCODE -ne 0) { throw 'Native C semantics gate failed.' }
    & (Join-Path $releaseRoot 'c_completion_view_test.exe') (Join-Path $testRoot 'c-completion-ui') $CServerPath
    if ($LASTEXITCODE -ne 0) { throw 'Native C completion gate failed.' }
}
}
foreach ($test in @('semantic_lookup_test','language_refresh_test','language_test','resource_text_test','workbench_test','catalog_view_test')) {
    & (Join-Path $releaseRoot ($test+'.exe'))
    if ($LASTEXITCODE -ne 0) { throw "$test failed." }
}
& python -X utf8 (Join-Path $PSScriptRoot 'check_startup_cache.py') --fixture (Join-Path $releaseRoot 'startup_cache_test.exe') --output (Join-Path $testRoot 'startup-cache')
if ($LASTEXITCODE -ne 0) { throw 'Startup cache ownership and actual interrupted-parent lease gate failed.' }
$highlightCompiler=if ($CompilerPath) { $CompilerPath } else { Join-Path $releaseRoot 'absent-executor\xl.exe' }
& python -X utf8 -B (Join-Path $PSScriptRoot 'check_highlight_view.py') --fixture (Join-Path $releaseRoot 'highlight_view_test.exe') --compiler $highlightCompiler --output (Join-Path $testRoot ('document-highlights-'+[Guid]::NewGuid().ToString('N')))
if ($LASTEXITCODE -ne 0) { throw 'IDE semantic document highlight requests, guards, capacity and pixel gate failed.' }
$guiInputs = Join-Path $ideRoot ('build\'+$Configuration+'\gui-build-inputs.json')
if ((Test-Path -LiteralPath $guiInputs) -and
    '-DXIDE_ENABLE_XUI_INLAYS=1' -in (Get-Content -Raw -LiteralPath $guiInputs | ConvertFrom-Json).flags) {
    & (Join-Path $releaseRoot 'inlay_view_test.exe') (Join-Path $testRoot ('inlay-view-'+[Guid]::NewGuid().ToString('N'))) $highlightCompiler
    if ($LASTEXITCODE -ne 0) { throw 'IDE visible inlay requests and stale response gate failed.' }
}
& (Join-Path $releaseRoot 'completion_frame_test.exe') (Join-Path $testRoot 'completion-frames') $highlightCompiler
if ($LASTEXITCODE -ne 0) { throw 'Actual application-frame completion input/render gate failed.' }
& (Join-Path $releaseRoot 'automatic_diagnostics_view_test.exe') (Join-Path $testRoot 'automatic-diagnostics-ui') (Join-Path $releaseRoot 'absent-executor\xl.exe')
if ($LASTEXITCODE -ne 0) { throw 'Default automatic diagnostic UI, ownership and backpressure gate failed.' }
$settingsMenuRoot = Join-Path $testRoot 'settings-menu-frames'
New-Item -ItemType Directory -Force -Path $settingsMenuRoot | Out-Null
$settingsMenuCompiler = if ($CompilerPath) { $CompilerPath } else { Join-Path $releaseRoot 'xl.exe' }
& (Join-Path $releaseRoot 'settings_menu_frame_test.exe') $settingsMenuRoot $settingsMenuCompiler
if ($LASTEXITCODE -ne 0) { throw 'Settings menus with default automatic diagnostics failed.' }
& (Join-Path $releaseRoot 'snapshot_report_test.exe')
if ($LASTEXITCODE -ne 0) { throw 'Overlay source report integrity gate failed.' }
& (Join-Path $releaseRoot 'diagnostic_paths_test.exe')
if ($LASTEXITCODE -ne 0) { throw 'Diagnostic dependency digest gate failed.' }
foreach ($fixture in @('diagnostic_dependencies_test','diagnostic_notice_test','diagnostic_stream_test')) {
    & (Join-Path $releaseRoot ($fixture+'.exe'))
    if ($LASTEXITCODE -ne 0) { throw "$fixture failed." }
}
& (Join-Path $releaseRoot 'language_optional_fields_test.exe') 'all'
if ($LASTEXITCODE -ne 0) { throw 'LSP optional fields and receipt probes failed.' }
if ($CompilerPath) {
    foreach ($feature in @('formatting','selection')) {
        $fixturePath = Join-Path $releaseRoot ($feature+'_view_test.exe')
        & $fixturePath (Join-Path $testRoot ($feature+'-automatic')) $CompilerPath
        if ($LASTEXITCODE -ne 0) { throw "Automatic-sync fixture failed: $feature" }
        & $fixturePath (Join-Path $testRoot ($feature+'-on-demand')) $CompilerPath --manual
        if ($LASTEXITCODE -ne 0) { throw "On-demand fixture failed: $feature" }
    }
}
& python -X utf8 (Join-Path $PSScriptRoot 'check_sdk_backgrounds.py') --fixture (Join-Path $releaseRoot 'sdk_background_view_test.exe') --output (Join-Path $testRoot ('sdk-background-pixels-'+[Guid]::NewGuid().ToString('N')))
if ($LASTEXITCODE -ne 0) { throw 'SDK background indicator pixel gate failed.' }
& (Join-Path $releaseRoot 'form_codegen_test.exe')
if ($LASTEXITCODE -ne 0) { throw 'Form source generation and repeat-load fixture failed.' }
& (Join-Path $releaseRoot 'form_property_roundtrip_test.exe') > (Join-Path $testRoot 'form-property-roundtrip.tsv')
if ($LASTEXITCODE -ne 0) { throw 'Form property round-trip fixture failed.' }
foreach ($fixture in @(@('form_view_test','form-designer'),@('analysis_context_test','analysis-context'),@('analysis_project_context_test','analysis-project-context'),@('lsp_receive_test','lsp-receive'),@('completion_result_test','completion-result'),@('sync_view_test','sync-view'),@('sync_plan_test','sync-plan'),@('sdk_background_index_test','sdk-background-index'),@('sdk_background_layout_test','sdk-background-layout'),@('highlight_result_test','highlight-result'),@('editor_lsp_coordinates_test','editor-lsp-coordinates'),@('document_sync_test','document-sync'),@('analysis_text_test','analysis-text'),@('file_dialog_test','file-dialogs'),@('dialog_message_test','dialog-message-ui'),@('modal_open_latency_test','modal-open-latency'),@('dialog_layout_test','dialog-layout-ui'),@('catalog_source_view_test','catalog-source-ui'),@('startup_stage_test','startup-stage'),@('state_repair_test','state-repairs'),@('global_recovery_view_test','global-recovery-ui'),@('c_input_trace_test','c-input-trace'),@('c_record_layout_test','c-record-layout'),@('c_input_directory_test','c-input-directories'),@('model_test','models'),@('workspace_view_test','workspace-ui'),@('document_test','documents'),@('editor_view_test','editor-ui'),@('editor_minimap_test','editor-minimap'),@('toolbar_test','toolbar'),@('process_test','processes'),@('task_view_test','task-ui'),@('task_responsiveness_test','task-responsiveness'),@('task_pending_input_view_test','task-pending-input-ui'),@('standalone_task_test','standalone-tasks'),@('project_test_test','project-tests'),@('project_test_view_test','project-test-ui'),@('configuration_test','configurations'),@('settings_test','settings'),@('recent_history_test','recent-history'),@('home_view_test','home'),@('settings_view_test','settings-view'),@('dock_tabs_view_test','dock-tabs-view'),@('dock_windows_view_test','dock-windows-view'),@('catalog_test','catalog'),@('catalog_follow_test','catalog-follow'),@('help_document_test','help'),@('help_render_test','help-render'),@('help_viewport_test','help-viewport'),@('state_test','state'),@('session_test','sessions'),@('input_test','input'),@('font_test','fonts'),@('window_test','windows'),@('dpi_test','dpi'),@('ui_font_test','ui-fonts'),@('reading_test','reading'),@('recovery_test','recovery'),@('migration_store_test','migration-store'),@('recovery_backup_test','recovery-backups'),@('recovery_view_test','recovery-ui'),@('file_watch_test','file-watch'),@('file_sync_test','file-sync'),@('file_changes_view_test','file-changes-ui'),@('actions_test','actions'),@('find_view_test','find-ui'),@('find_follow_view_test','find-follow-ui'),@('find_escape_test','find-escapes'),@('find_options_view_test','find-options-ui'),@('find_boundaries_test','find-boundaries'),@('find_boundary_view_test','find-boundaries-ui'),@('goto_view_test','goto-ui'),@('references_test','references'),@('template_test','templates'),@('template_view_test','template-ui'),@('file_rebind_test','file-rebind'),@('rename_test','rename'),@('tree_rename_test','tree-rename'),@('resource_rebind_test','resource-rename'),@('project_migration_test','project-migration'),@('project_migration_view_test','project-migration-ui'),@('legacy_import_test','legacy-import'),@('import_view_test','legacy-import-ui'),@('resource_view_test','resources-ui'),@('resource_creation_test','resource-create-ui'),@('toolchain_test','toolchains-ui'),@('symbol_view_test','language-symbol-ui'),@('definition_view_test','language-definition-ui'),@('snapshot_view_test','language-snapshot-ui'),@('snapshot_check_test','language-snapshots'),@('lsp_test','language-protocol'),@('language_view_test','language-ui'))) {
    if (-not $EnableCLsp -and $fixture[0] -in @('c_input_trace_test','c_record_layout_test','c_input_directory_test')) { continue }
    $fixtureArguments=@((Join-Path $testRoot $fixture[1]))
    if ($fixture[0] -eq 'form_view_test' -and $CompilerPath) { $fixtureArguments += $CompilerPath }
    if ($fixture[0] -in @('task_pending_input_view_test','standalone_task_test')) {
        if (-not $BuildInputCompilerPath) { Write-Output 'Actual pending build input UI gate omitted: BuildInputCompilerPath was not supplied.'; continue }
        $fixtureArguments += $BuildInputCompilerPath
    }
    if ($fixture[0] -eq 'sync_view_test') { $fixtureArguments += $highlightCompiler }
    if ($fixture[0] -eq 'project_test_test') { $fixtureArguments=@((Join-Path $projectTestRoot 'core')) }
    if ($fixture[0] -eq 'project_test_view_test') { $fixtureArguments=@((Join-Path $projectTestRoot 'native')) }
    if ($fixture[0] -in @('snapshot_check_test','snapshot_view_test','definition_view_test','symbol_view_test') -and -not $CompilerPath) { continue }
    if ($fixture[0] -in @('symbol_view_test','definition_view_test','snapshot_view_test','snapshot_check_test','references_test','template_test','file_rebind_test','rename_test','tree_rename_test','project_migration_test','project_migration_view_test','legacy_import_test','import_view_test','resource_view_test','resource_creation_test','project_test_test','toolchain_test','lsp_test','language_view_test') -and $CompilerPath) { $fixtureArguments += $CompilerPath }
    if ($fixture[0] -eq 'resource_rebind_test' -and $CompletionCompilerPath) { $fixtureArguments += $CompletionCompilerPath }
    if ($fixture[0] -in @('catalog_test','help_document_test')) { $fixtureArguments += (Join-Path $releaseRoot 'data\commands.json') }
    if ($NativeDebugTrace -and $fixture[0] -eq 'tree_rename_test') {
        $debugRoot=Join-Path $testRoot ('tree-native-debug-'+[Guid]::NewGuid().ToString('N'))
        $previousTrace=$env:XIDE_TEST_TRACE
        try {
            $env:XIDE_TEST_TRACE='1'
            & python (Join-Path $PSScriptRoot 'native_test_debug.py') --output $debugRoot -- (Join-Path $releaseRoot ($fixture[0]+'.exe')) @fixtureArguments
            $debugExit=$LASTEXITCODE
        } finally { $env:XIDE_TEST_TRACE=$previousTrace }
        if ($debugExit -ne 0) { throw "$($fixture[0]) debug observation failed; native exit and events: $debugRoot\result.json" }
        $nativeExit=$debugExit
    } else {
        & (Join-Path $releaseRoot ($fixture[0]+'.exe')) @fixtureArguments
        $nativeExit=$LASTEXITCODE
    }
    if ($nativeExit -ne 0) { throw "$($fixture[0]) failed with native exit code $nativeExit." }
}
# Windows PowerShell drops empty native arguments unless the quotes are passed explicitly.
$noFormCompiler = if (-not $PSNativeCommandArgumentPassing -or $PSNativeCommandArgumentPassing -eq 'Legacy') { '""' } else { '' }
$layoutCompiler = if ($CompilerPath) { $CompilerPath } else { $noFormCompiler }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-native-layout') $layoutCompiler 'layout'
if ($LASTEXITCODE -ne 0) { throw 'Native form layout, track editors and legacy import gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-canvas-spacing') $layoutCompiler 'canvas-spacing'
if ($LASTEXITCODE -ne 0) { throw 'Native canvas padding and gap editing gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-child-placement') $layoutCompiler 'child-placement'
if ($LASTEXITCODE -ne 0) { throw 'Native canvas child ordering and placement gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-canvas-clipboard') $layoutCompiler 'canvas-clipboard'
if ($LASTEXITCODE -ne 0) { throw 'Native canvas clipboard, history and cross-form assets gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-canvas-arrange') $layoutCompiler 'canvas-arrange'
if ($LASTEXITCODE -ne 0) { throw 'Native canvas alignment, distribution and stacking gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-canvas-stacking') $layoutCompiler 'canvas-stacking'
if ($LASTEXITCODE -ne 0) { throw 'Native canvas Z, paint and selection order gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-all-controls') $noFormCompiler 'all-controls'
if ($LASTEXITCODE -ne 0) { throw 'Native all-control inspector and long Markdown gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-toolbox-gallery') $layoutCompiler 'toolbox-gallery'
if ($LASTEXITCODE -ne 0) { throw 'Native toolbox placement and form reload gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-markdown') $layoutCompiler 'markdown'
if ($LASTEXITCODE -ne 0) { throw 'Native Markdown display mode, zoom and editor gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-full-text') $noFormCompiler 'full-text'
if ($LASTEXITCODE -ne 0) { throw 'Native expanded text property editing gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-common-properties') $layoutCompiler 'common'
if ($LASTEXITCODE -ne 0) { throw 'Native widget style, input, cache and font gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-button-artwork') $layoutCompiler 'button-art'
if ($LASTEXITCODE -ne 0) { throw 'Native Button state artwork, crop editor and click routing gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-single-input') $layoutCompiler 'single-input'
if ($LASTEXITCODE -ne 0) { throw 'Native Input decoration, edit-menu and generated form gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-checkbox-indicator') $layoutCompiler 'checkbox'
if ($LASTEXITCODE -ne 0) { throw 'Native CheckBox appearance, crop editor and click event gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-panel-appearance') $layoutCompiler 'panel'
if ($LASTEXITCODE -ne 0) { throw 'Native Panel artwork, appearance and client-layout gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-label-typography') $layoutCompiler 'label'
if ($LASTEXITCODE -ne 0) { throw 'Native Label typography and multiline layout gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-container-mappings') $layoutCompiler 'container-mappings'
if ($LASTEXITCODE -ne 0) { throw 'Native SplitLayout and DockPanel migration gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-table-authoring') $layoutCompiler 'table-authoring'
if ($LASTEXITCODE -ne 0) { throw 'Native TableView and TableGrid canvas authoring gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-table-canvas-selection') $layoutCompiler 'table-canvas-selection'
if ($LASTEXITCODE -ne 0) { throw 'Native table canvas selection, cell styles and scoped editor rules gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-flow-canvas') $layoutCompiler 'flow'
if ($LASTEXITCODE -ne 0) { throw 'Native FlowGraph canvas targeting, graph editing and generated form gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-workflow-canvas') $layoutCompiler 'workflow'
if ($LASTEXITCODE -ne 0) { throw 'Native Workflow canvas targeting, type ports and generated form gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-chart-canvas') $layoutCompiler 'chart'
if ($LASTEXITCODE -ne 0) { throw 'Native Chart canvas targeting, point editing and generated form gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-timeline-canvas') $layoutCompiler 'timeline'
if ($LASTEXITCODE -ne 0) { throw 'Native TimeLineView canvas targeting, layer, frame and span gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-inventory-canvas') $layoutCompiler 'game'
if ($LASTEXITCODE -ne 0) { throw 'Native game controls, inventory slot targeting and generated form gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-bar-canvas') $layoutCompiler 'bars'
if ($LASTEXITCODE -ne 0) { throw 'Native Toolbar and StatusBar canvas items and generated form gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-message-canvas') $layoutCompiler 'messages'
if ($LASTEXITCODE -ne 0) { throw 'Native MessageList canvas rows, sources and generated form gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-msgbox-canvas') $layoutCompiler 'msgbox'
if ($LASTEXITCODE -ne 0) { throw 'Native MsgBox canvas parts, property forms and generated dialog gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-file-dialog-canvas') $layoutCompiler 'file-dialog'
if ($LASTEXITCODE -ne 0) { throw 'FileDialog canvas targeting, startup fields and native generated dialog gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-toast-canvas') $layoutCompiler 'toast-colors'
if ($LASTEXITCODE -ne 0) { throw 'Toast canvas targeting, precise queue authoring and native promotion gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-popup-labels') $layoutCompiler 'popup'
if ($LASTEXITCODE -ne 0) { throw 'Popup label targeting, canvas drag and generated placement gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-menus') $layoutCompiler 'menus'
if ($LASTEXITCODE -ne 0) { throw 'Menu hierarchy, submenu appearance and generated command gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-display-canvas') $layoutCompiler 'window'
if ($LASTEXITCODE -ne 0) { throw 'Window and display-control editing, artwork previews and generated form gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-scalar-canvas') $layoutCompiler 'scalar-canvas'
if ($LASTEXITCODE -ne 0) { throw 'Slider, RangeSlider and ScrollBar canvas authoring or generated form gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-navigation-canvas') $layoutCompiler 'section-entry'
if ($LASTEXITCODE -ne 0) { throw 'Native section and Breadcrumb canvas editing and generated form gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-advanced-inputs') $layoutCompiler 'inputs'
if ($LASTEXITCODE -ne 0) { throw 'Native TagInput canvas and advanced input generated form gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-dock-snapshot') $layoutCompiler 'dock-state'
if ($LASTEXITCODE -ne 0) { throw 'Native DockPanel snapshot editing gate failed.' }
& (Join-Path $releaseRoot 'form_view_test.exe') (Join-Path $testRoot 'form-dock-authoring') $layoutCompiler 'dock-authoring'
if ($LASTEXITCODE -ne 0) { throw 'Native DockPanel canvas authoring gate failed.' }
$workdirArguments=@('--fixture',(Join-Path $releaseRoot 'process_workdir_test.exe'),'--output',(Join-Path $testRoot 'process-workdir'))
if ($BuildInputCompilerPath) { $workdirArguments += @('--ide',(Join-Path $releaseRoot 'xlang_ide.exe'),'--compiler',$BuildInputCompilerPath) }
& python -X utf8 (Join-Path $PSScriptRoot 'check_process_workdir.py') @workdirArguments
if ($LASTEXITCODE -ne 0) { throw 'Native existing-short-path working directory and genuine no-alias failure gate failed.' }
& python -X utf8 (Join-Path $PSScriptRoot 'check_font_fallback.py') --fixture (Join-Path $releaseRoot 'font_fallback_test.exe') --output (Join-Path $testRoot 'font-fallback')
if ($LASTEXITCODE -ne 0) { throw 'Native offline Chinese font and portable resource gate failed.' }
& python -X utf8 (Join-Path $PSScriptRoot 'check_startup_alias.py') --fixture (Join-Path $releaseRoot 'startup_alias_test.exe') --output (Join-Path $testRoot 'startup-alias')
if ($LASTEXITCODE -ne 0) { throw 'Native automatic long-directory startup alias gate failed.' }
$noAliasArguments=@('--fixture',(Join-Path $releaseRoot 'startup_alias_test.exe'),'--output',(Join-Path $testRoot 'startup-noalias'))
if ($BuildInputCompilerPath) { $noAliasArguments += @('--compiler',$BuildInputCompilerPath) }
& python -X utf8 (Join-Path $PSScriptRoot 'check_startup_noalias.py') @noAliasArguments
if ($LASTEXITCODE -ne 0) { throw 'Native no-usable-short-alias startup gate failed.' }
& python (Join-Path $PSScriptRoot 'check_runtime_failure.py') --fixture (Join-Path $releaseRoot 'runtime_failure_test.exe') --gui (Join-Path $releaseRoot 'xlang_ide.exe') --output (Join-Path $testRoot 'runtime-failure')
if ($LASTEXITCODE -ne 0) { throw 'Native GUI error visibility and bounded diagnostics gate failed.' }
& python (Join-Path $PSScriptRoot 'check_frame_failure_recovery.py') --fixture (Join-Path $releaseRoot 'frame_failure_test.exe') --output (Join-Path $testRoot 'frame-failure')
if ($LASTEXITCODE -ne 0) { throw 'Native frame failure checkpoint and separate-process recovery gate failed.' }
& python (Join-Path $PSScriptRoot 'check_rename_checkpoints.py') --fixture (Join-Path $releaseRoot 'rename_checkpoint_test.exe') --output (Join-Path $testRoot 'rename-checkpoints')
if ($LASTEXITCODE -ne 0) { throw 'Native rename checkpoint interruption/recovery gate failed.' }
& python (Join-Path $PSScriptRoot 'check_rename_journal.py') --fixture (Join-Path $releaseRoot 'rename_checkpoint_test.exe') --output (Join-Path $testRoot 'rename-journal')
if ($LASTEXITCODE -ne 0) { throw 'Native filename transaction recovery gate failed.' }
& python (Join-Path $PSScriptRoot 'check_migration_journal.py') --fixture (Join-Path $releaseRoot 'migration_checkpoint_test.exe') --output (Join-Path $testRoot 'migration-journal')
if ($LASTEXITCODE -ne 0) { throw 'Native project migration transaction recovery gate failed.' }
& python (Join-Path $PSScriptRoot 'check_migration_store.py') --fixture (Join-Path $releaseRoot 'migration_checkpoint_test.exe') --output (Join-Path $testRoot 'migration-storage')
if ($LASTEXITCODE -ne 0) { throw 'Native retired migration body maintenance gate failed.' }
& (Join-Path $releaseRoot 'session_test.exe') (Join-Path $testRoot 'deep-session') '--deep'
if ($LASTEXITCODE -ne 0) { throw "Deep Unicode checkpoint recovery failed with native exit code $LASTEXITCODE." }
if ($CompilerPath) {
    & python (Join-Path $PSScriptRoot 'check_language_snapshots.py') --compiler $CompilerPath
    if ($LASTEXITCODE -ne 0) { throw 'Multi-document language snapshot protocol gate failed.' }
    & python (Join-Path $PSScriptRoot 'check_language_definitions.py') --compiler $CompilerPath
    if ($LASTEXITCODE -ne 0) { throw 'Checked-compilation definition protocol gate failed.' }
    & python (Join-Path $PSScriptRoot 'check_type_navigation.py') --compiler $CompilerPath
    if ($LASTEXITCODE -ne 0) { throw 'Checked-compilation type navigation gate failed.' }
    & python (Join-Path $PSScriptRoot 'check_language_symbols.py') --compiler $CompilerPath
    if ($LASTEXITCODE -ne 0) { throw 'Checked-compilation outline/hover protocol gate failed.' }
}
if ($CompletionCompilerPath) {
    $legacyCompletionCompiler=if ($CompilerPath) { $CompilerPath } else { Join-Path $releaseRoot 'xide_toolchain_program.exe' }
    & (Join-Path $releaseRoot 'completion_view_test.exe') (Join-Path $testRoot 'language-completion-ui') $CompletionCompilerPath $legacyCompletionCompiler
    if ($LASTEXITCODE -ne 0) { throw 'Native semantic completion gate failed.' }
    & python (Join-Path $PSScriptRoot 'check_language_completions.py') --compiler $CompletionCompilerPath
    if ($LASTEXITCODE -ne 0) { throw 'Guarded cursor completion protocol gate failed.' }
    & python -X utf8 -B (Join-Path $PSScriptRoot 'check_lsp_incremental.py') --server (Join-Path $releaseRoot 'xlang-ls.exe') --compiler $CompletionCompilerPath --output (Join-Path $testRoot ('lsp-incremental-'+[Guid]::NewGuid().ToString('N')))
    if ($LASTEXITCODE -ne 0) { throw 'Atomic incremental document protocol gate failed.' }
}
$taskArguments=@((Join-Path $testRoot 'tasks'))
if ($CompilerPath) { $taskArguments += $CompilerPath }
& (Join-Path $releaseRoot 'task_test.exe') @taskArguments
if ($LASTEXITCODE -ne 0) { throw 'task_test failed.' }
& (Join-Path $releaseRoot 'task_history_test.exe') (Join-Path $testRoot 'task-history')
if ($LASTEXITCODE -ne 0) { throw 'Native task history retention gate failed.' }
& (Join-Path $releaseRoot 'task_stage_test.exe') (Join-Path $testRoot 'task-stage')
if ($LASTEXITCODE -ne 0) { throw 'Native task stage ownership gate failed.' }
& (Join-Path $releaseRoot 'package_stage_test.exe') (Join-Path $testRoot 'package-stage')
if ($LASTEXITCODE -ne 0) { throw 'Native package path stage protection gate failed.' }
& (Join-Path $releaseRoot 'package_stage_test.exe') (Join-Path $testRoot 'package-drive-stage') '--drive-relative'
if ($LASTEXITCODE -ne 0) { throw 'Native drive-relative package cache gate failed.' }
& python (Join-Path $PSScriptRoot 'check_windows_paths.py') --fixture (Join-Path $releaseRoot 'path_context_test.exe') --root (Join-Path $testRoot 'windows-path-context')
if ($LASTEXITCODE -ne 0) { throw 'Native Windows path context gate failed.' }
& (Join-Path $releaseRoot 'task_path_test.exe') (Join-Path $testRoot 'task-paths')
if ($LASTEXITCODE -ne 0) { throw 'Native task long path I/O gate failed.' }
$resourceInputArguments=@((Join-Path $testRoot ('resource-inputs-'+[Guid]::NewGuid().ToString('N'))))
if ($CompilerPath) { $resourceInputArguments += $CompilerPath }
& (Join-Path $releaseRoot 'resource_inputs_test.exe') @resourceInputArguments
if ($LASTEXITCODE -ne 0) { throw 'Resource asset input graph gate failed.' }
if ($BuildInputCompilerPath) {
    if (-not (Test-Path -LiteralPath $BuildInputCompilerPath -PathType Leaf)) { throw 'BuildInputCompilerPath must name a real compiler executable.' }
    & (Join-Path $releaseRoot 'build_inputs_test.exe') (Join-Path $testRoot 'build-input-receipts') $BuildInputCompilerPath
    if ($LASTEXITCODE -ne 0) { throw 'Real compiler build input receipt task gate failed.' }
    & python -X utf8 (Join-Path $PSScriptRoot 'check_build_targets.py') --ide (Join-Path $releaseRoot 'xlang_ide.exe') --compiler $BuildInputCompilerPath --output (Join-Path $testRoot ('build-targets-'+[Guid]::NewGuid().ToString('N')))
    if ($LASTEXITCODE -ne 0) { throw 'Standalone file/project/workspace main-entry gate failed.' }
    & (Join-Path $releaseRoot 'task_path_test.exe') (Join-Path $testRoot 'task-paths-receipts') $BuildInputCompilerPath
    if ($LASTEXITCODE -ne 0) { throw 'Real C/xlang task long path I/O and receipt gate failed.' }
    & (Join-Path $releaseRoot 'task_test.exe') (Join-Path $testRoot 'tasks-input-receipts') $BuildInputCompilerPath
    if ($LASTEXITCODE -ne 0) { throw 'Build receipt compiler task compatibility gate failed.' }
    & (Join-Path $releaseRoot 'resource_inputs_test.exe') (Join-Path $testRoot 'resources-input-receipts') $BuildInputCompilerPath
    if ($LASTEXITCODE -ne 0) { throw 'Build receipt compiler resource compatibility gate failed.' }
} else { Write-Output 'Actual build input receipt gates omitted: BuildInputCompilerPath was not supplied.' }
function Test-NativeRender([string[]]$Arguments,[string]$ImagePath,[switch]$ExpectTaskFailure) {
    $started=[DateTime]::UtcNow
    $renderOutput=& (Join-Path $releaseRoot 'xlang_ide.exe') --hidden --frames 3 @Arguments --screenshot $ImagePath 2>&1
    $renderExit=$LASTEXITCODE
    $renderOutput | Write-Output
    if ($ExpectTaskFailure) {
        if ($renderExit -ne 1 -or ($renderOutput | Out-String) -notmatch 'state=4 built=0 ran=0') { throw "Expected a failed build without a run: $ImagePath" }
    } elseif ($renderExit -ne 0) { throw "Render failed: $ImagePath" }
    $taskIndex=[Array]::IndexOf($Arguments,'--task')
    if ($taskIndex -ge 0 -and $taskIndex+1 -lt $Arguments.Length -and $Arguments[$taskIndex+1] -eq 'test' -and ($renderOutput | Out-String) -notmatch 'state=3 built=0 ran=0 code=0 tested=1 kind=2') { throw "Configured native test did not execute successfully: $ImagePath" }
    $image=Get-Item -LiteralPath $ImagePath
    if ($image.Length -lt 1000 -or $image.LastWriteTimeUtc -lt $started) { throw "Missing or stale render: $ImagePath" }
}
if (-not $SkipRender) {
    $renderRoot=Join-Path $testRoot 'render'
    [void](New-Item -ItemType Directory -Path $renderRoot -Force)
    $renderC = Join-Path $renderRoot 'editing.c'
    $renderXlang = Join-Path $renderRoot 'editing.xl'
    Set-Content -Encoding UTF8 $renderC 'int main(void) { return 0; }'
    Set-Content -Encoding UTF8 $renderXlang "func main(...) as int`n    return 0`nend"
    foreach ($theme in @('classic-light','graphite-dark','warm-white','ocean')) {
        foreach ($language in @('xlang','c')) {
            Test-NativeRender @('--theme',$theme,'--open-file',$(if ($language -eq 'c') {$renderC} else {$renderXlang})) (Join-Path $renderRoot ($theme+'-'+$language+'.png'))
        }
    }
    foreach($dpi in @(@('1.25','c'),@('2','xlang'))) {
        Test-NativeRender @('--dpi-scale',$dpi[0],'--size','1600','1000','--open-file',$(if ($dpi[1] -eq 'c') {$renderC} else {$renderXlang})) (Join-Path $renderRoot ('dpi-'+$dpi[0]+'-'+$dpi[1]+'.png'))
    }
    $fontSettings=Join-Path $testRoot 'fonts\中文 字体\settings.json'
    foreach ($theme in @('classic-light','graphite-dark')) {
        $fontArguments=@('--theme',$theme,'--settings',$fontSettings,'--font-settings')
        if($theme -eq 'graphite-dark') { $fontArguments += @('--size','900','600') }
        Test-NativeRender $fontArguments (Join-Path $renderRoot ('font-settings-'+$theme+'.png'))
    }
    $uiFontSettings=Join-Path $testRoot 'ui-fonts\中文 界面字体\settings.json'
    foreach($theme in @('classic-light','graphite-dark')) {
        Test-NativeRender @('--theme',$theme,'--size','900','600','--settings',$uiFontSettings,'--ui-font-settings') (Join-Path $renderRoot ('ui-font-'+$theme+'.png'))
    }
    foreach($theme in @('classic-light','graphite-dark')) {
        $recoverySession=Join-Path $testRoot ('manager-session-'+[guid]::NewGuid().ToString('N'))
        Test-NativeRender @('--theme',$theme,'--size','900','600','--session-root',$recoverySession,'--recovery-manager') (Join-Path $renderRoot ('recovery-manager-'+$theme+'.png'))
    }
    $workspaceFixture=Join-Path $testRoot 'workspace-ui\中文 UI 工作空间'
    foreach ($theme in @('classic-light','graphite-dark')) {
        foreach ($source in @('main.xl','helper.c')) {
            Test-NativeRender @('--theme',$theme,'--workspace',(Join-Path $workspaceFixture 'scene.xlw'),'--select-project','beta','--open-file',(Join-Path $workspaceFixture $source)) (Join-Path $renderRoot ('workspace-'+$theme+'-'+$source+'.png'))
        }
    }
    $catalog=Get-Content -LiteralPath (Join-Path $releaseRoot 'data\commands.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    $split=($catalog.entries | Where-Object name -eq 'string.split' | Select-Object -First 1).id
    foreach ($theme in @('classic-light','graphite-dark')) {
        Test-NativeRender @('--theme',$theme,'--command-search','string split','--command',$split) (Join-Path $renderRoot ('catalog-'+$theme+'.png'))
    }
    Test-NativeRender @('--theme','classic-light','--command','language:func','--help-chapter','3') (Join-Path $renderRoot 'help-long-classic-light.png')
    Test-NativeRender @('--theme','graphite-dark','--size','900','600','--command','language:func','--help-chapter','3') (Join-Path $renderRoot 'help-long-narrow.png')
    Test-NativeRender @('--catalog',(Join-Path $testRoot 'help\中文 帮助恢复\commands.json')) (Join-Path $renderRoot 'catalog-recovery.png')
    $nativeSession=Join-Path $testRoot ('native-session-'+[guid]::NewGuid().ToString('N'))
    Test-NativeRender @('--session-root',$nativeSession,'--workspace',(Join-Path $workspaceFixture 'scene.xlw'),'--select-project','beta','--open-file',(Join-Path $workspaceFixture 'helper.c'),'--theme','graphite-dark','--command','language:func','--help-chapter','3') (Join-Path $renderRoot 'session-first.png')
    $sessionFile=Get-ChildItem -LiteralPath (Join-Path $nativeSession 'workspaces') -Filter 'session.json' -Recurse | Select-Object -First 1
    if (-not $sessionFile) { throw 'Native session was not saved.' }
    $before=Get-Content -LiteralPath $sessionFile.FullName -Raw -Encoding UTF8 | ConvertFrom-Json
    Test-NativeRender @('--session-root',$nativeSession,'--size','900','600') (Join-Path $renderRoot 'session-restored.png')
    $after=Get-Content -LiteralPath $sessionFile.FullName -Raw -Encoding UTF8 | ConvertFrom-Json
    if (-not $before.reading.help.position.block -or $after.reading.help.position.block.id -ne $before.reading.help.position.block.id -or $after.reading.help.position.chapter.title -ne $before.reading.help.position.chapter.title) { throw 'Native process did not restore the long-help block/chapter across width changes.' }
    if ($after.theme -ne 'graphite-dark' -or $after.activeProject -ne 'beta' -or $after.selectedCommand -ne 'language:func' -or $after.openDocuments.Count -ne 1 -or $after.openDocuments[0].language -ne 'c' -or $after.openDocuments[0].id -ne $before.openDocuments[0].id) { throw 'Native process did not restore the saved C editor/workspace/theme/help.' }
    $configurationFixture=Join-Path $testRoot 'configurations\中文 配置'
    foreach ($theme in @('classic-light','graphite-dark')) {
        Test-NativeRender @('--theme',$theme,'--workspace',(Join-Path $configurationFixture 'sample.xlw'),'--select-project','beta','--edit-configurations') (Join-Path $renderRoot ('configuration-'+$theme+'.png'))
    }
    if ($CompilerPath) {
        foreach ($theme in @('classic-light','graphite-dark')) {
            foreach ($task in @('build','run')) {
                $selection=if ($task -eq 'build') { 'alpha' } else { 'beta' }
                Test-NativeRender @('--theme',$theme,'--workspace',(Join-Path $workspaceFixture 'scene.xlw'),'--select-project',$selection,'--open-file',(Join-Path $workspaceFixture 'main.xl'),'--compiler',$CompilerPath,'--task',$task,'--wait-task') (Join-Path $renderRoot ('task-'+$theme+'-'+$task+'.png'))
            }
        }
        $failedProject=Join-Path $testRoot 'tasks\中文 构建运行\项目.xlp'
        Test-NativeRender @('--theme','classic-light','--project',$failedProject,'--compiler',$CompilerPath,'--task','run','--wait-task') (Join-Path $renderRoot 'task-failed-build.png') -ExpectTaskFailure
        Write-Output 'Native task smoke passed: 4 successful renders and a failed build that did not run the previous artifact.'
        $explicitTestProject=Join-Path $projectTestRoot 'core\迁移后 项目测试\real.xlp'
        foreach ($theme in @('classic-light','graphite-dark','warm-white','ocean')) {
            Test-NativeRender @('--theme',$theme,'--project',$explicitTestProject,'--task','test','--wait-task') (Join-Path $renderRoot ('task-test-'+$theme+'.png'))
        }
        Write-Output 'Native explicit test smoke passed: 4 real C/xlang configured program renders, tested=1 built=0 ran=0.'
    }
    Write-Output "Native render smoke passed: 29 baseline screenshots in $renderRoot"
}
if ($CompilerPath) {
    if (-not (Test-Path -LiteralPath $CompilerPath -PathType Leaf)) { throw 'CompilerPath must name a real compiler executable.' }
    foreach ($project in @(@('models\中文 空格工程\app.xlp','model-project'),@('workspace-ui\中文 UI 工作空间\alpha.xlp','mixed-project'))) {
        $artifact=Join-Path $testRoot ($project[1]+'.exe')
        & $CompilerPath build (Join-Path $testRoot $project[0]) -o $artifact
        if ($LASTEXITCODE -ne 0) { throw "Compiler rejected generated manifest: $($project[0])" }
        & $artifact
        if ($LASTEXITCODE -ne 0) { throw "Generated program failed: $artifact" }
    }
    Write-Output 'Compiler integration passed: IDE metadata ignored correctly, real xlang/C mixed project built and ran with Chinese paths.'
}
# Change only an isolated SDK fixture: never patch the pinned production SDK.
$fixtureRoot=Join-Path $testRoot 'sdk-mismatch'
[void](New-Item -ItemType Directory -Path $fixtureRoot -Force)
Copy-Item -Path (Join-Path $ideRoot 'third_party\xge_sdk\*') -Destination $fixtureRoot -Recurse -Force
[IO.File]::AppendAllText((Join-Path $fixtureRoot 'xui.h'),"`n/* simulated mismatched header */`n")
$ErrorActionPreference='Continue'
$negativeOutput=& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'verify_xge_sdk.ps1') -SdkRoot $fixtureRoot 2>&1 | Out-String
$negativeExit=$LASTEXITCODE
$ErrorActionPreference='Stop'
if ($negativeExit -eq 0 -or $negativeOutput -notmatch 'hash mismatch') { throw 'SDK mismatch was not rejected as expected.' }
Write-Output 'SDK integrity negative test passed: mixed header rejected.'
if ($PortablePackagePath) {
    & python (Join-Path $PSScriptRoot 'check_portable.py') '--package' $PortablePackagePath '--fixture' (Join-Path $releaseRoot 'portable_view_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Standalone portable candidate and native relocation gate failed.' }
} else { Write-Output 'Standalone portable gate omitted: PortablePackagePath was not supplied.' }
exit 0

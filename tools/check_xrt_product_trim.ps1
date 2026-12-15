param(
    [string]$Root = ""
)

$ErrorActionPreference = "Stop"

if ( $Root -eq "" ) {
    $Root = Split-Path -Parent $PSScriptRoot
}
$Root = (Resolve-Path -LiteralPath $Root).Path
$xl = Join-Path $Root "release\win_x64\xl.exe"
$outputDir = Join-Path $Root "build\test"
$tempRoot = [System.IO.Path]::GetFullPath((Join-Path (Split-Path -Parent $xl) "tmp"))
$trimSourcePath = Join-Path $Root "src\compile\xl6_xrt_trim.c"

foreach ( $requiredPath in @($xl, $trimSourcePath) ) {
    if ( ! (Test-Path -LiteralPath $requiredPath -PathType Leaf) ) {
        throw "product trim contract input is missing: $requiredPath"
    }
}
$trimSource = Get-Content -LiteralPath $trimSourcePath -Raw
if ( $trimSource -match 'xl6XrtTrimNeedsRuntimeProduct' -or
    $trimSource -notmatch '__xl_runtime/xruntime_features[.]h' -or
    $trimSource -notmatch '__xl_runtime/xrt[.]h' -or
    $trimSource -notmatch '__xl_runtime/xruntime[.]h' ) {
    throw "xlang compiler must select core plus thin xruntime from one module closure"
}
New-Item -ItemType Directory -Path $outputDir -Force | Out-Null

$cases = @(
    @{
        Name = "net_address_list_copy_private"
        Source = "test\cases\stdlib_net_address_list_copy_trim.xl"
        Required = @("XRT_MODULE_NET_DNS")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_NET_RESOLVER", "XRT_MODULE_NET_ENGINE")
        RequiredGeneratedC = @("= xl6NetAddressListCloneV1(v", "= xl6NetAddressListWithPortV1(v", "xl6NetAddressListAtRaw(v", "xl6NetAddressListDestroyV1(xlir_released)")
        ForbiddenGeneratedC = @("xrtValue", "xl6NetAddressListHandlePolicyV1Get(", "xl6NetAddressListAtV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "net_address_list_at_private"
        Source = "test\cases\stdlib_net_address_list_at_trim.xl"
        Required = @("XRT_MODULE_NET_DNS")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_NET_RESOLVER", "XRT_MODULE_NET_ENGINE")
        RequiredGeneratedC = @("xl6NetAddressListAtRaw(v", "= *address;", "xl6NetAddressListDestroyV1(xlir_released)")
        ForbiddenGeneratedC = @("xrtValue", "xl6NetAddressListAtV1(", "xl6NetAddressListHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "net_address_list_private"
        Source = "test\cases\stdlib_net_address_list_private_trim.xl"
        Required = @("XRT_MODULE_NET_DNS")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_NET_RESOLVER", "XRT_MODULE_NET_ENGINE")
        RequiredGeneratedC = @("= xl6NetAddressListResolveV1(v", "= xl6NetAddressListCountV1(v", "= xl6NetAddressListPortV1(v", "= xl6NetAddressListFamilyV1(v", "= xl6NetAddressListTextV1(v", "xl6NetAddressListDestroyV1(xlir_released)")
        ForbiddenGeneratedC = @("xrtValue", "xl6NetAddressListHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "minimal"
        Source = "test\cases\cgen_basic.xl"
        Required = @()
        Forbidden = @("XRT_MODULE_VALUE_GRAPH", "XRUNTIME_MODULE_RUNTIME_VALUE_CALLABLE", "XRUNTIME_MODULE_TYPED_")
    },
    @{
        Name = "datetime_private_from_local"
        Source = "test\cases\stdlib_time_private_from_local_trim.xl"
        Required = @("XRT_MODULE_TIME", "XRT_MODULE_TIME_LOCAL")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_TIME_TEXT")
        RequiredGeneratedC = @("XL6_DateTime v", "xl6TimeFromLocalV1(&v")
        ForbiddenGeneratedC = @("xrtValue", "xl6DateTimeHandlePolicyV1Get(", "xl6DateTimeDestroyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "datetime_native_flow"
        Source = "test\cases\stdlib_time_datetime_flow_trim.xl"
        Required = @("XRT_MODULE_TIME")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_TIME_LOCAL", "XRT_MODULE_TIME_TEXT")
        RequiredGeneratedC = @("XL6_DateTime v", "xl6DateTimeSplitRaw(", "xl6DateTimeFieldsRaw(", "xl6DateTimeToTimeRaw(&v", ".fields.Month", "if (v")
        ForbiddenGeneratedC = @("xrtValue", "xl6DateTimeHandlePolicyV1Get(", "xl6DateTimeDestroyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "datetime_native_local"
        Source = "test\cases\stdlib_time_local_datetime_trim.xl"
        Required = @("XRT_MODULE_TIME", "XRT_MODULE_TIME_LOCAL", "XRT_MODULE_TIME_TEXT")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("XL6_DateTime v", "xl6DateTimeSplitRaw(", "xl6DateTimeFieldsRaw(", "xl6DateTimeParseRaw(", "xl6DateTimeLocalRaw(", "xl6DateTimeFormatV1(&v")
        ForbiddenGeneratedC = @("xrtValue", "xl6DateTimeHandlePolicyV1Get(", "xl6DateTimeDestroyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "datetime_native_module"
        Source = "test\cases\stdlib_time_module_datetime_trim.xl"
        Required = @("XRT_MODULE_TIME", "XRT_MODULE_TIME_LOCAL", "XRT_MODULE_TIME_TEXT")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("XL6_DateTime v", "xl6DateTimeSplitRaw(", "xl6DateTimeFieldsRaw(", "xl6DateTimeParseRaw(", "xl6DateTimeLocalRaw(", "xlir_module_fini")
        ForbiddenGeneratedC = @("xrtValue", "xl6DateTimeHandlePolicyV1Get(", "xl6DateTimeDestroyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "regex_native_local"
        Source = "test\cases\stdlib_regex_local_trim.xl"
        Required = @("XRT_MODULE_REGEX_CORE", "XRT_MODULE_REGEX_MATCH", "XRT_MODULE_REGEX_REPLACE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_REGEX_SET", "XRT_MODULE_REGEX_SPLIT")
        RequiredGeneratedC = @("xl6RegexCreateV1(", "xl6RegexTestV1(", "xl6RegexReplaceV1(", "xl6RegexDestroyV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6RegexHandlePolicyV1Get(", "xl6RegexMatchCreateV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "pattern_native_local"
        Source = "test\cases\stdlib_pattern_local_trim.xl"
        Required = @("XRT_MODULE_PATTERN")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_REGEX_CORE")
        RequiredGeneratedC = @("xl6PatternCreateV1(", "xl6PatternTestV1(", "xl6PatternFirstV1(", "xl6PatternDestroyV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6PatternHandlePolicyV1Get(", "xl6PatternMatchCreateV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "pattern_options_native_local"
        Source = "test\cases\stdlib_pattern_options_local_trim.xl"
        Required = @("XRT_MODULE_PATTERN")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_REGEX_CORE")
        RequiredGeneratedC = @("xl6PatternOptionsCreateV1(", "xl6PatternCreateOptionsV1(void*", "xl6PatternOptionsDestroyV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6PatternOptionsHandlePolicyV1Get(", "xl6PatternHandlePolicyV1Get(", "xl6PatternMatchCreateV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "pattern_native_module"
        Source = "test\cases\stdlib_pattern_module_trim.xl"
        Required = @("XRT_MODULE_PATTERN")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_REGEX_CORE")
        RequiredGeneratedC = @("xl6PatternOptionsCreateV1(", "xl6PatternCreateOptionsV1(void*", "xl6PatternTestV1(", "xl6PatternDestroyV1(", "xl6PatternOptionsDestroyV1(", "xlir_module_fini")
        ForbiddenGeneratedC = @("xrtValue", "xl6PatternOptionsHandlePolicyV1Get(", "xl6PatternHandlePolicyV1Get(", "xl6PatternMatchCreateV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "buffer_native_local"
        Source = "test\cases\stdlib_buffer_local_trim.xl"
        Required = @("XRT_MODULE_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6BufferCreateReserveV1(", "xl6BufferAppendTextV1(", "xl6BufferByteAtV1(", "xl6BufferTextV1(", "xl6BufferDestroyV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6BufferHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "buffer_native_protocol"
        Source = "test\cases\stdlib_buffer_protocol_local_trim.xl"
        Required = @("XRT_MODULE_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6BufferLengthV1(", "xl6BufferSetByteV1(", "xl6BufferByteAtV1(", "xl6BufferDestroyV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6BufferHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "buffer_native_snapshot"
        Source = "test\cases\stdlib_buffer_snapshot_local_trim.xl"
        Required = @("XRT_MODULE_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6BufferBytesSnapshotV1(", "XL6_COwnedV1", "xl6ForeignCallEnd(")
        ForbiddenGeneratedC = @("xrtValue", "xl6BufferBytesV1(", "xl6BufferHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "buffer_native_module"
        Source = "test\cases\stdlib_buffer_module_trim.xl"
        Required = @("XRT_MODULE_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6BufferCreateReserveV1(", "xl6BufferBytesSnapshotV1(", "xl6BufferSetByteV1(", "xl6BufferDestroyV1(", "xl6ForeignCallEnd(", "xlir_module_fini")
        ForbiddenGeneratedC = @("xrtValue", "xl6BufferBytesV1(", "xl6BufferHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "buffer_native_static_bytes"
        Source = "test\cases\stdlib_buffer_static_bytes_trim.xl"
        Required = @("XRT_MODULE_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6BufferFromBytesSpanV1(", "xl6BufferAssignBytesSpanV1(", "xl6BufferAppendBytesSpanV1(", "xl6BufferInsertBytesSpanV1(", "xl6ForeignCallEnd(")
        ForbiddenGeneratedC = @("xrtValue", "xl6BufferFromBytesV1(", "xl6BufferAssignBytesV1(", "xl6BufferAppendBytesV1(", "xl6BufferInsertBytesV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "buffer_span_writes"
        Source = "test\cases\stdlib_buffer_span_writes_trim.xl"
        Required = @("XRT_MODULE_BUFFER", "XRT_MODULE_CODEC_HEX")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @(" = xl6BufferAssignBytesSpanV1(", " = xl6BufferAppendBytesSpanV1(", " = xl6BufferInsertBytesSpanV1(", "xl6BufferBytesSnapshotV1(", "xl6CodecHexDecodeRaw(")
        ForbiddenGeneratedC = @("xrtValue", "xl6BufferBytesV1(", "xl6BufferAssignBytesV1(", "xl6BufferAppendBytesV1(", "xl6BufferInsertBytesV1(", "xl6COwnedCopyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "module_byte_spans"
        Source = "test\cases\stdlib_module_byte_spans_trim.xl"
        Required = @("XRT_MODULE_BUFFER", "XRT_MODULE_CODEC_HEX", "XRT_MODULE_CHARSET")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6BufferFromBytesSpanV1(", "xl6BufferBytesSnapshotV1(", "xl6CodecHexDecodeRaw(", "xl6EncodingDecodeSpanV1(", "xl6COwnedDropValueV1(", "xlir_module_fini")
        ForbiddenGeneratedC = @("xrtValue", "xl6BufferBytesV1(", "xl6CodecHexDecodeV1(", "xl6EncodingDecodeV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "file_module_byte_span"
        Source = "test\cases\stdlib_file_module_bytes_trim.xl"
        Required = @("XRT_MODULE_FILE", "XRT_MODULE_CHARSET")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_fs_whole_read_span(", "xl6EncodingDecodeSpanV1(", "xl6COwnedDropValueV1(", "xlir_module_fini")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_fs_read_bytes(", "xl6EncodingDecodeV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "file_byte_writes"
        Source = "test\cases\stdlib_file_byte_writes_trim.xl"
        Required = @("XRT_MODULE_FILE_WHOLE", "XRT_MODULE_CODEC_HEX")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_fs_whole_write_span(", "xlir_fs_whole_read_span(", "xrtFileWriteAll(", "xrtFileAppend(", "xrtFileWriteAtomic(")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_fs_whole_write(")
        ExpectedOutput = ""
    },
    @{
        Name = "dir_list_count_private"
        Source = "test\cases\stdlib_dir_list_count_trim.xl"
        Required = @("XRT_MODULE_FILE_WALK", "XRT_MODULE_UNICODE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_fs_dir_list_count(", "xlir_fs_list_count_visit")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_fs_dir_list(")
        ExpectedOutput = ""
    },
    @{
        Name = "dir_glob_count_private"
        Source = "test\cases\stdlib_dir_glob_count_trim.xl"
        Required = @("XRT_MODULE_FILE_WALK", "XRT_MODULE_STRING_GLOB", "XRT_MODULE_UNICODE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_fs_dir_glob_count(", "xlir_fs_glob_count_visit", "xrtStrGlob(")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_fs_dir_glob(")
        ExpectedOutput = ""
    },
    @{
        Name = "dir_roots_count_private"
        Source = "test\cases\stdlib_dir_roots_count_trim.xl"
        Required = @("XRT_MODULE_DIR")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_fs_dir_roots_count(", "xrtDirRoots(", "xrtDirRootsFree(")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_fs_dir_roots(", "xlir_string_cstr(")
        ExpectedOutput = ""
    },
    @{
        Name = "regex_presence_private"
        Source = "test\cases\stdlib_regex_presence_trim.xl"
        Required = @("XRT_MODULE_REGEX_MATCH")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6RegexMatchPresent(", "xl6_regex_search.h")
        ForbiddenGeneratedC = @("xrtValue", "xl6RegexMatchCreateV1(", "xl6RegexMatchMatchedV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "regex_presence_local_private"
        Source = "test\cases\stdlib_regex_presence_local_trim.xl"
        Required = @("XRT_MODULE_REGEX_MATCH")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6RegexMatchPresent(", "xl6_regex_search.h")
        ForbiddenGeneratedC = @("xrtValue", "xl6RegexMatchCreateV1(", "xl6RegexMatchMatchedV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "regex_offsets_private"
        Source = "test\cases\stdlib_regex_offsets_trim.xl"
        Required = @("XRT_MODULE_REGEX_MATCH")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6RegexOffsetsCreate(", "xl6RegexOffsetsRead(", "xl6_regex_search.h")
        ForbiddenGeneratedC = @("xrtValue", "xl6RegexMatchCreateV1(", "xl6RegexMatchStartV1(", "xl6RegexMatchEndV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "regex_nullable_offsets_private"
        Source = "test\cases\stdlib_regex_nullable_offsets_trim.xl"
        Required = @("XRT_MODULE_REGEX_MATCH")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6RegexOffsetsSearch(", "xl6RegexOffsetsRead(", "xl6_regex_search.h")
        ForbiddenGeneratedC = @("xrtValue", "xl6RegexMatchCreateV1(", "xl6RegexMatchStartV1(", "xl6RegexMatchEndV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "regex_capture_metadata_private"
        Source = "test\cases\stdlib_regex_capture_metadata_trim.xl"
        Required = @("XRT_MODULE_REGEX_MATCH")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6RegexOffsetsMatched(", "xl6RegexOffsetsCount(", "xl6RegexOffsetsGroupMatched(", "xl6RegexMetadataGroupMatched(", "XL6_REGEX_CAPTURE_NONE", "XL6_REGEX_CAPTURE_GROUPS", "xl6RegexOffsetsSearch(", "xl6RegexMetadataCreate(", "xl6RegexMetadataSearch(")
        ForbiddenGeneratedC = @("xrtValue", "xl6RegexMatchCreateV1(", "xl6RegexMatchMatchedV1(", "xl6RegexMatchCountV1(", "xl6RegexMatchGroupMatchedV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "regex_capture_text_private"
        Source = "test\cases\stdlib_regex_capture_text_trim.xl"
        Required = @("XRT_MODULE_REGEX_MATCH")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6RegexTextSearch(", "xl6RegexTextCreate(", "xl6RegexTextCapture(", "xl6RegexTextInput(", "XL6_REGEX_CAPTURE_NONE", "XL6_REGEX_CAPTURE_GROUPS", "XL6_REGEX_CAPTURE_SPANS")
        ForbiddenGeneratedC = @("xrtValue", "xl6RegexMatchCreateV1(", "xl6RegexMatchTextV1(", "xl6RegexMatchInputV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "regex_capture_names_private"
        Source = "test\cases\stdlib_regex_capture_names_trim.xl"
        Required = @("XRT_MODULE_REGEX_MATCH")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6RegexNamedSearch(", "xl6RegexNamedCreate(", "xl6RegexNamedCaptureName(", "xl6RegexNamedCaptureIndex(", "xl6RegexNamedDestroy(", "xl6RegexTextCapture(xl6RegexNamedPayload(")
        ForbiddenGeneratedC = @("xrtValue", "xl6RegexMatchCreateV1(", "xl6RegexMatchNameV1(", "xl6RegexMatchIndexV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "regex_module_private"
        Source = "test\cases\stdlib_regex_module_trim.xl"
        Required = @("XRT_MODULE_REGEX_MATCH")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6RegexNamedSearch(", "xl6RegexNamedCreate(", "xl6RegexNamedDestroy(", "xl6RegexOffsetsSearch(", "xl6RegexMatchPresent(", "xlir_module_fini")
        ForbiddenGeneratedC = @("xrtValue", "xl6RegexMatchCreateV1(", "xl6RegexMatchNameV1(", "xl6RegexMatchIndexV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "generator_scalar_private"
        Source = "test\cases\cgen_generator_two_targets.xl"
        Required = @("XRT_MODULE_ATOMIC")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_FUTURE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_generator_control.h", "XL6_CAPTURE_TRIVIAL", "xlir_generator_next(")
        ForbiddenGeneratedC = @("xl6GeneratorRuntimeV", "xl6CaptureRuntimeV", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "ready_future_scalar"
        Source = "test\cases\stdlib_async_ready_scalar_trim.xl"
        Required = @("XRT_MODULE_FUTURE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_FUTURE_CONTINUE", "XRT_MODULE_CANCEL")
        RequiredGeneratedC = @("xl6_future_leaf.h", "xrtPromiseResolveOwnedPolicyV1(promise, value, &xlir_ready_value)", "xl6FutureLeafObserveOutcome(")
        ForbiddenGeneratedC = @("xl6PayloadResolveOwned(", "xlir_ready_string", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "ready_future_text_and_failure"
        Source = "test\cases\stdlib_async_ready_trim.xl"
        Required = @("XRT_MODULE_FUTURE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_FUTURE_CONTINUE")
        RequiredGeneratedC = @("xl6_future_leaf.h", "&xlir_ready_value", "&xlir_ready_string", "xl6FuturePayloadDropString(value, NULL)", "xl6FutureLeafObserveOutcome(")
        ForbiddenGeneratedC = @("xl6PayloadResolveOwned(", "xl6PayloadDropGet(", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "ready_future_error_value"
        Source = "test\cases\stdlib_async_ready_error_trim.xl"
        Required = @("XRT_MODULE_FUTURE", "XRT_MODULE_ERROR")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_FUTURE_CONTINUE")
        RequiredGeneratedC = @("xl6_future_refs.h", "XL6_FUTURE_ERROR_POLICY(xl6FuturePayloadDropError)", "&xlir_ready_error", "xrtErrorRef(*payload)")
        ForbiddenGeneratedC = @("xl6PayloadResolveOwned(", "xlir_ready_future", "xlir_ready_string", "xlir_ready_value", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "ready_future_nested"
        Source = "test\cases\stdlib_async_ready_nested_trim.xl"
        Required = @("XRT_MODULE_FUTURE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_FUTURE_CONTINUE")
        RequiredGeneratedC = @("xl6_future_refs.h", "XL6_FUTURE_NESTED_POLICY(xl6FuturePayloadDropFuture)", "&xlir_ready_future", "&xlir_ready_value", "xrtFutureRef(*payload)")
        ForbiddenGeneratedC = @("xl6PayloadResolveOwned(", "xlir_ready_error", "xlir_ready_string", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "error_global"
        Source = "test\cases\stdlib_error_global_trim.xl"
        Required = @("XRT_MODULE_ERROR", "XRT_MODULE_MUTEX")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_FUTURE")
        RequiredGeneratedC = @("visit(xrtErrorOwnership(", "xl6OwnershipDomainCodeLeaseV1Get()", "xl6StaticModuleDrainForV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6OwnershipDomainNativeFutureV1Get()", "xl6OwnershipDomainGeneratorV1Get()")
        ExpectedOutput = ""
    },
    @{
        Name = "ready_future_global"
        Source = "test\cases\stdlib_async_ready_global_trim.xl"
        Required = @("XRT_MODULE_FUTURE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6PayloadResolveOwned(promise, value, XL6_FUTURE_PAYLOAD_VALUE)", "xl6PayloadObserveOutcome(", "visit(xrtFutureOwnership(", "xl6OwnershipDomainNativeFutureV1Get()")
        ForbiddenGeneratedC = @("xl6_future_leaf.h", "xlir_ready_value")
        ExpectedOutput = ""
    },
    @{
        Name = "future_metadata_global"
        Source = "test\cases\stdlib_future_metadata_only.xl"
        Required = @("XRT_MODULE_FUTURE", "XRT_MODULE_UNICODE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_FUTURE_COMBINE", "XRT_MODULE_TASK_GROUP")
        RequiredGeneratedC = @(" = xl6FutureDebugNameSetV2(", " = xl6FutureDebugNameCopyV2(", " = xl6FutureFirstObservedMsV2(", " = xl6FutureFirstTerminalObservedMsV2(", " = xl6FuturePendingWatchesV2(", "xl6OwnershipDomainNativeFutureV1Get()")
        ForbiddenGeneratedC = @("xl6_future_leaf.h", "xrtValue")
        ExpectedOutput = "Future metadata without aggregate components ok`n"
    },
    @{
        Name = "generator_regex_private"
        Source = "test\cases\stdlib_generator_private_trim.xl"
        Required = @("XRT_MODULE_REGEX_MATCH", "XRT_MODULE_ATOMIC")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_FUTURE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_generator_control.h", "XL6_CAPTURE_TRIVIAL", "xl6RegexMatchPresent(", "xlir_generator_destroy(")
        ForbiddenGeneratedC = @("xl6GeneratorRuntimeV", "xl6CaptureRuntimeV", "xl6RegexMatchCreateV1(", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "generator_mixed_frame"
        Source = "test\cases\stdlib_generator_mixed_trim.xl"
        Required = @("XRT_MODULE_STRING")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_FUTURE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_generator_control.h", "#define XL6_GENERATOR_STRING_FRAME", "XL6_CAPTURE_STRING", "XL6_CAPTURE_TRIVIAL")
        ForbiddenGeneratedC = @("#define XL6_GENERATOR_STRING_ITEM", "xl6GeneratorRuntimeV", "xl6CaptureRuntimeV", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "generator_string_frame_and_item"
        Source = "test\cases\stdlib_generator_string_trim.xl"
        Required = @("XRT_MODULE_STRING")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_FUTURE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("#define XL6_GENERATOR_STRING_FRAME", "#define XL6_GENERATOR_STRING_ITEM", "XL6_CAPTURE_STRING", "XL6_CAPTURE_TRIVIAL", "xlir_generator_item_get(")
        ForbiddenGeneratedC = @("xl6GeneratorRuntimeV", "xl6CaptureRuntimeV", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "generator_pending_error"
        Source = "test\cases\stdlib_generator_pending_error_trim.xl"
        Required = @("XRT_MODULE_ERROR", "XRT_MODULE_STRING")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_FUTURE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("#define XL6_GENERATOR_ERROR_FRAME", "#define XL6_GENERATOR_STRING_FRAME", "#define XL6_GENERATOR_STRING_ITEM", "XL6_CAPTURE_ERROR")
        ForbiddenGeneratedC = @("#define XL6_GENERATOR_ERROR_ITEM", "xl6GeneratorRuntimeV", "xl6CaptureRuntimeV", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "generator_error_frame_and_item"
        Source = "test\cases\stdlib_generator_error_trim.xl"
        Required = @("XRT_MODULE_ERROR", "XRT_MODULE_STRING")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_FUTURE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("#define XL6_GENERATOR_ERROR_FRAME", "#define XL6_GENERATOR_ERROR_ITEM", "XL6_CAPTURE_ERROR", "xrtErrorRef(")
        ForbiddenGeneratedC = @("#define XL6_GENERATOR_FUTURE_", "xl6GeneratorRuntimeV", "xl6CaptureRuntimeV", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "generator_future_frame_and_item"
        Source = "test\cases\stdlib_generator_future_trim.xl"
        Required = @("XRT_MODULE_FUTURE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("#define XL6_GENERATOR_FUTURE_FRAME", "#define XL6_GENERATOR_FUTURE_ITEM", "XL6_CAPTURE_FUTURE", "xrtFutureRef(", "xl6_future_leaf.h")
        ForbiddenGeneratedC = @("#define XL6_GENERATOR_ERROR_", "xl6GeneratorRuntimeV", "xl6CaptureRuntimeV", "xl6PayloadResolveOwned(", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "generator_string_global"
        Source = "test\cases\cgen_generator_string_resource.xl"
        Required = @("XRT_MODULE_STRING", "XRT_MODULE_ATOMIC")
        Forbidden = @("XRT_MODULE_FUTURE", "XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("XL6_CAPTURE_STRING", "xl6GeneratorRuntimeV3Get()", "visit(xlir_generator_ownership(", "xl6OwnershipDomainGeneratorV1Get()")
        ForbiddenGeneratedC = @("xl6_generator_control.h", "#define XL6_GENERATOR_STRING_FRAME", "#define XL6_GENERATOR_STRING_ITEM")
        ExpectedOutput = ""
    },
    @{
        Name = "generator_global_ready"
        Source = "test\cases\stdlib_generator_global_ready_trim.xl"
        Required = @("XRT_MODULE_FUTURE", "XRT_MODULE_ATOMIC")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("XL6_CAPTURE_FUTURE", "xl6OwnershipDomainGeneratorV1Get()", "xl6OwnershipDomainFuturePayloadV1Get()", "xl6StaticModuleDrainForV1(")
        ForbiddenGeneratedC = @("xl6_generator_control.h", "xl6_future_leaf.h", "xl6OwnershipDomainFrameV1Get()", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "async_global_owners"
        Source = "test\cases\stdlib_async_global_owners_trim.xl"
        Required = @("XRT_MODULE_FUTURE_CONTINUE", "XRT_MODULE_CANCEL")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("visit(xrtFutureOwnership(", "visit(xlir_generator_ownership(", "xl6OwnershipDomainGeneratorV1Get()", "xl6OwnershipDomainNativeFutureV1Get()", "xl6OwnershipDomainFrameV1Get()", "xl6StaticModuleDrainForV1(")
        ForbiddenGeneratedC = @("xl6_generator_control.h", "xl6_future_leaf.h", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "async_global_boxed"
        Source = "test\cases\stdlib_async_global_boxed_trim.xl"
        Required = @("XRT_MODULE_VALUE_GRAPH", "XRUNTIME_MODULE_RUNTIME_VALUE_FUTURE")
        Forbidden = @()
        RequiredGeneratedC = @("visit(xrtFutureOwnership(", "visit(xrtValueOwnership(")
        ExpectedOutput = ""
    },
    @{
        Name = "async_worker_private"
        Source = "test\cases\stdlib_async_worker_trim.xl"
        Required = @("XRT_MODULE_FUTURE_CONTINUE", "XRT_MODULE_CANCEL")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_FUTURE_COMBINE", "XRT_MODULE_TASK_GROUP")
        RequiredGeneratedC = @("xl6ContinuationWatchRegister(", "xl6OwnershipDomainFrameV1Get()", "xl6OwnershipDomainNativeFutureV1Get()", "xl6StaticModuleDrainForV1(")
        ForbiddenGeneratedC = @("xl6OwnershipDomainFutureCallbackV1Get()", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "async_worker_boxed"
        Source = "test\cases\stdlib_async_worker_boxed_trim.xl"
        Required = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE_FUTURE")
        Forbidden = @()
        RequiredGeneratedC = @("xl6ContinuationWatchRegister(", "xl6OwnershipDomainFutureCallbackV1Get()")
        ExpectedOutput = ""
    },
    @{
        Name = "regex_presence_worker_private"
        Source = "test\cases\stdlib_regex_presence_worker_trim.xl"
        Required = @("XRT_MODULE_REGEX_MATCH", "XRT_MODULE_FUTURE_CONTINUE", "XRT_MODULE_CANCEL")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_FUTURE_COMBINE", "XRT_MODULE_TASK_GROUP")
        RequiredGeneratedC = @("xl6RegexMatchPresent(", "xl6_regex_search.h", "xl6ContinuationWatchRegister(", "xl6OwnershipDomainFrameV1Get()")
        ForbiddenGeneratedC = @("xl6RegexMatchCreateV1(", "xl6RegexMatchMatchedV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "dir_entries_count_private"
        Source = "test\cases\stdlib_dir_entries_count_trim.xl"
        Required = @("XRT_MODULE_FILE_WALK")
        Forbidden = @("XRT_MODULE_STRING_GLOB", "XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_fs_dir_records_count(", "xrtFileWalk(")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_fs_dir_entries(", "xrtStrGlob(")
        ExpectedOutput = ""
    },
    @{
        Name = "dir_walk_count_private"
        Source = "test\cases\stdlib_dir_walk_count_trim.xl"
        Required = @("XRT_MODULE_FILE_WALK", "XRT_MODULE_STRING_GLOB")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_fs_dir_match_count(", "xrtFileWalk(", "xrtStrGlob(")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_fs_dir_entries(")
        ExpectedOutput = ""
    },
    @{
        Name = "optional_byte_spans"
        Source = "test\cases\stdlib_optional_byte_spans_trim.xl"
        Required = @("XRT_MODULE_FILE_WHOLE", "XRT_MODULE_IO_FILE", "XRT_MODULE_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @(" = xlir_fs_whole_read_span(v", " = xl6_xrt_io_reader_read_span(v", "xl6IoReadFileSpan(", "xl6COwnedDropValueV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_fs_whole_read(", "xl6_xrt_io_read_file(")
        ExpectedOutput = ""
    },
    @{
        Name = "byte_span_aliases"
        Source = "test\cases\stdlib_byte_span_aliases_trim.xl"
        Required = @("XRT_MODULE_FILE_WHOLE", "XRT_MODULE_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @(" = xlir_fs_whole_read_span(v", "xl6COwnedDropValueV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_fs_whole_read(", "xl6COwnedCopyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "guarded_sequences"
        Source = "test\cases\stdlib_guarded_sequences_trim.xl"
        Required = @("XRT_MODULE_UNICODE_TEXT", "XRT_MODULE_STRING")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @(" = xlir_string_scalar_at(v", "xl6COwnedDropValueV1(", "static inline xlir_string xlir_string_copy(xlir_string);", "static inline xlir_string xlir_string_copy(xlir_string source)", "static inline xlir_string xlir_string_scalar_set_copy(")
        ForbiddenGeneratedC = @("xrtValue", "xl6COwnedCopyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "static_function"
        Source = "test\cases\stdlib_static_function_trim.xl"
        Required = @("XRT_MODULE_STRING")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_RUNTIME_CALL")
        RequiredGeneratedC = @(" = xl6TextLowerV1(", " = xl6TextUpperV1(", "if (xrtGetError() == NULL)")
        ForbiddenGeneratedC = @("xlir_closure_new(", "xlir_closure_invoke_", "xl6ClosureRuntime", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "static_math"
        Source = "test\cases\stdlib_static_math_trim.xl"
        Required = @("XRT_MODULE_ERROR")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_RUNTIME_CALL")
        RequiredGeneratedC = @(" = xlir_fn_", ".ok) { ", ".value; goto b")
        ForbiddenGeneratedC = @("xlir_raw_callback_entry_", "xlir_closure_new(", "xlir_closure_invoke_", "xl6ClosureRuntime", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "static_predicate"
        Source = "test\cases\stdlib_static_predicate_trim.xl"
        Required = @("XRT_MODULE_STRING")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_RUNTIME_CALL")
        RequiredGeneratedC = @(" = xl6TextIsUtf8V1(", "xl6TextByteLengthV1(", " = xl6TextCountV1(")
        ForbiddenGeneratedC = @("xlir_raw_callback_entry_", "xlir_closure_new(", "xlir_closure_invoke_", "xl6ClosureRuntime", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "static_function_escape"
        Source = "test\cases\stdlib_static_function_escape_trim.xl"
        Required = @("XRT_MODULE_STRING", "XRUNTIME_MODULE_RUNTIME_CALL", "XRT_MODULE_VALUE_GRAPH")
        Forbidden = @()
        RequiredGeneratedC = @(" = xlir_closure_new(", "->invoke)")
        ExpectedOutput = ""
    },
    @{
        Name = "text_resident_contracts"
        Source = "test\cases\stdlib_text_resident_contracts.xl"
        Required = @("XRT_MODULE_STRING")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_RUNTIME_CALL")
        RequiredGeneratedC = @(" = xl6TextLowerV1(")
        ForbiddenGeneratedC = @("xlir_closure_new(", "xlir_closure_invoke_", "xl6ClosureRuntime", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "local_int_array"
        Source = "test\cases\stdlib_local_int_array_trim.xl"
        Required = @("XRT_MODULE_NUMBER_INTEGER", "XRT_MODULE_CONSOLE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("int64_t stack_array_")
        ForbiddenGeneratedC = @("xrtValue", "xl6ArrayPushV1(", "xlir_xvalue_array_at_i64_or_null(")
        ExpectedOutput = "15`n"
    },
    @{
        Name = "int_literal_loop"
        Source = "test\cases\stdlib_int_literal_loop_trim.xl"
        Required = @("XRT_MODULE_NUMBER_INTEGER", "XRT_MODULE_CONSOLE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("int64_t stack_array_")
        ForbiddenGeneratedC = @("xrtValue", "xl6ArrayPushV1(", "xlir_xvalue_array_at_i64_or_null(")
        ExpectedOutput = "6`n"
    },
    @{
        Name = "literal_loop_string"
        Source = "test\cases\stdlib_literal_loop_string_trim.xl"
        Required = @("XRT_MODULE_STRING", "XRT_MODULE_CONSOLE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("int64_t stack_array_")
        ForbiddenGeneratedC = @("xrtValue", "xl6ArrayValueAppendTakeV1(")
        ExpectedOutput = "abbb`n"
    },
    @{
        Name = "literal_loop_bytes"
        Source = "test\cases\stdlib_literal_loop_bytes_trim.xl"
        Required = @("XRT_MODULE_VALUE")
        Forbidden = @("XRT_MODULE_VALUE_GRAPH", "XRT_MODULE_VALUE_CONTAINER", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("int64_t stack_array_", " = xlir_bytes_set_copy(", "visit(xrtValueOwnership(")
        ForbiddenGeneratedC = @(" = xrtValueInt(", "xl6ArrayValueAppendTakeV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "local_int_array_mixed"
        Source = "test\cases\stdlib_local_int_array_mixed_trim.xl"
        Required = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_TYPED_ARRAY")
        RequiredGeneratedC = @("int64_t stack_array_", " = xl6ArrayReadI64V1(")
        Forbidden = @("XRUNTIME_MODULE_RUNTIME_VALUE_CALLABLE")
        ExpectedOutput = "18`n"
    },
    @{
        Name = "bytes_global_owner"
        Source = "test\cases\stdlib_bytes_global_owner_trim.xl"
        Required = @("XRT_MODULE_VALUE")
        Forbidden = @("XRT_MODULE_VALUE_CONTAINER", "XRT_MODULE_VALUE_GRAPH")
        RequiredGeneratedC = @("visit(xrtValueOwnership(", "xl6OwnershipCatalogCreateV1(", "xl6StaticModuleDrainForV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "bytes_global_var"
        Source = "test\cases\stdlib_bytes_global_var_trim.xl"
        Required = @("XRT_MODULE_VALUE_GRAPH", "XRT_MODULE_VALUE_CONTAINER")
        RequiredGeneratedC = @("visit(xrtValueOwnership(", "xlir_xvalue_cast_checked(")
        Forbidden = @("XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = ""
    },
    @{
        Name = "checked_bytes"
        Source = "test\cases\stdlib_checked_bytes_trim.xl"
        Required = @("XRT_MODULE_VALUE")
        Forbidden = @("XRT_MODULE_VALUE_GRAPH", "XRT_MODULE_VALUE_CONTAINER", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_xvalue_cast_checked(", "*(xvalue**)outValue = xrtValueRetain(source)")
        ForbiddenGeneratedC = @("xlir_string_from_utf8(", "xl6ErrorValueReadRefV1(", "xrtValueGetString(source,", "xrtValueGetInt(source,", "xlir_bytes_view_exact(", "xlir_sequence_index(")
        ExpectedOutput = ""
    },
    @{
        Name = "bytes_dynamic_equality"
        Source = "test\cases\stdlib_bytes_dynamic_equality_trim.xl"
        Required = @("XRT_MODULE_VALUE_GRAPH")
        RequiredGeneratedC = @("return xrtValueEqual(left, right)")
        Forbidden = @("XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = ""
    },
    @{
        Name = "nullable_bytes_cast"
        Source = "test\cases\stdlib_nullable_bytes_cast_trim.xl"
        Required = @("XRT_MODULE_VALUE")
        Forbidden = @("XRT_MODULE_VALUE_GRAPH", "XRT_MODULE_VALUE_CONTAINER", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @(" = xl6ValueTryBytesV1(v", " = xlir_bytes_length(v")
        ForbiddenGeneratedC = @("xlir_xvalue_project_retain(", "xlir_xvalue_cast_checked(", "xlir_string_from_utf8(", "xlir_bytes_compare(", "xlir_bytes_concat(", "xlir_bytes_at(", "xlir_bytes_set_copy(", "xlir_sequence_index(")
        ExpectedOutput = ""
    },
    @{
        Name = "file_read_span"
        Source = "test\cases\stdlib_file_read_span_trim.xl"
        Required = @("XRT_MODULE_FILE_WHOLE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xrtFileReadAllLimit(", "XL6_COwnedV1")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_fs_whole_read(")
        ExpectedOutput = ""
    },
    @{
        Name = "binary_text_span"
        Source = "test\cases\stdlib_binary_text_span_trim.xl"
        Required = @("XRT_MODULE_CRYPTO_SHA256", "XRT_MODULE_FILE_WHOLE", "XRT_MODULE_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6CryptoSha256BytesHexSpanV1(", "xl6CodecHexBytesSpanV1(", "xl6CodecBase64BytesSpanV1(", "xl6CodecPercentBytesSpanV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6CryptoSha256BytesHexV1(", "xl6BufferBytesV1(", "xl6_xrt_fs_whole_read(")
        ExpectedOutput = ""
    },
    @{
        Name = "raw_digest_span"
        Source = "test\cases\stdlib_raw_digest_span_trim.xl"
        Required = @("XRT_MODULE_CRYPTO_MD5", "XRT_MODULE_CRYPTO_SHA1", "XRT_MODULE_CRYPTO_SHA224", "XRT_MODULE_CRYPTO_SHA256", "XRT_MODULE_CRYPTO_SHA512", "XRT_MODULE_CRYPTO_SHA512_256", "XRT_MODULE_FILE_WHOLE", "XRT_MODULE_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xrtSha256(", "xrtSecureZero(digest", "xl6CodecHexBytesSpanV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6CryptoSha256TextV1(", "xl6CryptoSha256BytesSpanV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "static_bytes_view"
        Source = "test\cases\stdlib_static_bytes_view_trim.xl"
        Required = @("XRT_MODULE_CRYPTO_SHA256", "XRT_MODULE_CODEC_HEX")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("static const unsigned char static_bytes_", "xl6CodecHexBytesSpanV1(", "xlir_Sha256_digest_span(")
        ForbiddenGeneratedC = @("xrtValue", "xl6CryptoSha256BytesV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "byte_span_observers"
        Source = "test\cases\stdlib_byte_span_observers_trim.xl"
        Required = @("XRT_MODULE_CODEC_BASE64", "XRT_MODULE_CONSOLE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("static const unsigned char static_bytes_", "memcmp(a.Data,b.Data,n)", "xlir_print_bytes(")
        ForbiddenGeneratedC = @("xrtValue", "xlir_bytes_compare(")
        ExpectedOutput = 'bytes("") bytes("YQD/") end' + "`n"
    },
    @{
        Name = "process_exec"
        Source = "test\cases\xlir_process_exec_bridge.xl"
        Required = @("XRT_MODULE_PROCESS_RUN")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_PROCESS_PIPELINE")
        RequiredGeneratedC = @("xl6ProcessExecV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6ProcessCommandShellV1(", "xl6ProcessRunOptionsCreateV1(", "xl6ProcessRunV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "process_success"
        Source = "test\cases\xlir_process_success_bridge.xl"
        Required = @("XRT_MODULE_PROCESS_RUN")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_PROCESS_PIPELINE")
        RequiredGeneratedC = @("xl6ProcessSuccessV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6ProcessCommandShellV1(", "xl6ProcessRunOptionsCreateV1(", "xl6ProcessRunV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "process_exit_code"
        Source = "test\cases\xlir_process_exit_code_bridge.xl"
        Required = @("XRT_MODULE_PROCESS_RUN")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_PROCESS_PIPELINE")
        RequiredGeneratedC = @("xl6ProcessExitCodeV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6ProcessCommandShellV1(", "xl6ProcessRunOptionsCreateV1(", "xl6ProcessRunV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "log_global"
        Source = "test\cases\stdlib_log_global_only.xl"
        Required = @("XRT_MODULE_LOGGER_CORE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRT_MODULE_LOGGER_CONSOLE", "XRT_MODULE_LOGGER_FORMAT")
        RequiredGeneratedC = @("xl6LogDefaultWriteV1(", "xl6LogDefaultFlushV1(")
        ForbiddenGeneratedC = @("xl6LogHandlePolicyV1Get(", "xl6OwnershipDomainLogV1Get(", "xrtValue")
        ExpectedOutput = ""
    },
    @{
        Name = "print_null"
        Source = "test\cases\stdlib_print_null.xl"
        Required = @("XRT_MODULE_CONSOLE")
        Forbidden = @("XRT_MODULE_VALUE_GRAPH", "XRUNTIME_MODULE_RUNTIME_VALUE_CALLABLE")
        ExpectedOutput = "null null`n"
    },
    @{
        Name = "print_c_bool"
        Source = "test\cases\stdlib_print_c_bool.xl"
        Required = @("XRT_MODULE_CONSOLE", "XRT_MODULE_JSONL_SCAN", "XRT_MODULE_XLONL_SCAN")
        Forbidden = @("XRT_MODULE_XLONL_READ", "XRT_MODULE_XLON_READ", "XRT_MODULE_VALUE_GRAPH", "XRT_MODULE_VALUE_CONTAINER", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_XLON_WRITE")
        ExpectedOutput = "true false`ntrue false`n"
    },
    @{
        Name = "var_number_text"
        Source = "test\cases\stdlib_var_number_text_trim.xl"
        Required = @("XRT_MODULE_VALUE", "XRT_MODULE_XLON_WRITE")
        Forbidden = @("XRT_MODULE_NUMBER_FORMAT")
        ExpectedOutput = "-9223372036854775808 18446744073709551615 -0.0 2.0`n-9223372036854775808/18446744073709551615/-0.0/2.0`n"
    },
    @{
        Name = "print_native_scalars"
        Source = "test\cases\stdlib_print_native_scalars_trim.xl"
        Required = @("XRT_MODULE_CONSOLE", "XRT_MODULE_NUMBER_INTEGER", "XRT_MODULE_NUMBER_FLOAT")
        Forbidden = @("XRT_MODULE_NUMBER_FORMAT", "XRT_MODULE_VALUE", "XRT_MODULE_XLON_WRITE", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "3 1.5`n"
    },
    @{
        Name = "print_nullable_scalars"
        Source = "test\cases\stdlib_print_nullable_trim.xl"
        Required = @("XRT_MODULE_CONSOLE", "XRT_MODULE_NUMBER_INTEGER", "XRT_MODULE_NUMBER_FLOAT", "XRT_MODULE_CURRENCY")
        Forbidden = @("XRT_MODULE_NUMBER_FORMAT", "XRT_MODULE_VALUE", "XRT_MODULE_XLON_WRITE", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "null null null null`n-17 false 0.10000000149011612 -123.4500`n"
    },
    @{
        Name = "print_error"
        Source = "test\cases\stdlib_print_error_trim.xl"
        Required = @("XRT_MODULE_CONSOLE", "XRT_MODULE_ERROR")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_XLON_WRITE", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "message`nnull`n"
    },
    @{
        Name = "print_nullable_pointer"
        Source = "test\cases\stdlib_print_nullable_pointer_trim.xl"
        Required = @("XRT_MODULE_CONSOLE")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_XLON_WRITE", "XRUNTIME_MODULE_TYPED_")
    },
    @{
        Name = "print_type_pointer"
        Source = "test\cases\stdlib_print_type_pointer_trim.xl"
        Required = @("XRT_MODULE_CONSOLE", "XRT_MODULE_NUMBER_INTEGER")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_XLON_WRITE", "XRUNTIME_MODULE_TYPED_")
    },
    @{
        Name = "integer_text_convert"
        Source = "test\cases\stdlib_integer_text_convert_trim.xl"
        Required = @("XRT_MODULE_NUMBER_INTEGER")
        Forbidden = @("XRT_MODULE_NUMBER_FORMAT", "XRT_MODULE_VALUE", "XRUNTIME_MODULE_VALUE_CONVERT", "XRUNTIME_MODULE_RUNTIME_CONVERT", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "17 -128 18446744073709551615`n"
    },
    @{
        Name = "float_text_convert"
        Source = "test\cases\stdlib_float_text_convert_trim.xl"
        Required = @("XRT_MODULE_NUMBER_FLOAT")
        Forbidden = @("XRT_MODULE_NUMBER_FORMAT", "XRT_MODULE_VALUE", "XRUNTIME_MODULE_VALUE_CONVERT", "XRUNTIME_MODULE_RUNTIME_CONVERT", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "0.1 0.10000000149011612 -inf`n"
    },
    @{
        Name = "native_scalar_convert"
        Source = "test\cases\stdlib_native_scalar_convert_trim.xl"
        Required = @("XRUNTIME_MODULE_RUNTIME_CONVERT")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_VALUE_CONVERT", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "2.0 -17 0.10000000149011612`n"
    },
    @{
        Name = "type_name"
        Source = "test\cases\stdlib_type_name_trim.xl"
        Required = @("XRT_MODULE_STRING")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_XLON_WRITE", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "int`nstring`nnull`n"
    },
    @{
        Name = "integer_string"
        Source = "test\cases\stdlib_integer_string_trim.xl"
        Required = @("XRT_MODULE_NUMBER_INTEGER")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_NUMBER_FORMAT", "XRT_MODULE_NUMBER_FLOAT")
        ExpectedOutput = "-9223372036854775808`n18446744073709551615`n"
    },
    @{
        Name = "integer_format"
        Source = "test\cases\stdlib_integer_format_trim.xl"
        Required = @("XRT_MODULE_NUMBER_FORMAT_INTEGER")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_NUMBER_FORMAT_FLOAT", "XRT_MODULE_NUMBER_FLOAT")
        ExpectedOutput = "0X0000FF`n18,446,744,073,709,551,615`n"
    },
    @{
        Name = "float_parse"
        Source = "test\cases\stdlib_float_parse_trim.xl"
        Required = @("XRT_MODULE_NUMBER_FLOAT")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_NUMBER_FORMAT", "XRT_MODULE_NUMBER_INTEGER")
        ExpectedOutput = "float parse`n"
    },
    @{
        Name = "float_shortest"
        Source = "test\cases\stdlib_float_shortest_trim.xl"
        Required = @("XRT_MODULE_NUMBER_FLOAT")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_NUMBER_FORMAT", "XRT_MODULE_NUMBER_INTEGER", "XRT_MODULE_UNICODE")
        ExpectedOutput = "0.10000000149011612 -0.0`nnan:-0.0`n"
    },
    @{
        Name = "float_format"
        Source = "test\cases\stdlib_float_format_trim.xl"
        Required = @("XRT_MODULE_NUMBER_FORMAT_FLOAT")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_NUMBER_FORMAT_INTEGER", "XRT_MODULE_NUMBER_INTEGER", "XRT_MODULE_UNICODE")
        ExpectedOutput = "-0.00`n12.50%`n2.0`n0.125`n"
    },
    @{
        Name = "string_byte_query"
        Source = "test\cases\stdlib_string_byte_query_trim.xl"
        Required = @("XRT_MODULE_ERROR")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "byte query`n"
    },
    @{
        Name = "unicode_text"
        Source = "test\cases\stdlib_unicode_text_trim.xl"
        Required = @("XRT_MODULE_UNICODE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "unicode text`n"
    },
    @{
        Name = "encoding_detect_literal_loop"
        Source = "test\cases\stdlib_encoding_detect.xl"
        Required = @("XRT_MODULE_CHARSET_DETECT", "XRT_MODULE_CHARSET")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("int64_t stack_array_", " = xl6EncodingEncodeRaw(")
        ForbiddenGeneratedC = @("xrtValue", "xl6ArrayPushV1(", "xl6ArrayValueAppendTakeV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "encoding_managed_bytes_literal_loop"
        Source = "test\cases\stdlib_encoding.xl"
        Required = @("XRT_MODULE_CHARSET", "XRT_MODULE_VALUE")
        Forbidden = @("XRT_MODULE_VALUE_GRAPH", "XRT_MODULE_VALUE_CONTAINER", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("int64_t stack_array_", " = xlir_bytes_set_copy(", "visit(xrtValueOwnership(")
        ForbiddenGeneratedC = @(" = xrtValueInt(", "xl6ArrayPushV1(", "xl6ArrayValueAppendTakeV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "encoding_detect_text"
        Source = "test\cases\stdlib_encoding_detect_text_trim.xl"
        Required = @("XRT_MODULE_CHARSET_DETECT")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "encoding detect`n"
    },
    @{
        Name = "sha256_text"
        Source = "test\cases\stdlib_crypto_sha256_only.xl"
        Required = @("XRT_MODULE_CRYPTO_SHA256")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = ""
    },
    @{
        Name = "native_digest_hex"
        Source = "test\cases\stdlib_crypto_digest_trim.xl"
        Required = @("XRT_MODULE_CRYPTO_SHA256", "XRT_MODULE_CRYPTO_HMAC_SHA256", "XRT_MODULE_CRYPTO_HMAC_SHA512")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "native digest`n"
    },
    @{
        Name = "crypto_literal"
        Source = "test\cases\stdlib_crypto_literal_trim.xl"
        Required = @("XRT_MODULE_CRYPTO_SHA256", "XRT_MODULE_CRYPTO_HMAC_SHA256")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("static_text_", " = xl6CryptoSha256TextHexV1(", " = xlir_Sha256_digest_span(", " = xl6CryptoHmacSha256TextHexSpanV1(")
        ForbiddenGeneratedC = @("xrtValue", " = xlir_string_from_utf8((const char*)(const unsigned char[])")
        ExpectedOutput = "59b271ae1bbcb1d31d41929817f4b16fb439eb4f31520b5ad1d5ce98920a7138`n32`n29c5f0eea2d0a51b661193b3a56191192b2861f543ea0499a7f9725f7e7062fc`n"
    },
    @{
        Name = "hmac_text_span"
        Source = "test\cases\stdlib_hmac_text_span_trim.xl"
        Required = @("XRT_MODULE_CRYPTO_HMAC_SHA256", "XRT_MODULE_CRYPTO_HMAC_SHA512")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @(" = xl6CryptoHmacSha256TextHexSpanV1(", " = xl6CryptoHmacSha384TextHexSpanV1(", " = xl6CryptoHmacSha512TextHexSpanV1(")
        ForbiddenGeneratedC = @("xrtValue", "TextHexV1(", "xl6COwnedCopyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "hmac_digest"
        Source = "test\cases\stdlib_hmac_digest_trim.xl"
        Required = @("XRT_MODULE_CRYPTO_HMAC_SHA256", "XRT_MODULE_CRYPTO_HMAC_SHA512")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_HmacSha256_digest_span(key, data,", "xlir_HmacSha384_digest_span(key, data,", "xlir_HmacSha512_digest_span(key, data,", "static_text_", "xrtSecureZero(digest,")
        ForbiddenGeneratedC = @("xrtValue", "xl6CryptoHmac", "xl6COwnedCopyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "hmac_digest_mixed"
        Source = "test\cases\stdlib_hmac_digest_mixed.xl"
        Required = @("XRT_MODULE_CRYPTO_HMAC_SHA256", "XRT_MODULE_VALUE")
        Forbidden = @("XRUNTIME_MODULE_TYPED_", "XRT_MODULE_VALUE_CONTAINER", "XRT_MODULE_VALUE_GRAPH")
        RequiredGeneratedC = @("xlir_HmacSha256_digest_span(key, data,", "xrtValueGetBytes(", " = xl6CryptoHmacSha256BytesSpanV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "hmac_buffer_digest"
        Source = "test\cases\stdlib_hmac_buffer_digest_trim.xl"
        Required = @("XRT_MODULE_BUFFER", "XRT_MODULE_CRYPTO_HMAC_SHA256", "XRT_MODULE_CRYPTO_HMAC_SHA512")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_HmacSha256_digest_span(key, xrtBufferView(", "xlir_HmacSha384_digest_span(key, xrtBufferView(", "xlir_HmacSha512_digest_span(key, xrtBufferView(")
        ForbiddenGeneratedC = @("xrtValue", "xl6BufferHandlePolicyV1Get(", "xl6CryptoHmac", "xl6COwnedCopyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "hmac_buffer_digest_mixed"
        Source = "test\cases\stdlib_hmac_buffer_digest_mixed.xl"
        Required = @("XRT_MODULE_BUFFER", "XRT_MODULE_CRYPTO_HMAC_SHA256", "XRT_MODULE_VALUE")
        Forbidden = @("XRT_MODULE_VALUE_GRAPH", "XRT_MODULE_VALUE_CONTAINER", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_HmacSha256_digest_span(key, xrtBufferView(", "xrtValueGetBytes(", " = xl6CryptoHmacSha256BufferV1(", " = xl6CryptoHmacSha256BufferSpanV1(")
        ForbiddenGeneratedC = @("xl6BufferHandlePolicyV1Get(", "xl6NativeHandleAccessBeginV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "chacha20_without_buffer"
        Source = "test\cases\stdlib_crypto_chacha20_only.xl"
        Required = @("XRT_MODULE_CRYPTO_CHACHA20")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_BUFFER", "XRT_MODULE_CRYPTO_CHACHA20_POLY1305", "XRT_MODULE_TLS")
        RequiredGeneratedC = @("static_bytes_", " = xl6CryptoChaCha20Raw(key, nonce, data,", "xl6COwnedDropValueV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6CryptoChaCha20BytesV1(", "xl6CryptoChaCha20BytesSpanV1(", "xl6COwnedCopyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "chacha20_private_inputs"
        Source = "test\cases\stdlib_crypto_chacha20_values.xl"
        Required = @("XRT_MODULE_CRYPTO_CHACHA20", "XRT_MODULE_CODEC_HEX", "XRT_MODULE_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_CRYPTO_CHACHA20_POLY1305", "XRT_MODULE_TLS")
        RequiredGeneratedC = @(" = xl6CryptoChaCha20Raw(key, nonce, data,", "xl6TextSelectRaw(&text,", " = xl6BufferChecked(v", "xl6COwnedDropValueV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6NativeHandle", "xl6CryptoChaCha20BufferV1(", "xl6CryptoChaCha20TextV1(", "xl6CryptoChaCha20BytesV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "chacha20_mixed"
        Source = "test\cases\stdlib_crypto_chacha20_mixed.xl"
        Required = @("XRT_MODULE_CRYPTO_CHACHA20", "XRT_MODULE_BUFFER", "XRT_MODULE_VALUE")
        Forbidden = @("XRUNTIME_MODULE_TYPED_", "XRT_MODULE_CRYPTO_CHACHA20_POLY1305", "XRT_MODULE_TLS")
        RequiredGeneratedC = @(" = xl6CryptoChaCha20BytesSpanV1(view0, view1,", " = xl6CryptoChaCha20Raw(key, nonce, data,", " = xl6BufferChecked(v", "xl6BufferHandlePolicyV1Get(", " = xl6CryptoChaCha20BufferV1(", "native_access_2.raw")
        ExpectedOutput = ""
    },
    @{
        Name = "cbytes_timing_safe_equal"
        Source = "test\cases\stdlib_crypto_equal_trim.xl"
        Required = @("XRT_MODULE_CRYPTO_CORE")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "timing-safe equality`n"
    },
    @{
        Name = "crypto_byte_pairs"
        Source = "test\cases\stdlib_crypto_byte_pairs_trim.xl"
        Required = @("XRT_MODULE_CRYPTO_CORE", "XRT_MODULE_CRYPTO_HMAC_SHA256", "XRT_MODULE_CRYPTO_HMAC_SHA512")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @(" = xl6CryptoTimingSafeEqualSpanV1(", " = xl6CryptoHmacSha256BytesHexSpanV1(", " = xl6CryptoHmacSha384BytesHexSpanV1(", " = xl6CryptoHmacSha512BytesHexSpanV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6CryptoTimingSafeEqualV1(", "BytesHexV1(", "xl6COwnedCopyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "crypto_buffer_hex"
        Source = "test\cases\stdlib_crypto_buffer_hex_trim.xl"
        Required = @("XRT_MODULE_BUFFER", "XRT_MODULE_CRYPTO_MD5", "XRT_MODULE_CRYPTO_SHA1", "XRT_MODULE_CRYPTO_SHA224", "XRT_MODULE_CRYPTO_SHA256", "XRT_MODULE_CRYPTO_SHA512", "XRT_MODULE_CRYPTO_SHA512_256", "XRT_MODULE_CRYPTO_HMAC_SHA256", "XRT_MODULE_CRYPTO_HMAC_SHA512")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @(" = xl6CryptoSha256BufferHexV1(v", " = xl6CryptoHmacSha256BufferHexSpanV1(", " = xl6CryptoHmacSha384BufferHexSpanV1(", " = xl6CryptoHmacSha512BufferHexSpanV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6BufferHandleV1(", "xl6BufferHandlePolicyV1Get(", "xl6COwnedCopyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "crypto_buffer_digest"
        Source = "test\cases\stdlib_crypto_buffer_digest_trim.xl"
        Required = @("XRT_MODULE_BUFFER", "XRT_MODULE_CRYPTO_MD5", "XRT_MODULE_CRYPTO_SHA1", "XRT_MODULE_CRYPTO_SHA224", "XRT_MODULE_CRYPTO_SHA256", "XRT_MODULE_CRYPTO_SHA512", "XRT_MODULE_CRYPTO_SHA512_256")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_CRYPTO_HMAC")
        RequiredGeneratedC = @("xlir_Md5_digest_span(xrtBufferView(", "xlir_Sha1_digest_span(xrtBufferView(", "xlir_Sha224_digest_span(xrtBufferView(", "xlir_Sha256_digest_span(xrtBufferView(", "xlir_Sha384_digest_span(xrtBufferView(", "xlir_Sha512_digest_span(xrtBufferView(", "xlir_Sha512_256_digest_span(xrtBufferView(")
        ForbiddenGeneratedC = @("xrtValue", "xl6CryptoSha256BufferV1(", "xl6BufferHandlePolicyV1Get(", "xl6COwnedCopyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "crypto_buffer_hex_mixed"
        Source = "test\cases\stdlib_crypto_buffer_hex_mixed.xl"
        Required = @("XRT_MODULE_BUFFER", "XRT_MODULE_CRYPTO_HMAC_SHA256")
        Forbidden = @("XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("extern xlir_string xl6CryptoHmacSha256BufferHexV1(const xvalue*, void*, int64_t)", " = xl6CryptoSha256BufferV1(", "xl6NativeHandleAccessBeginV1(", "xl6BufferHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "crypto_byte_pairs_mixed"
        Source = "test\cases\stdlib_crypto_byte_pairs_mixed.xl"
        Required = @("XRT_MODULE_CRYPTO_CORE", "XRT_MODULE_CRYPTO_HMAC_SHA256", "XRT_MODULE_VALUE")
        Forbidden = @("XRUNTIME_MODULE_TYPED_", "XRT_MODULE_VALUE_CONTAINER", "XRT_MODULE_VALUE_GRAPH")
        RequiredGeneratedC = @(" = xl6CryptoTimingSafeEqualSpanV1(", " = xl6CryptoTimingSafeEqualV1(", " = xl6CryptoHmacSha256BytesHexSpanV1(", " = xl6CryptoHmacSha256BytesHexV1(", "xrtValueGetBytes(")
        ExpectedOutput = ""
    },
    @{
        Name = "string_join_literal"
        Source = "test\cases\stdlib_text_join_literal_trim.xl"
        Required = @("XRT_MODULE_STRING", "XRT_MODULE_UNICODE_TEXT")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "alpha / beta / gamma`n"
    },
    @{
        Name = "string_join_local"
        Source = "test\cases\stdlib_text_join_local_trim.xl"
        Required = @("XRT_MODULE_STRING", "XRT_MODULE_UNICODE_TEXT")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "alpha / beta / gamma`n"
    },
    @{
        Name = "string_join_pieces"
        Source = "test\cases\stdlib_text_join_pieces_trim.xl"
        Required = @("XRT_MODULE_STRING_SPLIT", "XRT_MODULE_UNICODE_TEXT")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "joined text pieces`n"
    },
    @{
        Name = "string_join_local_pieces"
        Source = "test\cases\stdlib_text_join_local_pieces_trim.xl"
        Required = @("XRT_MODULE_STRING_SPLIT", "XRT_MODULE_UNICODE_TEXT")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "joined local text pieces`n"
    },
    @{
        Name = "string_piece_index"
        Source = "test\cases\stdlib_text_piece_index_trim.xl"
        Required = @("XRT_MODULE_STRING_SPLIT", "XRT_MODULE_UNICODE_TEXT")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "selected text pieces`n"
    },
    @{
        Name = "string_piece_safe_index"
        Source = "test\cases\stdlib_text_piece_safe_index_trim.xl"
        Required = @("XRT_MODULE_STRING_SPLIT", "XRT_MODULE_UNICODE_TEXT")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "safely selected text pieces`n"
    },
    @{
        Name = "string_local_piece_count"
        Source = "test\cases\stdlib_text_local_count_trim.xl"
        Required = @("XRT_MODULE_STRING_SPLIT", "XRT_MODULE_UNICODE_TEXT")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "counted local text pieces`n"
    },
    @{
        Name = "string_local_piece_mixed"
        Source = "test\cases\stdlib_text_local_mixed_trim.xl"
        Required = @("XRT_MODULE_STRING_SPLIT", "XRT_MODULE_UNICODE_TEXT")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "counted and read local text pieces`n"
    },
    @{
        Name = "string_piece_loop"
        Source = "test\cases\stdlib_text_piece_loop_trim.xl"
        Required = @("XRT_MODULE_STRING_SPLIT", "XRT_MODULE_UNICODE_TEXT")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "iterated over text pieces`n"
    },
    @{
        Name = "string_piece_local_loop"
        Source = "test\cases\stdlib_text_piece_local_loop_trim.xl"
        Required = @("XRT_MODULE_STRING_SPLIT", "XRT_MODULE_UNICODE_TEXT")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "iterated over local text pieces`n"
    },
    @{
        Name = "string_iterator_loop"
        Source = "test\cases\stdlib_text_iterator_loop_trim.xl"
        Required = @("XRT_MODULE_STRING_SPLIT", "XRT_MODULE_UNICODE_TEXT")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "iterated without a text iterator object`n"
    },
    @{
        Name = "digest_stream_text"
        Source = "test\cases\stdlib_crypto_stream_trim.xl"
        Required = @("XRT_MODULE_CRYPTO_SHA256", "XRT_MODULE_CRYPTO_SHA512_256", "XRT_MODULE_CRYPTO_HMAC_SHA256")
        Forbidden = @("XRT_MODULE_BUFFER", "XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @(" = xl6CryptoSha256CloneV1(", "xl6CryptoSha256ResetV1(v", " = xl6CryptoHmacSha256CreateSpanV1(", "xl6CryptoSha512_256DestroyV1(xlir_released)")
        ForbiddenGeneratedC = @("xrtValue", "xl6NativeHandle", "HandlePolicyV1Get(", "xl6COwnedCopyV1(")
        ExpectedOutput = "digest streams`n"
    },
    @{
        Name = "digest_stream_bytes"
        Source = "test\cases\stdlib_crypto_stream_bytes_trim.xl"
        Required = @("XRT_MODULE_BUFFER", "XRT_MODULE_CRYPTO_SHA256", "XRT_MODULE_CRYPTO_HMAC_SHA256", "XRT_MODULE_CRYPTO_HMAC_SHA512")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6CryptoSha256UpdateBufferV1(v", " = xl6CryptoHmacSha256CreateSpanV1(", "xl6CryptoHmacSha256UpdateBytesSpanV1(v", "xl6CryptoHmacSha384UpdateBufferV1(v", "xl6CryptoHmacSha512UpdateTextV1(v")
        ForbiddenGeneratedC = @("xrtValue", "xl6NativeHandle", "HandlePolicyV1Get(", "xl6COwnedCopyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "digest_stream_final"
        Source = "test\cases\stdlib_crypto_stream_final_trim.xl"
        Required = @("XRT_MODULE_THREAD", "XRT_MODULE_CRYPTO_MD5", "XRT_MODULE_CRYPTO_SHA1", "XRT_MODULE_CRYPTO_SHA224", "XRT_MODULE_CRYPTO_SHA256", "XRT_MODULE_CRYPTO_SHA512", "XRT_MODULE_CRYPTO_SHA512_256", "XRT_MODULE_CRYPTO_HMAC_SHA256", "XRT_MODULE_CRYPTO_HMAC_SHA512")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6DigestStreamChecked(raw)", "xrtSha256Final(&self->state,", "xrtHmacSha512Final(&self->state,", " = xlir_Sha256_final_span(v", " = xlir_HmacSha384_final_span(v", "xrtSecureZero(digest,sizeof(digest))")
        ForbiddenGeneratedC = @("xrtValue", "xl6NativeHandle", "HandlePolicyV1Get(", "FinalV1(", "xl6COwnedCopyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "discard_private_bytes"
        Source = "test\cases\stdlib_discard_bytes_trim.xl"
        Required = @("XRT_MODULE_BUFFER", "XRT_MODULE_IO", "XRT_MODULE_RANDOM", "XRT_MODULE_CRYPTO_SHA256")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @(" = xl6_xrt_io_reader_read_span(v", " = xlir_rng_bytes_span(v", "xl6BufferBytesSnapshotV1(v", " = xlir_Sha256_final_span(v", "xl6COwnedDropValueV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6NativeHandle", "xl6CryptoSha256FinalV1(", "xl6COwnedCopyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "digest_stream_mixed"
        Source = "test\cases\stdlib_crypto_stream_mixed.xl"
        Required = @("XRT_MODULE_BUFFER", "XRT_MODULE_CRYPTO_SHA256", "XRT_MODULE_CRYPTO_HMAC_SHA256")
        Forbidden = @("XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6CryptoSha256HandlePolicyV1Get(", "xl6BufferHandlePolicyV1Get(", "xl6CryptoHmacSha256UpdateBytesV1(v", " = xl6CryptoHmacSha256FinalV1(", " = xlir_HmacSha256_final_span(v", "xl6CryptoHmacSha256DestroyV1(xlir_released)", " = xl6CryptoSha256FinalV1(", " = xlir_bytes_at(v", " = xlir_bytes_set_copy(v")
        ForbiddenGeneratedC = @("xl6CryptoHmacSha256HandlePolicyV1Get(", "xlir_Sha256_final_span(", "xlir_bytes_compare(", "xlir_bytes_concat(", "xlir_bytes_length(")
        ExpectedOutput = ""
    },
    @{
        Name = "cbytes_codecs"
        Source = "test\cases\stdlib_cbytes_codec_trim.xl"
        Required = @("XRT_MODULE_CODEC_HEX", "XRT_MODULE_CODEC_BASE64", "XRT_MODULE_CODEC_PERCENT", "XRT_MODULE_CRC32")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "cbytes codecs`n"
    },
    @{
        Name = "cbytes_interpolation"
        Source = "test\cases\stdlib_cbytes_interpolation_trim.xl"
        Required = @("XRT_MODULE_CODEC_BASE64")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_XLON", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "cbytes interpolation`n"
    },
    @{
        Name = "encoding_span"
        Source = "test\cases\stdlib_encoding_span_trim.xl"
        Required = @("XRT_MODULE_CHARSET")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "encoding span`n"
    },
    @{
        Name = "encoding_private_span"
        Source = "test\cases\stdlib_encoding_private_span_trim.xl"
        Required = @("XRT_MODULE_CHARSET")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6EncodingDecodeSpanV1(", "xl6EncodingBomSpanV1(", "xl6EncodingBomSizeSpanV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6EncodingDecodeV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "encoding_private_output"
        Source = "test\cases\stdlib_encoding_private_output_trim.xl"
        Required = @("XRT_MODULE_CHARSET", "XRT_MODULE_CODEC_HEX")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6EncodingEncodeRaw(", "xl6EncodingTranscodeRaw(", "xl6EncodingDecodeSpanV1(", "xl6EncodingBomBytesRaw(")
        ForbiddenGeneratedC = @("xrtValue", "xl6EncodingEncodeV1(", "xl6EncodingTranscodeV1(", "xl6EncodingTranscodeSpanV1(", "xl6EncodingBomBytesV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "cbytes_storage"
        Source = "test\cases\stdlib_cbytes_storage_trim.xl"
        Required = @("XRT_MODULE_MEMORY", "XRT_MODULE_ATOMIC")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6COwnedTakeV1(", "xl6COwnedDropValueV1(")
        ForbiddenGeneratedC = @("xrtValue", "xlir_string_from_utf8(")
        ExpectedOutput = ""
    },
    @{
        Name = "string_chars_private"
        Source = "test\cases\stdlib_string_chars_trim.xl"
        Required = @("XRT_MODULE_UNICODE_TEXT")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_STRING_SPLIT")
        RequiredGeneratedC = @("xl6TextCharsCount(", "xl6TextCharRead(", "xl6TextCharLoopBorrow(", "xl6TextCharLoopOpen(")
        ForbiddenGeneratedC = @("xrtValue", "xl6TextCharsV2(")
        ExpectedOutput = ""
    },
    @{
        Name = "string_bytes_private"
        Source = "test\cases\stdlib_string_bytes_trim.xl"
        Required = @("XRT_MODULE_CODEC_HEX")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6TextBytesRaw(", "static_bytes_")
        ForbiddenGeneratedC = @("xrtValue", "xl6TextBytesV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "bytes_concat_private"
        Source = "test\cases\stdlib_bytes_concat_trim.xl"
        Required = @("XRT_MODULE_CODEC_HEX")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("(XL6_COwnedV1){data,size,NULL}", "projection_ok_")
        ForbiddenGeneratedC = @("xrtValue", "xlir_bytes_concat(", "xl6COwnedTakeV1(data,size,xrtFree)")
        ExpectedOutput = ""
    },
    @{
        Name = "encoding_private_observers"
        Source = "test\cases\stdlib_encoding_private_observers_trim.xl"
        Required = @("XRT_MODULE_CHARSET_DETECT", "XRT_MODULE_UNICODE", "XRT_MODULE_CODEC_HEX")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6EncodingGuessBytesSpanV1(", "xl6UnicodeInvalidBytesSpanV1(", "offset == -1")
        ForbiddenGeneratedC = @("xrtValue", "xl6EncodingGuessBytesV1(", "xl6UnicodeInvalidBytesV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "unicode_validator_private"
        Source = "test\cases\stdlib_unicode_validator_private_trim.xl"
        Required = @("XRT_MODULE_UNICODE", "XRT_MODULE_THREAD")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6UnicodeValidatorCreateV1(", "xl6UnicodeValidatorFeedSpanV1(", "xl6UnicodeValidatorResetV1(", "xl6UnicodeValidatorDestroyV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6UnicodeValidatorFeedV1(", "xl6UnicodeValidatorHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "unicode_validator_module"
        Source = "test\cases\stdlib_utf8_validator_module_trim.xl"
        Required = @("XRT_MODULE_UNICODE", "XRT_MODULE_THREAD")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6UnicodeValidatorCreateV1(", "xl6UnicodeValidatorFeedSpanV1(", "xl6UnicodeValidatorResetV1(", "xl6UnicodeValidatorDestroyV1(", "xlir_module_fini")
        ForbiddenGeneratedC = @("xrtValue", "xl6UnicodeValidatorFeedV1(", "xl6UnicodeValidatorHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "codec_decode_private"
        Source = "test\cases\stdlib_codec_decode_private_trim.xl"
        Required = @("XRT_MODULE_CODEC_HEX", "XRT_MODULE_CODEC_BASE64", "XRT_MODULE_CODEC_PERCENT", "XRT_MODULE_CHARSET")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6CodecHexDecodeRaw(", "xl6CodecBase64DecodeRaw(", "xl6CodecPercentDecodeRaw(", "xl6EncodingDecodeSpanV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6CodecHexDecodeV1(", "xl6CodecBase64DecodeV1(", "xl6CodecPercentDecodeV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "unicode_repair_text"
        Source = "test\cases\stdlib_unicode_repair_trim.xl"
        Required = @("XRT_MODULE_CHARSET")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "unicode repair`n"
    },
    @{
        Name = "text_piece_count"
        Source = "test\cases\stdlib_text_piece_count_trim.xl"
        Required = @("XRT_MODULE_STRING_SPLIT", "XRT_MODULE_UNICODE_TEXT")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "3`n2`n3`n"
    },
    @{
        Name = "json_valid"
        Source = "test\cases\stdlib_json_valid_trim.xl"
        Required = @("XRT_MODULE_JSON_SCAN")
        Forbidden = @("XRT_MODULE_JSON_READ", "XRT_MODULE_VALUE_GRAPH", "XRT_MODULE_VALUE_CONTAINER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "true false`n"
    },
    @{
        Name = "jsonl_valid"
        Source = "test\cases\stdlib_jsonl_valid_trim.xl"
        Required = @("XRT_MODULE_JSONL_SCAN")
        Forbidden = @("XRT_MODULE_JSONL_READ", "XRT_MODULE_JSON_READ", "XRT_MODULE_VALUE_GRAPH", "XRT_MODULE_VALUE_CONTAINER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "true false`n"
    },
    @{
        Name = "xlon_valid_default"
        Source = "test\cases\stdlib_xlon_valid_default.xl"
        Required = @("XRT_MODULE_XLON_SCAN")
        Forbidden = @("XRT_MODULE_XLON_READ", "XRT_MODULE_VALUE_GRAPH", "XRT_MODULE_VALUE_CONTAINER", "XRT_MODULE_XLON_WRITE", "XRT_MODULE_XLON_FILE", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "true false`n"
    },
    @{
        Name = "print_time"
        Source = "test\cases\stdlib_print_time_trim.xl"
        Required = @("XRT_MODULE_CONSOLE", "XRT_MODULE_TIME_TEXT")
        Forbidden = @("XRT_MODULE_VALUE_GRAPH", "XRT_MODULE_VALUE_CONTAINER", "XRT_MODULE_XLON_WRITE", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = 'time("2026-06-18T12:30:59Z") time("2024-02-29T15:58:57.12Z")' + "`n"
    },
    @{
        Name = "fs_scalar"
        Source = "test\cases\stdlib_fs_scalar_trim.xl"
        Required = @("XRT_MODULE_FILE", "XRT_MODULE_DIR", "XRT_MODULE_PATH")
        Forbidden = @("XRT_MODULE_VALUE_GRAPH", "XRUNTIME_MODULE_RUNTIME_VALUE_CALLABLE", "XRUNTIME_MODULE_TYPED_ARRAY")
        ExpectedOutput = "stdlib_fs_scalar_trim.xl`n"
    },
    @{
        Name = "io_read_file_span"
        Source = "test\cases\stdlib_io_read_file_span_trim.xl"
        Required = @("XRT_MODULE_IO_FILE", "XRT_MODULE_IO_BUFFER", "XRT_MODULE_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6IoReadFileSpan(", "xl6_io_read_file_impl.h", "xl6ErrorCreateV1(""RangeError""", "xl6COwnedDropValueV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_io_read_file(")
        ExpectedOutput = ""
    },
    @{
        Name = "io_file_byte_spans"
        Source = "test\cases\stdlib_io_file_byte_spans_trim.xl"
        Required = @("XRT_MODULE_FILE_WHOLE", "XRT_MODULE_IO_FILE", "XRT_MODULE_CODEC_HEX")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_xrt_io_write_text_file((xstrview)", "xlir_fs_whole_read_span(", "xl6ErrorCreateV1(""IOError""")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_io_write_file(")
        ExpectedOutput = ""
    },
    @{
        Name = "io_write_text"
        Source = "test\cases\stdlib_io_write_text_trim.xl"
        Required = @("XRT_MODULE_FILE", "XRT_MODULE_IO_FILE")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "wrote text without boxed bytes`n"
    },
    @{
        Name = "io_stream"
        Source = "test\cases\stdlib_io_stream_trim.xl"
        Required = @("XRT_MODULE_IO_FILE")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRT_MODULE_IO_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "transferred stream data`n"
    },
    @{
        Name = "io_module_file_stream"
        Source = "test\cases\stdlib_io_module_file_stream_trim.xl"
        Required = @("XRT_MODULE_FILE", "XRT_MODULE_IO_FILE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_xrt_io_reader_open(", "xl6_xrt_io_writer_open(", "xl6_xrt_io_reader_destroy(", "xl6_xrt_io_writer_destroy(", "xlir_module_fini")
        ForbiddenGeneratedC = @("xrtValue", "xl6IoReaderHandlePolicyV1Get(", "xl6IoWriterHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "io_memory_reader"
        Source = "test\cases\stdlib_io_memory_reader_trim.xl"
        Required = @("XRT_MODULE_IO_BUFFER", "XRT_MODULE_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_io_reader_snapshot.h", "xl6IoReaderSnapshot(", "xl6IoReadFileSpan(", "xl6_xrt_io_reader_destroy(")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_io_reader_bytes(", "xl6IoReaderHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "io_inline_streams"
        Source = "test\cases\stdlib_io_inline_streams_trim.xl"
        Required = @("XRT_MODULE_IO_FILE", "XRT_MODULE_IO_BUFFER", "XRT_MODULE_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_xrt_io_reader_open(", "xl6_xrt_io_writer_open(", "xl6IoReaderSnapshot(", "xl6_xrt_io_reader_destroy(xlir_released)", "xl6_xrt_io_writer_destroy(xlir_released)")
        ForbiddenGeneratedC = @("xrtValue", "xl6IoReaderHandlePolicyV1Get(", "xl6IoWriterHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "io_writer_byte_spans"
        Source = "test\cases\stdlib_io_writer_byte_spans_trim.xl"
        Required = @("XRT_MODULE_IO_FILE", "XRT_MODULE_IO_BUFFER", "XRT_MODULE_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_xrt_io_writer_text(", "xl6_xrt_io_writer_all_text(", "(xstrview){(const char*)", "xl6IoReadFileSpan(")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_io_writer_bytes(", "xl6_xrt_io_writer_all_bytes(", "xl6IoWriterHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "io_standard_streams"
        Source = "test\cases\stdlib_io_standard_streams_trim.xl"
        Required = @("XRT_MODULE_IO", "XRT_MODULE_IO_STANDARD")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_xrt_io_reader_stdin(", "xl6_xrt_io_writer_standard(", "xl6_xrt_io_reader_destroy(", "xl6_xrt_io_writer_destroy(")
        ForbiddenGeneratedC = @("xrtValue", "xl6IoReaderHandlePolicyV1Get(", "xl6IoWriterHandlePolicyV1Get(")
        ExpectedOutput = "standard-output"
    },
    @{
        Name = "io_buffer_reader"
        Source = "test\cases\stdlib_io_buffer_reader_trim.xl"
        Required = @("XRT_MODULE_IO_BUFFER", "XRT_MODULE_BUFFER", "XRT_MODULE_IO_FILE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6BufferHandleV1(", "xl6IoReaderSnapshot(xrtBufferView(", "xl6IoReadFileSpan(", "xl6BufferFromBytesSpanV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_io_reader_buffer(", "xl6IoReaderHandlePolicyV1Get(", "xl6BufferHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "io_buffer_writer"
        Source = "test\cases\stdlib_io_buffer_writer_trim.xl"
        Required = @("XRT_MODULE_IO_BUFFER", "XRT_MODULE_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_io_writer_buffer_impl.h", "xl6IoBufferWriter(", "xl6IoBufferWriterSnapshot(", "xl6_xrt_io_writer_destroy(")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_io_writer_buffer(", "xl6_xrt_io_writer_to_bytes(", "xl6IoWriterHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "io_buffer_transfer"
        Source = "test\cases\stdlib_io_buffer_transfer_trim.xl"
        Required = @("XRT_MODULE_IO_BUFFER", "XRT_MODULE_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6BufferHandleV1(", "xl6_xrt_io_reader_into(", "xl6_xrt_io_writer_write_buffer(", "xl6_xrt_io_writer_all_buffer(", "xl6IoBufferWriterSnapshot(")
        ForbiddenGeneratedC = @("xrtValue", "xl6BufferHandlePolicyV1Get(", "xl6IoReaderHandlePolicyV1Get(", "xl6IoWriterHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "xid_local_flow"
        Source = "test\cases\stdlib_xid_local_flow_trim.xl"
        Required = @("XRT_MODULE_XID")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_xid_optional", ".Has = xrtXidParse(", ".Has = true, .Value = v", "(xlir_xid_optional){0}", "if (v", "xrtXidIsZero(&v")
        ForbiddenGeneratedC = @("xrtValue", "xlir_xid_box(", "xlir_xid_read(")
        ExpectedOutput = ""
    },
    @{
        Name = "xid_optional_compare"
        Source = "test\cases\stdlib_xid_optional_compare_trim.xl"
        Required = @("XRT_MODULE_XID")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_xid_optional", ".Has = xrtXidParse(", ".Has == v", ".Has || xrtXidEqual(&v", ".Value, &v", ".Value)));", ".Has;")
        ForbiddenGeneratedC = @("xrtValue", "xlir_xvalue_equal(", "xlir_xid_box(")
        ExpectedOutput = ""
    },
    @{
        Name = "xid_optional_construct"
        Source = "test\cases\stdlib_xid_optional_construct_trim.xl"
        Required = @("XRT_MODULE_XID")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_xid_optional", "{.Has = true, .Value = v", "(xlir_xid_optional){0}", " = !v", ".Value;", "xrtXidIsZero(&v")
        ForbiddenGeneratedC = @("xrtValue", "xlir_xid_box(", "xlir_xid_read(")
        ExpectedOutput = ""
    },
    @{
        Name = "xid_checked_cast"
        Source = "test\cases\stdlib_xid_checked_cast_trim.xl"
        Required = @("XRT_MODULE_XID")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_xid_optional", ".Has = xrtXidParse(", " = !v", ".Value;", "xrtXidIsZero(&v", "xrtXidCompare(&v", '"TypeError"')
        ForbiddenGeneratedC = @("xrtValue", "xlir_xid_box(")
        ExpectedOutput = ""
    },
    @{
        Name = "xid_coalesce"
        Source = "test\cases\stdlib_xid_coalesce_trim.xl"
        Required = @("XRT_MODULE_XID")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_xid_optional", ".Has = xrtXidParse(", " = !v", ".Value;", "xrtXidParse(v", "xrtXidIsZero(&v", "xrtMalloc(XID_BINARY_SIZE)")
        ForbiddenGeneratedC = @("xrtValue", "xlir_xid_box(")
        ExpectedOutput = ""
    },
    @{
        Name = "xid_optional"
        Source = "test\cases\stdlib_xid_optional_trim.xl"
        Required = @("XRT_MODULE_XID")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("typedef struct xlir_xid_optional", ".Has = xrtXidParse(", "xl6ErrorKindNameV1(error)", "xrtXidIsZero(&v", "xrtXidEqual(&v", "xrtXidCompare(&v")
        ForbiddenGeneratedC = @("xrtValue", "xlir_xid_box(", "xl6ErrorKindCopyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "xid_local"
        Source = "test\cases\stdlib_xid_local_trim.xl"
        Required = @("XRT_MODULE_XID")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xrtXidParse(v", "xrtXidMake(&v", "xrtXidEqual(&v", "!xrtXidEqual(&v", "xrtXidTime(&v", "xrtXidWrite(&v", "xrtXidCompare(&v", "xrtMalloc(XID_BINARY_SIZE)")
        ForbiddenGeneratedC = @("xrtValue", "xlir_xid_box(", "xlir_xid_read(")
        ExpectedOutput = ""
    },
    @{
        Name = "siphasher_local"
        Source = "test\cases\stdlib_siphasher_local_trim.xl"
        Required = @("XRT_MODULE_HASH_KEYED")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_HASH32", "XRT_MODULE_HASH64")
        RequiredGeneratedC = @("xrtSipHashInit(&hasher->state", "xrtSipHashUpdate(&hasher->state", "xrtSipHashFinal(&hasher->state", "xlir_siphasher64_drop(", "memcpy(v")
        ForbiddenGeneratedC = @("xrtValue", "xl6SipHasher64HandlePolicyV1Get(", "xl6_xrt_siphasher64_create(")
        ExpectedOutput = ""
    },
    @{
        Name = "crc32_span_private"
        Source = "test\cases\stdlib_crc32_span_trim.xl"
        Required = @("XRT_MODULE_CRC32", "XRT_MODULE_CODEC_HEX")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @(" = xl6Crc32BytesSpanV1(0,", " = xl6Crc32BytesSpanV1((uint64_t)v")
        ForbiddenGeneratedC = @("xrtValue", "xl6Crc32BytesV1(", "xl6COwnedCopyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "crc32_buffer_private"
        Source = "test\cases\stdlib_crc32.xl"
        Required = @("XRT_MODULE_CRC32", "XRT_MODULE_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @(" = xl6Crc32BufferV1(0,", " = xl6Crc32BufferV1((uint64_t)v", " = xl6Crc32BytesSpanV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6Crc32BytesV1(", "xl6BufferHandleV1(", "xl6BufferHandlePolicyV1Get(")
        ExpectedOutput = "CRC32 exact bytes, prefixes, incremental state and checked errors ok`n"
    },
    @{
        Name = "hash_span_private"
        Source = "test\cases\stdlib_hash_span_trim.xl"
        Required = @("XRT_MODULE_HASH32", "XRT_MODULE_HASH64", "XRT_MODULE_HASH_KEYED")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xrtSipHash(data.Data", "xl6SipHashKey16(key.Data)", "xrtHash64(data.Data", "xrtHash32Seed(data.Data")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_siphash64_bytes(", "xl6_xrt_hash32_bytes(", "xl6BufferHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "net_address_flow"
        Source = "test\cases\stdlib_net_address_flow_trim.xl"
        Required = @("XRT_MODULE_NET")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_NET_DNS", "XRT_MODULE_NET_SOCKET", "XRT_MODULE_NET_INTERFACE", "XRT_MODULE_NET_ENGINE")
        RequiredGeneratedC = @("xnetaddr v", "xl6NetAddressParseRaw(v", "xl6NetAddressEndpointRaw(v", "xrtNetAddrSameIP(&v", ".Scope", ".Port", "if (v")
        ForbiddenGeneratedC = @("xrtValue", "xl6NetAddressParseV1(", "xl6NetAddressDestroyV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "net_address_private"
        Source = "test\cases\stdlib_net_address_private_trim.xl"
        Required = @("XRT_MODULE_NET")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRT_MODULE_NET_DNS", "XRT_MODULE_NET_SOCKET", "XRT_MODULE_NET_INTERFACE", "XRT_MODULE_NET_ENGINE")
        RequiredGeneratedC = @("xl6_net_address_raw.h", "xl6NetAddressParseRaw(", "xl6NetAddressEndpointRaw(", "xl6NetAddressWithPortRaw(", "xl6NetAddressWithScopeRaw(", "xrtNetAddrUnmap(", "memcpy(data, ")
        ForbiddenGeneratedC = @("xrtValue", "xl6NetAddressHandlePolicyV1Get(", "xl6NetAddressParseV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "net_interfaces_private"
        Source = "test\cases\stdlib_net_interfaces_private_trim.xl"
        Required = @("XRT_MODULE_NET_INTERFACE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_NET_DNS", "XRT_MODULE_NET_SOCKET", "XRT_MODULE_NET_ENGINE")
        RequiredGeneratedC = @(" = xl6NetInterfacesCreateV1(", " = xl6NetInterfacesGetV1(v", " = xl6NetInterfacesItemV1(v", " = xl6NetInterfaceAddressV1(v", "xl6NetInterfacesDestroyV1(xlir_released)", "xl6NetInterfaceDestroyV1(xlir_released)", "xl6NetInterfaceAddressDestroyV1(xlir_released)")
        ForbiddenGeneratedC = @("xrtValue", "xl6NetInterfacesHandlePolicyV1Get(", "xl6NetInterfaceAddressValueV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "file_read_span_private"
        Source = "test\cases\stdlib_file_handle_read_span_trim.xl"
        Required = @("XRT_MODULE_FILE", "XRT_MODULE_FILE_ROOT")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_FILE_MAP", "XRT_MODULE_FILE_LOCK")
        RequiredGeneratedC = @("xlir_fs_file_read_span(v", "xrtReadAtFull(file", "xrtReadFull(file", "xl6_xrt_fs_root_open_file(v")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_fs_file_read(", "xl6FsFileHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "nullable_string_equality"
        Source = "test\cases\stdlib_nullable_string_equality_trim.xl"
        Required = @("XRT_MODULE_STRING")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_RUNTIME_TYPE_STRING", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @(" = xlir_nullable_string_equal(v", "return xrtStrEqual(left, right)")
        ForbiddenGeneratedC = @("xrtValue", "xl6NullableStringEqualV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "directory_optional_bytes"
        Source = "test\cases\stdlib_directory_optional_bytes_trim.xl"
        Required = @("XRT_MODULE_DIR", "XRT_MODULE_FILE_ROOT")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_VFS")
        RequiredGeneratedC = @(" = xl6_xrt_fs_info_directory(v", "xlir_fs_info_name_span(v", "xl6_xrt_fs_info_destroy(xlir_released)")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_fs_info_name_bytes(", "xl6FsInfoHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "directory_safe_getters"
        Source = "test\cases\stdlib_directory_safe_getters_trim.xl"
        Required = @("XRT_MODULE_DIR", "XRT_MODULE_FILE_ROOT")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_VFS")
        RequiredGeneratedC = @(" = xl6_xrt_fs_info_directory(v", " = xl6_xrt_fs_info_name(v", " = xl6_xrt_fs_info_size(v", " = xl6_xrt_fs_info_utf8(v", "xl6_xrt_fs_info_destroy(xlir_released)")
        ForbiddenGeneratedC = @("xrtValue", "xl6FsInfoHandlePolicyV1Get(", "xl6FsDirHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "directory_loop"
        Source = "test\cases\stdlib_directory_loop_trim.xl"
        Required = @("XRT_MODULE_DIR", "XRT_MODULE_FILE_ROOT")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_VFS")
        RequiredGeneratedC = @(" = xl6_xrt_fs_dir_open(v", " = xl6_xrt_fs_root_open_dir(v", " = xl6_xrt_fs_dir_advance(v", " = xl6_xrt_fs_info_directory(v", "xlir_fs_info_name_span(v", "xl6_xrt_fs_dir_destroy(xlir_released)", "xl6_xrt_fs_info_destroy(xlir_released)")
        ForbiddenGeneratedC = @("xrtValue", "xl6FsDirHandlePolicyV1Get(", "xl6FsInfoHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "directory_private"
        Source = "test\cases\stdlib_directory_private_trim.xl"
        Required = @("XRT_MODULE_DIR", "XRT_MODULE_FILE_ROOT")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_VFS")
        RequiredGeneratedC = @(" = xl6_xrt_fs_dir_open(v", " = xl6_xrt_fs_root_open_dir(v", " = xl6_xrt_fs_dir_advance(v", " = xl6_xrt_fs_info_directory(v", "xlir_fs_info_name_span(v", "xl6_xrt_fs_dir_destroy(xlir_released)")
        ForbiddenGeneratedC = @("xrtValue", "xl6FsDirHandlePolicyV1Get(", "xl6FsInfoHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "file_stat_private"
        Source = "test\cases\stdlib_file_stat_private_trim.xl"
        Required = @("XRT_MODULE_FILE", "XRT_MODULE_FILE_ROOT")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_FILE_MAP", "XRT_MODULE_FILE_LOCK")
        RequiredGeneratedC = @(" = xl6_xrt_fs_info_path(v", " = xl6_xrt_fs_root_stat(v", " = xl6_xrt_fs_info_file(v", "xlir_fs_info_name_span(v", "xl6_xrt_fs_info_destroy(xlir_released)")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_fs_info_name_bytes(", "xl6FsInfoHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "file_write_span_private"
        Source = "test\cases\stdlib_file_handle_write_span_trim.xl"
        Required = @("XRT_MODULE_FILE", "XRT_MODULE_FILE_ROOT")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_FILE_MAP", "XRT_MODULE_FILE_LOCK")
        RequiredGeneratedC = @("xlir_fs_file_write_span(v", "xlir_fs_file_read_span(v", "xrtWriteAtFull(file", "xrtWriteFull(file", "xl6_xrt_fs_root_open_file(v")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_fs_file_write(", "xl6_xrt_fs_file_read(")
        ExpectedOutput = ""
    },
    @{
        Name = "file_handle_private"
        Source = "test\cases\stdlib_file_handle_private_trim.xl"
        Required = @("XRT_MODULE_FILE_ROOT", "XRT_MODULE_FILE_TEXT", "XRT_MODULE_FILE_TEMP")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_FILE_MAP", "XRT_MODULE_FILE_LOCK")
        RequiredGeneratedC = @(" = xl6_xrt_fs_file_open(v", " = xl6_xrt_fs_root_open_file(v", " = xl6_xrt_fs_file_read_text(v", "xl6_xrt_fs_file_destroy(xlir_released)")
        ForbiddenGeneratedC = @("xrtValue", "xl6FsFileHandlePolicyV1Get(", "xlir_xvalue_object_get_literal_native_handle(")
        ExpectedOutput = ""
    },
    @{
        Name = "file_root_private"
        Source = "test\cases\stdlib_file_root_private_trim.xl"
        Required = @("XRT_MODULE_FILE_ROOT")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_FILE_MAP", "XRT_MODULE_FILE_LOCK")
        RequiredGeneratedC = @(" = xl6_xrt_fs_root_create(v", " = xl6_xrt_fs_root_open_root(v", " = xl6_xrt_fs_root_path(v", "xl6_xrt_fs_root_destroy(xlir_released)")
        ForbiddenGeneratedC = @("xrtValue", "xl6FsRootHandlePolicyV1Get(", "xlir_xvalue_object_get_literal_native_handle(")
        ExpectedOutput = ""
    },
    @{
        Name = "net_local_address_value"
        Source = "test\cases\stdlib_net_local_address_trim.xl"
        Required = @("XRT_MODULE_NET_INTERFACE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_NET_INTERFACE_TEXT", "XRT_MODULE_NET_DNS", "XRT_MODULE_NET_SOCKET", "XRT_MODULE_NET_ENGINE")
        RequiredGeneratedC = @("xl6NetLocalAddressRaw(v", "xnetaddr v", ".Family", ".Port")
        ForbiddenGeneratedC = @("xrtValue", "xl6NetLocalAddressV1(", "xl6NetAddressHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "net_local_text"
        Source = "test\cases\stdlib_net_local_text_trim.xl"
        Required = @("XRT_MODULE_NET_INTERFACE_TEXT")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_", "XRT_MODULE_NET_DNS", "XRT_MODULE_NET_SOCKET", "XRT_MODULE_NET_ENGINE")
        RequiredGeneratedC = @("xl6NetLocalIPV1(", "xl6NetLocalMACV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6NetLocalHardwareV1(")
        ExpectedOutput = ""
    },
    @{
        Name = "compress_deflate_only"
        Source = "test\cases\stdlib_compress_deflate_only.xl"
        Required = @("XRT_MODULE_DEFLATE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRT_MODULE_INFLATE")
        RequiredGeneratedC = @("xl6_compress_raw.h", "xl6DeflateTextRaw(")
        ForbiddenGeneratedC = @("xrtValue", "xl6DeflateTextV1(")
        ExpectedOutput = "deflate only passed`n"
    },
    @{
        Name = "compress_private"
        Source = "test\cases\stdlib_compress_private_trim.xl"
        Required = @("XRT_MODULE_DEFLATE", "XRT_MODULE_INFLATE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6DeflateTextRaw(", "xl6DeflateBytesRaw(", "xl6InflateBytesRaw(", "xl6DeflateBufferRaw(", "xl6InflateBufferRaw(")
        ForbiddenGeneratedC = @("xrtValue", "xl6DeflateTextV1(", "xl6InflateBytesV1(", "xl6BufferHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "path_iterator_private"
        Source = "test\cases\stdlib_path_iterator_private_trim.xl"
        Required = @("XRT_MODULE_PATH")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_xrt_fs_path_iter_create(", "xl6_xrt_fs_path_iter_advance(", "xl6_xrt_fs_path_iter_text(", "xl6_xrt_fs_path_iter_kind(", "xl6_xrt_fs_path_iter_destroy(xlir_released)")
        ForbiddenGeneratedC = @("xrtValue", "xl6FsPathIterHandlePolicyV1Get(", "xlir_xvalue_object_get_literal_native_handle(")
        ExpectedOutput = ""
    },
    @{
        Name = "path_parts_private"
        Source = "test\cases\stdlib_path_parts_private_trim.xl"
        Required = @("XRT_MODULE_PATH")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_xrt_fs_path_parts_create(", "xl6_xrt_fs_path_parts_text(", "xl6_xrt_fs_path_parts_number(", "xl6_xrt_fs_path_parts_destroy(xlir_released)")
        ForbiddenGeneratedC = @("xrtValue", "xl6FsPathPartsHandlePolicyV1Get(", "xlir_xvalue_object_get_literal_native_handle(")
        ExpectedOutput = ""
    },
    @{
        Name = "random_owned_counted_text"
        Source = "test\cases\stdlib_random_text_counted_trim.xl"
        Required = @("XRT_MODULE_RANDOM_TEXT", "XRT_MODULE_RANDOM_TEXT_DEFAULT", "XRT_MODULE_RANDOM_SECURE_TEXT")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_xrt_rng_string(", "xl6_xrt_random_string(", "xl6_xrt_secure_string(", "(xlir_string){text, (size_t)")
        ForbiddenGeneratedC = @("xrtValue", "xl6RandomStateHandlePolicyV1Get(", "xl6_xrt_take_cstr(", "xl6_xrt_string_byte_len(")
        ExpectedOutput = ""
    },
    @{
        Name = "random_bytes_private_span"
        Source = "test\cases\stdlib_random_bytes_span_trim.xl"
        Required = @("XRT_MODULE_RANDOM", "XRT_MODULE_RANDOM_DEFAULT", "XRT_MODULE_RANDOM_SECURE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_rng_bytes_span(", "xlir_random_bytes_span(", "xlir_secure_bytes_span(")
        ForbiddenGeneratedC = @("xrtValue", "xl6RandomStateHandlePolicyV1Get(", "xlir_random_bytes_take(")
        ExpectedOutput = ""
    },
    @{
        Name = "random_private_scalar"
        Source = "test\cases\stdlib_random_private_trim.xl"
        Required = @("XRT_MODULE_RANDOM", "XRT_MODULE_THREAD")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6RandomStateCreate(", "xl6RandomStateCreateDefault(", "xl6RandomStateDestroy(", "xl6_xrt_rng_u32(", "xl6_xrt_rng_seed(")
        ForbiddenGeneratedC = @("xrtValue", "xl6RandomStateHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "io_local_line_next"
        Source = "test\cases\stdlib_io_local_line_next_trim.xl"
        Required = @("XRT_MODULE_IO_LINE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_xrt_io_lines_advance(", "xl6_xrt_io_lines_ending(", "xl6IoLinesSnapshot(", "xl6_xrt_io_lines_destroy(")
        ForbiddenGeneratedC = @("xrtValue", "xl6IoLinesHandlePolicyV1Get(", "xl6_xrt_io_reader_handle(", "xl6_xrt_io_lines_bytes(")
        ExpectedOutput = ""
    },
    @{
        Name = "io_local_line_loop"
        Source = "test\cases\stdlib_io_local_line_loop_trim.xl"
        Required = @("XRT_MODULE_IO_LINE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_xrt_io_lines_create(", "xl6_xrt_io_lines_advance(", "xl6_xrt_io_lines_destroy(", "xl6IoLinesSnapshot(")
        ForbiddenGeneratedC = @("xrtValue", "xl6IoLinesHandlePolicyV1Get(", "xl6_xrt_io_reader_handle(", "xl6_xrt_io_lines_bytes(")
        ExpectedOutput = ""
    },
    @{
        Name = "io_local_lines"
        Source = "test\cases\stdlib_io_local_lines_trim.xl"
        Required = @("XRT_MODULE_IO_LINE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_xrt_io_lines_create(", "xl6_xrt_io_lines_advance(", "xl6_xrt_io_lines_destroy(", "xl6IoLinesSnapshot(")
        ForbiddenGeneratedC = @("xrtValue", "xl6IoLinesHandlePolicyV1Get(", "xl6_xrt_io_reader_handle(", "xl6_xrt_io_lines_bytes(")
        ExpectedOutput = ""
    },
    @{
        Name = "io_buffer_write"
        Source = "test\cases\stdlib_io_buffer_write_trim.xl"
        Required = @("XRT_MODULE_BUFFER", "XRT_MODULE_IO_FILE")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_xrt_io_write_buffer_file((xstrview)", "xl6BufferHandleV1(")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_io_write_file(", "xl6BufferHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "io_native_copy"
        Source = "test\cases\stdlib_io_native_copy_trim.xl"
        Required = @("XRT_MODULE_IO", "XRT_MODULE_IO_BUFFER")
        Forbidden = @("XRT_MODULE_VALUE", "XRUNTIME_MODULE_RUNTIME_VALUE", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xl6_xrt_io_copy(", "xl6_xrt_io_reader_destroy(", "xl6_xrt_io_writer_destroy(")
        ForbiddenGeneratedC = @("xrtValue", "xl6_xrt_io_reader_handle(", "xl6_xrt_io_writer_handle(", "xl6IoReaderHandlePolicyV1Get(", "xl6IoWriterHandlePolicyV1Get(")
        ExpectedOutput = ""
    },
    @{
        Name = "io_local_writer"
        Source = "test\cases\stdlib_io_local_writer_trim.xl"
        Required = @("XRT_MODULE_FILE", "XRT_MODULE_IO_FILE")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "wrote through local native writer`n"
    },
    @{
        Name = "io_local_reader"
        Source = "test\cases\stdlib_io_local_reader_trim.xl"
        Required = @("XRT_MODULE_FILE", "XRT_MODULE_IO_FILE")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "checked local native reader`n"
    },
    @{
        Name = "io_local_reader_span"
        Source = "test\cases\stdlib_io_reader_span_trim.xl"
        Required = @("XRT_MODULE_FILE", "XRT_MODULE_IO_FILE")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        RequiredGeneratedC = @("xlir_sequence_index(")
        ExpectedOutput = "checked reader byte span`n"
    },
    @{
        Name = "io_local_reader_named_span"
        Source = "test\cases\stdlib_io_reader_named_span_trim.xl"
        Required = @("XRT_MODULE_FILE", "XRT_MODULE_IO_FILE")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ExpectedOutput = "checked named reader byte spans`n"
    },
    @{
        Name = "io_local_reader_direct_loop"
        Source = "test\cases\stdlib_io_reader_direct_loop_trim.xl"
        Required = @("XRT_MODULE_FILE", "XRT_MODULE_IO_FILE")
        Forbidden = @("XRT_MODULE_VALUE", "XRT_MODULE_BUFFER", "XRUNTIME_MODULE_TYPED_")
        ForbiddenGeneratedC = @("xlir_sequence_index(")
        ExpectedOutput = "checked file read loop`n"
    },
    @{
        Name = "class_lifetime"
        Source = "test\cases\cgen_class_lifetime_trim.xl"
        Required = @("XRT_MODULE_VALUE_GRAPH")
        Forbidden = @()
        ExpectedOutput = "released`n"
    },
    @{
        Name = "typed_set"
        Source = "test\cases\cgen_nested_typed_literal_trim.xl"
        Required = @("XRT_MODULE_VALUE_GRAPH", "XRUNTIME_MODULE_TYPED_SET_VALUE")
        Forbidden = @()
    }
)

foreach ( $case in $cases ) {
    $exe = Join-Path $outputDir ("xrt_product_trim_{0}.exe" -f $case.Name)
    $stdout = Join-Path $outputDir ("xrt_product_trim_{0}.out.txt" -f $case.Name)
    $stderr = Join-Path $outputDir ("xrt_product_trim_{0}.err.txt" -f $case.Name)
    $runStdout = Join-Path $outputDir ("xrt_product_trim_{0}.run.out.txt" -f $case.Name)
    $runStderr = Join-Path $outputDir ("xrt_product_trim_{0}.run.err.txt" -f $case.Name)
    $tempDir = $null

    try {
        foreach ( $path in @($exe, $stdout, $stderr, $runStdout, $runStderr) ) {
            if ( Test-Path -LiteralPath $path -PathType Leaf ) {
                Remove-Item -LiteralPath $path -Force
            }
        }

        $process = Start-Process `
            -FilePath $xl `
            -ArgumentList @(
                "build",
                (Join-Path $Root $case.Source),
                "--save-temps",
                "-o",
                $exe
            ) `
            -WorkingDirectory $Root `
            -NoNewWindow `
            -PassThru `
            -Wait `
            -RedirectStandardOutput $stdout `
            -RedirectStandardError $stderr
        if ( $process.ExitCode -ne 0 ) {
            throw "xlang build failed for $($case.Name): $(Get-Content -LiteralPath $stderr -Raw)"
        }

        $buildLog = (Get-Content -LiteralPath $stdout -Raw) +
            (Get-Content -LiteralPath $stderr -Raw)
        $match = [regex]::Match($buildLog, "temporary files kept:\s*(.+)")
        if ( ! $match.Success ) {
            throw "xlang build did not report its retained temp directory: $($case.Name)"
        }
        $tempDir = [System.IO.Path]::GetFullPath($match.Groups[1].Value.Trim())
        if ( ! $tempDir.StartsWith($tempRoot + [System.IO.Path]::DirectorySeparatorChar, [System.StringComparison]::OrdinalIgnoreCase) ) {
            throw "xlang temp directory escaped the release temp root: $tempDir"
        }

        $implementationPath = Join-Path $tempDir "xl6_xrt_impl.c"
        if ( ! (Test-Path -LiteralPath $implementationPath -PathType Leaf) ) {
            throw "generated runtime product source is missing: $implementationPath"
        }
        $implementation = Get-Content -LiteralPath $implementationPath -Raw
        if ( $implementation -notmatch "(?m)^#define XRUNTIME_IMPLEMENTATION\r?$" -or
            $implementation -notmatch '(?m)^#include <__xl_runtime/xruntime[.]h>\r?$' ) {
            throw "generated program did not select the xruntime product: $($case.Name)"
        }
        if ( ([regex]::Matches($implementation, '(?m)^#define XRT_IMPLEMENTATION\r?$')).Count -ne 1 -or
            ([regex]::Matches($implementation, '(?m)^#include <__xl_runtime/xrt[.]h>\r?$')).Count -ne 1 ) {
            throw "generated program must compile its selected core exactly once: $($case.Name)"
        }
        foreach ( $required in $case.Required ) {
            if ( $implementation -notmatch [regex]::Escape($required) ) {
                throw "generated program is missing required module ${required}: $($case.Name)"
            }
        }
        if ( $case.Name -in @("integer_format", "float_format") -and
            $implementation -match '(?m)^#define XRT_MODULE_NUMBER_FORMAT\s*$' ) {
            throw "generated program retained the aggregate number formatter: $($case.Name)"
        }
        foreach ( $forbidden in $case.Forbidden ) {
            if ( $implementation -match [regex]::Escape($forbidden) ) {
                throw "generated program retained forbidden module family ${forbidden}: $($case.Name)"
            }
        }

        if ( $case.ContainsKey("RequiredGeneratedC") -or $case.ContainsKey("ForbiddenGeneratedC") ) {
            $generatedC = Get-Content -LiteralPath (Join-Path $tempDir "module.c") -Raw
            foreach ( $required in $case.RequiredGeneratedC ) {
                if ( ! $generatedC.Contains($required) ) {
                    throw "generated C is missing $($required): $($case.Name)"
                }
            }
            foreach ( $forbidden in $case.ForbiddenGeneratedC ) {
                if ( $generatedC.Contains($forbidden) ) {
                    throw "generated C retained $($forbidden): $($case.Name)"
                }
            }
        }

        $run = Start-Process `
            -FilePath $exe `
            -WorkingDirectory $Root `
            -NoNewWindow `
            -PassThru `
            -Wait `
            -RedirectStandardOutput $runStdout `
            -RedirectStandardError $runStderr
        if ( $run.ExitCode -ne 0 ) {
            throw "generated program failed for $($case.Name): $($run.ExitCode) $(Get-Content -LiteralPath $runStderr -Raw)"
        }
        if ( $case.ContainsKey("ExpectedOutput") -and
            [System.IO.File]::ReadAllText($runStdout).Replace("`r`n", "`n") -cne $case.ExpectedOutput ) {
            throw "generated program output differs for $($case.Name)"
        }
    } finally {
        if ( $null -ne $tempDir -and
            (Test-Path -LiteralPath $tempDir -PathType Container) -and
            $tempDir.StartsWith($tempRoot + [System.IO.Path]::DirectorySeparatorChar, [System.StringComparison]::OrdinalIgnoreCase) ) {
            Remove-Item -LiteralPath $tempDir -Recurse -Force
        }
        foreach ( $path in @($exe, $stdout, $stderr, $runStdout, $runStderr) ) {
            if ( Test-Path -LiteralPath $path -PathType Leaf ) {
                Remove-Item -LiteralPath $path -Force
            }
        }
    }
}

Write-Host "XRT/xruntime product trim contract ok: $($cases.Count) representative programs"
exit 0

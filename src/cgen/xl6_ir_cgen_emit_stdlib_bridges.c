/* Use the same prefix checks and stack wipe as the boxed digest adapters.
 * Allocate the private result after hashing so native failures still win. */
static void xl6IrCgenEmitDigestResult(XL6_Output* out)
{
    xl6OutputPuts(
        "  xrtSecureZero(digest,sizeof(digest));\n"
        "  if (!copy) return false;\n"
        "  *output = (XL6_COwnedV1){copy,sizeof(digest),NULL}; return true; }\n", out);
}

static void xl6IrCgenEmitLocalDigestRuntime(XL6_Output* out, uint32_t operations)
{
    xl6OutputPuts(
        "static bool xlir_digest_prefix(xbytesview* data, int64_t limit, bool text)\n"
        "{ if (limit < -1) { xrtSetErrorKind(XERR_RANGE); return false; }\n"
        "  if (data->Size && !data->Data) { xrtSetErrorKind(XERR_ARGUMENT); return false; }\n"
        "  if (limit >= 0 && (uint64_t)limit < data->Size) data->Size = (size_t)limit;\n"
        "  if (data->Size > INT64_MAX || (text && data->Size == SIZE_MAX)) { xrtSetErrorKind(XERR_RANGE); return false; }\n"
        "  if (text && !data->Data) data->Data = (const uint8*)\"\";\n"
        "  return true; }\n", out);
    for (size_t i = 0; i < XL6_IR_LOCAL_DIGEST_COUNT; ++i) {
        const XL6_IrLocalDigest* digest = xl6IrLocalDigestGet(i);
        if (!(operations & digest->bit)) continue;
        xl6OutputPrintf(out,
            "static bool %s(%sxbytesview data, int64_t limit, bool text, XL6_COwnedV1* output)\n"
            "{ uint8 digest[%u]; void* copy = NULL;\n"
            "  if (!xlir_digest_prefix(&data,limit,text)) return false;\n"
            "  if (%s(%sdata.Data,data.Size,digest) && xrtGetError() == NULL) copy = xrtMemDup(digest,sizeof(digest));\n",
            digest->helper, digest->textSpan ? "xbytesview key, " : "", digest->size,
            digest->native, digest->textSpan ? "key.Data,key.Size," : "");
        xl6IrCgenEmitDigestResult(out);
    }
}

/* Small public-XRT-backed standard-library adapters.  Every family is enabled
 * only by an explicit, verified XLIR runtime bridge; this file never scans C
 * names or source declarations. */
static void xl6IrCgenEmitSipHashKeyDecode(XL6_Output* out, const char* bytes)
{
    /* Keep the decode in both callers' bodies so TinyCC does not add a call
     * on the existing boxed path. Neither input requires aligned storage. */
    xl6OutputPrintf(out,
        "  for (i = 0u; i < 8u; ++i) { low |= (uint64_t)%s[i] << (i * 8u); high |= (uint64_t)%s[i + 8u] << (i * 8u); }\n",
        bytes, bytes);
}

static int xl6IrCgenEmitStdlibBridgeRuntime(
    XL6_Output* out, const XL6_IrModule* module,
    const XL6_IrCgenNeeds* needs, XL6_DiagList* diags)
{
    if ( out == NULL || module == NULL || needs == NULL ) return 0;
    if ( needs->xidBridgeOperations != 0 &&
         !xl6IrCgenEmitXidRuntime(out, module, needs, diags) ) return 0;
    if (needs->randomBridgeOperations || needs->randomByteSpans)
        xl6IrCgenEmitRandomRuntime(out, needs->randomBridgeOperations, needs->randomByteSpans);
    if (needs->needsLocalNetAddress)
        xl6OutputPuts("#include <__xl_runtime/xl6_net_address_raw.h>\n", out);
    if (needs->needsLocalNetAddressListAt)
        xl6OutputPuts("#include <__xl_runtime/xl6_net_address_list_raw.h>\n", out);
    if (needs->needsLocalPathIterator)
        xl6OutputPuts("extern void xl6_xrt_fs_path_iter_destroy(void*);\n", out);
    if (needs->needsLocalPathParts)
        xl6OutputPuts("extern void xl6_xrt_fs_path_parts_destroy(void*);\n", out);
    if (needs->needsLocalDateTime)
        xl6OutputPuts("#include <__xl_runtime/xl6_time_datetime_raw.h>\n", out);
    if (needs->needsLocalRegex)
        xl6OutputPuts("extern void xl6RegexDestroyV1(void*);\n", out);
    if (needs->needsLocalPattern)
        xl6OutputPuts("extern void xl6PatternDestroyV1(void*);\n", out);
    if (needs->needsLocalPatternOptions)
        xl6OutputPuts("extern void xl6PatternOptionsDestroyV1(void*);\n", out);
    if (needs->needsLocalBuffer)
        xl6OutputPuts("extern void xl6BufferDestroyV1(void*);\n", out);
    if (needs->needsLocalUtf8Validator)
        xl6OutputPuts("extern void xl6UnicodeValidatorDestroyV1(void*);\n", out);
    if (needs->needsLocalReader)
        xl6OutputPuts("extern void xl6_xrt_io_reader_destroy(void*);\n", out);
    if (needs->needsLocalLines)
        xl6OutputPuts("extern void xl6_xrt_io_lines_destroy(void*);\n", out);
    if (needs->needsLocalLinesSnapshot)
        xl6OutputPuts("#include <__xl_runtime/xl6_io_line_snapshot.h>\n", out);
    if (needs->needsLocalReaderSnapshot)
        xl6OutputPuts("#include <__xl_runtime/xl6_io_reader_snapshot.h>\n", out);
    if (needs->needsLocalWriter)
        xl6OutputPuts("extern void xl6_xrt_io_writer_destroy(void*);\n", out);
    if (needs->needsLocalBufferWriter)
        xl6OutputPuts("#define XL6_IO_WRITER_BUFFER_AS_SPAN\n"
            "#include <__xl_runtime/xl6_io_writer_buffer_impl.h>\n"
            "#undef XL6_IO_WRITER_BUFFER_AS_SPAN\n", out);
    if (needs->localDigestSnapshots)
        xl6OutputPuts("#include <__xl_runtime/xl6_crypto_digest_stream_raw.h>\n", out);
    if (needs->localDigestStreams) for (size_t i = 0; i < XL6_IR_LOCAL_DIGEST_COUNT; ++i) {
        const XL6_IrLocalDigest* digest = xl6IrLocalDigestGet(i);
        if (needs->localDigestStreams & digest->bit)
            xl6OutputPrintf(out, "extern void %s(void*);\n", digest->destroy);
        if (!(needs->localDigestSnapshots & digest->bit)) continue;
        xl6OutputPrintf(out,
            "static bool %s(void* raw, XL6_COwnedV1* output)\n"
            "{ const %s* self = xl6DigestStreamChecked(raw);\n"
            "  uint8 digest[%u]; void* copy = NULL;\n"
            "  if (!self) return false;\n"
            "  if (%sFinal(&self->state,digest) && xrtGetError() == NULL) copy = xrtMemDup(digest,sizeof(digest));\n",
            digest->streamSnapshot, digest->streamState, digest->size, digest->native);
        xl6IrCgenEmitDigestResult(out);
    }
    if (needs->localDigestOperations)
        xl6IrCgenEmitLocalDigestRuntime(out, needs->localDigestOperations);
    if (needs->localBinaryOutputOperations & XL6_IR_LOCAL_CODEC_OUTPUT_MASK)
        xl6OutputPuts("#include <__xl_runtime/xl6_codec_decode.h>\n", out);
    if (needs->localBinaryOutputOperations & XL6_IR_LOCAL_ENCODING_OUTPUT_MASK)
        xl6OutputPuts("#include <__xl_runtime/xl6_encoding_raw.h>\n", out);
    if (needs->localBinaryOutputOperations & XL6_IR_LOCAL_TEXT_OUTPUT_MASK)
        xl6OutputPuts("#include <__xl_runtime/xl6_text_bytes_raw.h>\n", out);
    if (needs->localBinaryOutputOperations & XL6_IR_LOCAL_COMPRESS_OUTPUT_MASK)
        xl6OutputPuts("#include <__xl_runtime/xl6_compress_raw.h>\n", out);
    if (needs->localBinaryOutputOperations & XL6_IR_LOCAL_CHACHA20_OUTPUT_MASK)
        xl6OutputPuts("#include <__xl_runtime/xl6_buffer_view.h>\n"
                      "#include <__xl_runtime/xl6_text_raw.h>\n"
                      "#include <__xl_runtime/xl6_crypto_chacha20_raw.h>\n", out);
    if (needs->localBinaryOutputOperations & ~XL6_IR_LOCAL_CHACHA20_OUTPUT_MASK)
        xl6OutputPuts(
            "static void xlir_binary_output_failed(bytes data, size_t length, bool requireAllocation)\n"
            "{\n"
            "    if (!data) { if (requireAllocation && !xrtGetError()) xrtSetErrorKind(XERR_MEMORY); return; }\n"
            "    if (length > INT64_MAX) { xrtFree(data); xrtSetErrorKind(XERR_RANGE); return; }\n"
            "    xerror* error = xrtTakeError();\n"
            "    xrtFree(data); xrtClearError(); xrtSetErrorTake(error);\n"
            "}\n", out);
    if (needs->needsPathJoinTextRuntime)
        xl6IrCgenEmitPathJoinViews(out);
    if (needs->needsTextJoinPieces)
        xl6OutputPuts("#include <__xl_runtime/xl6_text_join_pieces.h>\n", out);
    else if (needs->needsTextCharViews)
        xl6OutputPuts("#include <__xl_runtime/xl6_text_pieces.h>\n", out);
    if (needs->needsTextJoinViews)
        xl6OutputPuts("#include <__xl_runtime/xl6_text_join_views.h>\n", out);
    if (needs->needsLocalRegexSearch)
        xl6OutputPuts("#include <__xl_runtime/xl6_regex_search.h>\n", out);
    if (needs->needsLocalIoReadFileSpan)
        xl6OutputPuts("#define XL6_IO_READ_FILE_AS_SPAN\n"
            "#include <__xl_runtime/xl6_io_read_file_impl.h>\n"
            "#undef XL6_IO_READ_FILE_AS_SPAN\n", out);
    if (needs->needsLocalFileReadSpan || needs->needsLocalFileWriteSpan ||
        needs->needsLocalFileHandleReadSpan || needs->needsLocalFileHandleWriteSpan || needs->needsLocalFsInfoNameSpan ||
        needs->needsLocalDirListCount || needs->needsLocalDirGlobCount ||
        needs->needsLocalDirRootsCount || needs->needsLocalDirRecordsCount || needs->needsLocalDirMatchingRecordsCount ||
        needs->fsBridgeOperations0 != 0 ||
        needs->fsBridgeOperations1 != 0 || needs->fsBridgeOperations2 != 0 || needs->fsBridgeOperations3 != 0)
        xl6IrCgenEmitFsRuntime(out, needs);
    if ( needs->consoleBridgeOperations != 0 )
        xl6IrCgenEmitConsoleRuntime(out, needs->consoleBridgeOperations);
    if ( needs->textOutputBridgeOperations != 0 )
        xl6CgenEmitTextOutputRuntime(out, needs->textOutputBridgeOperations);
    if ( needs->dirBridgeOperations != 0 )
        xl6CgenEmitDirRuntime(out, needs->dirBridgeOperations);
    if ( needs->needsJsonVisitBridgeRuntime ||
         (needs->structuredOptionsBridgeOperations & XL6_CGEN_CONFIG_WRITE_TO_MASK) ||
         (needs->structuredOptionsBridgeOperations & XL6_CGEN_CONFIG_XLON_DECODE) ||
         (needs->xlonBridgeOperations & XL6_CGEN_XLON_VISIT) )
        xl6CgenEmitSerializationCallbackRuntime(out,
            needs->needsJsonVisitBridgeRuntime ||
            (needs->xlonBridgeOperations & XL6_CGEN_XLON_VISIT) ||
            (needs->structuredOptionsBridgeOperations & XL6_CGEN_CONFIG_WRITE_TO_MASK) ||
            (needs->structuredOptionsBridgeOperations &
                (XL6_CGEN_CONFIG_JSON_VISIT | XL6_CGEN_CONFIG_XLON_VISIT)));
    if ( needs->xlonBridgeOperations != 0 )
        xl6CgenEmitXlonRuntime(out, needs->xlonBridgeOperations);
    if ( needs->needsJsonVisitBridgeRuntime || needs->needsJsonWriterBridgeRuntime )
        xl6CgenEmitJsonStreamRuntime(out, needs->needsJsonVisitBridgeRuntime,
            needs->needsJsonWriterBridgeRuntime);
    if ( needs->jsonValueBridgeOperations != 0 )
        xl6CgenEmitJsonValueRuntime(out, needs->jsonValueBridgeOperations,
            xl6IrCgenNeedsXrtDeclarations(needs));
    if ( needs->structuredOptionsBridgeOperations != 0 )
        xl6CgenEmitStructuredOptionsRuntime(out, needs->structuredOptionsBridgeOperations);
    if ( needs->needsJsonlStringifyBridgeRuntime )
        xl6OutputPuts(
            "void* xl6_xrt_jsonl_stringify(xvalue* records)\n"
            "{ return records != NULL ? xrtJsonlStringify(records, NULL) : NULL; }\n\n", out);
    if ( needs->needsXlonlStringifyBridgeRuntime )
        xl6OutputPuts(
            "void* xl6_xrt_xlonl_stringify(xvalue* records)\n"
            "{ return records != NULL ? xrtXlonlStringify(records, NULL) : NULL; }\n\n", out);
    if ( needs->needsJsonlReadFileBridgeRuntime )
        xl6OutputPuts(
            "#include <__xl_runtime/xl6_serialization_read.h>\n"
            "xlir_result_xvalue xl6_xrt_jsonl_read_file(xlir_string path)\n"
            "{ xerror* prior = xrtTakeError(); const char* name = xlir_string_cstr(path);\n"
            "  xvalue* value = name != NULL ? xrtJsonlParseFile(name) : NULL;\n"
            "  bool ok = xl6SerializeReadFinishV1(value, prior);\n"
            "  return (xlir_result_xvalue){ ok, ok ? value : NULL }; }\n\n", out);
    if ( needs->needsJsonlWriteFileBridgeRuntime )
        xl6OutputPuts(
            "bool xl6_xrt_jsonl_write_file(xlir_string path, xvalue* records)\n"
            "{ const char* name = xlir_string_cstr(path); bool ok = name != NULL && records != NULL && xrtJsonlStringifyFile(name, records);\n"
            "  if (!ok) xrtClearError();\n  return ok; }\n\n", out);
    if ( needs->needsXlonlReadFileBridgeRuntime )
        xl6OutputPuts(
            "#include <__xl_runtime/xl6_serialization_read.h>\n"
            "xlir_result_xvalue xl6_xrt_xlonl_read_file(xlir_string path)\n"
            "{ xerror* prior = xrtTakeError(); const char* name = xlir_string_cstr(path);\n"
            "  xvalue* value = name != NULL ? xrtXlonlParseFile(name) : NULL;\n"
            "  bool ok = xl6SerializeReadFinishV1(value, prior);\n"
            "  return (xlir_result_xvalue){ ok, ok ? value : NULL }; }\n\n", out);
    if ( needs->needsXlonlWriteFileBridgeRuntime )
        xl6OutputPuts(
            "bool xl6_xrt_xlonl_write_file(xlir_string path, xvalue* records)\n"
            "{ const char* name = xlir_string_cstr(path); bool ok = name != NULL && records != NULL && xrtXlonlStringifyFile(name, records);\n"
            "  if (!ok) xrtClearError();\n  return ok; }\n\n", out);
    if ( needs->needsJsonlParseBridgeRuntime )
        xl6OutputPuts(
            "#include <__xl_runtime/xl6_serialization_read.h>\n"
            "xlir_result_xvalue xl6_xrt_jsonl_parse(xlir_string text)\n"
            "{ xerror* prior = xrtTakeError();\n"
            "  xvalue* value = text.Data != NULL ? xrtJsonlParse(text) : NULL;\n"
            "  bool ok = xl6SerializeReadFinishV1(value, prior);\n"
            "  return (xlir_result_xvalue){ ok, ok ? value : NULL }; }\n\n", out);
    if ( needs->needsJsonlValidBridgeRuntime || needs->needsXlonlValidBridgeRuntime )
        xl6OutputPuts(
            "static bool xl6_serialization_syntax_error(const xerror* failure)\n"
            "{ const xerror* cause; if (failure == NULL || xrtErrorKind(failure) != XERR_PROTOCOL) return false;\n"
            "  for (cause = xrtErrorCause(failure); cause != NULL; cause = xrtErrorCause(cause))\n"
            "    if (xrtErrorKind(cause) != XERR_PROTOCOL && xrtErrorKind(cause) != XERR_VALUE) return false;\n"
            "  return true; }\n\n", out);
    if ( needs->needsJsonlValidBridgeRuntime )
        xl6OutputPuts(
            "bool xl6_xrt_jsonl_valid(xlir_string text)\n"
            "{ xerror* prior; xerror* failure; bool valid;\n"
            "  if (text.Data == NULL) return false;\n"
            "  prior = xrtTakeError(); valid = xrtJsonlValid(text); failure = xrtTakeError();\n"
            "  if (valid || xl6_serialization_syntax_error(failure)) {\n"
            "    xrtErrorFree(failure); xrtSetErrorTake(prior); return valid;\n"
            "  }\n"
            "  xrtErrorFree(prior); xrtSetErrorTake(failure); return false; }\n\n", out);
    if ( needs->needsXlonlParseBridgeRuntime )
        xl6OutputPuts(
            "#include <__xl_runtime/xl6_serialization_read.h>\n"
            "xlir_result_xvalue xl6_xrt_xlonl_parse(xlir_string text)\n"
            "{ xerror* prior = xrtTakeError();\n"
            "  xvalue* value = text.Data != NULL ? xrtXlonlParse(text) : NULL;\n"
            "  bool ok = xl6SerializeReadFinishV1(value, prior);\n"
            "  return (xlir_result_xvalue){ ok, ok ? value : NULL }; }\n\n", out);
    if ( needs->needsXlonlValidBridgeRuntime )
        xl6OutputPuts(
            "bool xl6_xrt_xlonl_valid(xlir_string text)\n"
            "{ xerror* prior; xerror* failure; bool valid;\n"
            "  if (text.Data == NULL) return false;\n"
            "  prior = xrtTakeError(); valid = xrtXlonlValid(text); failure = xrtTakeError();\n"
            "  if (valid || xl6_serialization_syntax_error(failure)) {\n"
            "    xrtErrorFree(failure); xrtSetErrorTake(prior); return valid;\n"
            "  }\n"
            "  xrtErrorFree(prior); xrtSetErrorTake(failure); return false; }\n\n", out);
    if ( needs->needsLastErrorTextBridgeRuntime )
        xl6OutputPuts(
            "xlir_string xl6_xrt_last_error_text(void)\n"
            "{ return xl6ErrorMessageCopyV1(xrtGetError()); }\n\n",
            out);
    if ( needs->needsStringCharLenBridgeRuntime )
        xl6OutputPuts(
            "extern size_t xrtUtf8Count(xstrview);\n"
            "size_t xl6_xrt_string_char_len(xlir_string text)\n"
            "{ return xrtUtf8Count(text); }\n\n",
            out);
    if ( needs->localHashModules || needs->needsHashStringBridgeRuntime ||
         needs->needsHashBytesBridgeRuntime ||
         needs->needsHashRawBridgeRuntime ||
         needs->needsSipHashStringBridgeRuntime ||
         needs->needsSipHashBytesBridgeRuntime ||
         needs->needsSipHashRawBridgeRuntime ||
         needs->needsSipHasher64BridgeRuntime ||
         needs->needsSipHasher64RawBridgeRuntime )
        xl6OutputPuts(
            "/* A negative limit means the complete value; public wrappers reject values below -1. */\n"
            "static size_t xlir_hash_limit(size_t actual, int64_t limit)\n"
            "{ return limit >= 0 && (uint64_t)limit < (uint64_t)actual ? (size_t)limit : actual; }\n\n",
            out);
    if ( needs->needsHashStringBridgeRuntime ||
         needs->needsHashBytesBridgeRuntime ||
         needs->needsHashRawBridgeRuntime )
        xl6OutputPuts(
            "extern uint32_t xrtHash32(const void*, size_t);\n"
            "extern uint32_t xrtHash32Seed(const void*, size_t, uint32_t);\n"
            "extern uint64_t xrtHash64(const void*, size_t);\n"
            "extern uint64_t xrtHash64Seed(const void*, size_t, uint64_t);\n\n",
            out);
    if ( needs->needsHashStringBridgeRuntime )
        xl6OutputPuts(
            "unsigned int xl6_xrt_hash32_string(xlir_string data, int64_t limit)\n"
            "{ return (unsigned int)xrtHash32(data.Data, xlir_hash_limit(data.Size, limit)); }\n"
            "unsigned int xl6_xrt_hash32_string_seed(xlir_string data, unsigned int seed, int64_t limit)\n"
            "{ return (unsigned int)xrtHash32Seed(data.Data, xlir_hash_limit(data.Size, limit), (uint32_t)seed); }\n"
            "unsigned long long xl6_xrt_hash64_string(xlir_string data, int64_t limit)\n"
            "{ return (unsigned long long)xrtHash64(data.Data, xlir_hash_limit(data.Size, limit)); }\n"
            "unsigned long long xl6_xrt_hash64_string_seed(xlir_string data, unsigned long long seed, int64_t limit)\n"
            "{ return (unsigned long long)xrtHash64Seed(data.Data, xlir_hash_limit(data.Size, limit), (uint64_t)seed); }\n\n",
            out);
    if ( needs->needsLocalHashBoxedInput || needs->needsHashBytesBridgeRuntime ||
         needs->needsSipHashStringBridgeRuntime ||
         needs->needsSipHashBytesBridgeRuntime ||
         needs->needsSipHashRawBridgeRuntime ||
         needs->needsSipHasher64BridgeRuntime )
        xl6OutputPuts(
            "/* The statically typed bytes value owns this borrowed view for the entire call. */\n"
            "static xbytesview xlir_hash_bytes_view(const xvalue* value)\n"
            "{ xbytesview view = {0}; if (!xrtValueGetBytes(value, &view)) abort(); return view; }\n\n",
            out);
    if ( needs->needsHashBytesBridgeRuntime )
        xl6OutputPuts(
            "unsigned int xl6_xrt_hash32_bytes(xvalue* data, int64_t limit)\n"
            "{ xbytesview view = xlir_hash_bytes_view(data); return (unsigned int)xrtHash32(view.Data, xlir_hash_limit(view.Size, limit)); }\n"
            "unsigned int xl6_xrt_hash32_bytes_seed(xvalue* data, unsigned int seed, int64_t limit)\n"
            "{ xbytesview view = xlir_hash_bytes_view(data); return (unsigned int)xrtHash32Seed(view.Data, xlir_hash_limit(view.Size, limit), (uint32_t)seed); }\n"
            "unsigned long long xl6_xrt_hash64_bytes(xvalue* data, int64_t limit)\n"
            "{ xbytesview view = xlir_hash_bytes_view(data); return (unsigned long long)xrtHash64(view.Data, xlir_hash_limit(view.Size, limit)); }\n"
            "unsigned long long xl6_xrt_hash64_bytes_seed(xvalue* data, unsigned long long seed, int64_t limit)\n"
            "{ xbytesview view = xlir_hash_bytes_view(data); return (unsigned long long)xrtHash64Seed(view.Data, xlir_hash_limit(view.Size, limit), (uint64_t)seed); }\n\n",
            out);
    if ( needs->needsHashRawBridgeRuntime ||
         needs->needsSipHashRawBridgeRuntime ||
         needs->needsSipHasher64RawBridgeRuntime )
        xl6OutputPuts(
            "/* A nonempty raw view must originate from a valid Buffer allocation. */\n"
            "static const void* xlir_hash_raw_data(void* data, size_t actual)\n"
            "{ if (data == NULL && actual != 0u) abort(); return data; }\n\n",
            out);
    if ( needs->needsHashRawBridgeRuntime )
        xl6OutputPuts(
            "unsigned int xl6_xrt_hash32_raw(void* data, size_t actual, int64_t limit)\n"
            "{ return (unsigned int)xrtHash32(xlir_hash_raw_data(data, actual), xlir_hash_limit(actual, limit)); }\n"
            "unsigned int xl6_xrt_hash32_raw_seed(void* data, size_t actual, unsigned int seed, int64_t limit)\n"
            "{ return (unsigned int)xrtHash32Seed(xlir_hash_raw_data(data, actual), xlir_hash_limit(actual, limit), (uint32_t)seed); }\n"
            "unsigned long long xl6_xrt_hash64_raw(void* data, size_t actual, int64_t limit)\n"
            "{ return (unsigned long long)xrtHash64(xlir_hash_raw_data(data, actual), xlir_hash_limit(actual, limit)); }\n"
            "unsigned long long xl6_xrt_hash64_raw_seed(void* data, size_t actual, unsigned long long seed, int64_t limit)\n"
            "{ return (unsigned long long)xrtHash64Seed(xlir_hash_raw_data(data, actual), xlir_hash_limit(actual, limit), (uint64_t)seed); }\n\n",
            out);
    if ( needs->localHashModules & XL6_IR_LOCAL_SIPHASH ) {
        xl6OutputPuts(
            "static xsipkey xl6SipHashKey16(const uint8_t* key)\n"
            "{ uint64_t low = 0u, high = 0u; size_t i;\n", out);
        xl6IrCgenEmitSipHashKeyDecode(out, "key");
        xl6OutputPuts("  return xrtSipKey(low, high); }\n\n", out);
    }
    if ( needs->needsSipHashStringBridgeRuntime ||
         needs->needsSipHashBytesBridgeRuntime ||
         needs->needsSipHashRawBridgeRuntime ||
         needs->needsSipHasher64BridgeRuntime ) {
        xl6OutputPuts(
            "/* Decode the canonical 16-byte SipHash key without alignment or host-endian assumptions. */\n"
            "static int xlir_sip_key_read(const xvalue* value, xsipkey* out)\n"
            "{ xbytesview view = xlir_hash_bytes_view(value); uint64_t low = 0u, high = 0u; size_t i;\n"
            "  if (view.Size != 16u) { xrtSetErrorKind(XERR_VALUE); return 0; }\n", out);
        xl6IrCgenEmitSipHashKeyDecode(out, "view.Data");
        xl6OutputPuts("  *out = xrtSipKey(low, high); return 1; }\n\n", out);
    }
    if ( needs->needsSipHashStringBridgeRuntime )
        xl6OutputPuts(
            "unsigned long long xl6_xrt_siphash64_string(xlir_string data, xvalue* keyValue, int64_t limit)\n"
            "{ xsipkey key; if (!xlir_sip_key_read(keyValue, &key)) abort();\n"
            "  return (unsigned long long)xrtSipHash(data.Data, xlir_hash_limit(data.Size, limit), key); }\n\n",
            out);
    if ( needs->needsSipHashBytesBridgeRuntime )
        xl6OutputPuts(
            "unsigned long long xl6_xrt_siphash64_bytes(xvalue* data, xvalue* keyValue, int64_t limit)\n"
            "{ xbytesview view = xlir_hash_bytes_view(data); xsipkey key; if (!xlir_sip_key_read(keyValue, &key)) abort();\n"
            "  return (unsigned long long)xrtSipHash(view.Data, xlir_hash_limit(view.Size, limit), key); }\n\n",
            out);
    if ( needs->needsSipHashRawBridgeRuntime )
        xl6OutputPuts(
            "unsigned long long xl6_xrt_siphash64_raw(void* data, size_t actual, xvalue* keyValue, int64_t limit)\n"
            "{ xsipkey key; if (!xlir_sip_key_read(keyValue, &key)) abort();\n"
            "  return (unsigned long long)xrtSipHash(xlir_hash_raw_data(data, actual), xlir_hash_limit(actual, limit), key); }\n\n",
            out);
    if ( needs->needsLocalSipHasher )
        xl6OutputPuts(
            "#include <__xl_runtime/xl6_siphash_state.h>\n"
            "static void xlir_siphasher64_drop(void* state)\n"
            "{ if (state) { xrtSecureZero(state, sizeof(xlir_siphasher64)); xrtFree(state); } }\n\n", out);
    if ( needs->needsSipHasher64BridgeRuntime )
        xl6OutputPuts(
            "#include <__xl_runtime/xl6_siphash_state.h>\n"
            "void* xl6_xrt_siphasher64_create(xvalue* keyValue)\n"
            "{ xsipkey key; xlir_siphasher64* hasher; if (!xlir_sip_key_read(keyValue, &key)) return NULL;\n"
            "  hasher = (xlir_siphasher64*)xrtMalloc(sizeof(*hasher)); if (hasher == NULL) return NULL;\n"
            "  hasher->key = key; xrtSipHashInit(&hasher->state, key); return hasher; }\n"
            "void* xl6_xrt_siphasher64_adopt(void* handle) { if (handle == NULL) xrtSetErrorKind(XERR_STATE); return handle; }\n"
            "extern void xl6_xrt_siphasher64_destroy(void*);\n"
            "bool xl6_xrt_siphasher64_update_string(void* self, const char* data, size_t actual, int64_t limit)\n"
            "{ if (self == NULL) { xrtSetErrorKind(XERR_STATE); return false; }\n"
            "  return xrtSipHashUpdate(&((xlir_siphasher64*)self)->state, data, xlir_hash_limit(actual, limit)); }\n"
            "bool xl6_xrt_siphasher64_update_bytes(void* self, xvalue* data, int64_t limit)\n"
            "{ xbytesview view = xlir_hash_bytes_view(data); if (self == NULL) { xrtSetErrorKind(XERR_STATE); return false; }\n"
            "  return xrtSipHashUpdate(&((xlir_siphasher64*)self)->state, view.Data, xlir_hash_limit(view.Size, limit)); }\n"
            "unsigned long long xl6_xrt_siphasher64_digest(void* self)\n"
            "{ if (self == NULL) { xrtSetErrorKind(XERR_STATE); return 0u; }\n"
            "  return (unsigned long long)xrtSipHashFinal(&((xlir_siphasher64*)self)->state); }\n"
            "void xl6_xrt_siphasher64_reset(void* self)\n"
            "{ if (self == NULL) { xrtSetErrorKind(XERR_STATE); return; }\n"
            "  { xlir_siphasher64* h = (xlir_siphasher64*)self; xrtSipHashInit(&h->state, h->key); } }\n"
            "void* xl6_xrt_siphasher64_clone(void* self)\n"
            "{ xlir_siphasher64* copy; if (self == NULL) { xrtSetErrorKind(XERR_STATE); return NULL; }\n"
            "  copy = (xlir_siphasher64*)xrtMalloc(sizeof(*copy));\n"
            "  if (copy != NULL) memcpy(copy, self, sizeof(*copy));\n"
            "  return copy; }\n"
            "unsigned long long xl6_xrt_siphasher64_input_bytes(void* self)\n"
            "{ if (self == NULL) { xrtSetErrorKind(XERR_STATE); return 0u; }\n"
            "  return (unsigned long long)((xlir_siphasher64*)self)->state.Total; }\n\n",
            out);
    if ( needs->needsSipHasher64RawBridgeRuntime )
        xl6OutputPuts(
            "bool xl6_xrt_siphasher64_update_raw(void* self, void* data, size_t actual, int64_t limit)\n"
            "{ if (self == NULL) { xrtSetErrorKind(XERR_STATE); return false; }\n"
            "  return xrtSipHashUpdate(&((xlir_siphasher64*)self)->state,\n"
            "    xlir_hash_raw_data(data, actual), xlir_hash_limit(actual, limit)); }\n\n",
            out);
    if ( needs->needsPathJoinBridgeRuntime )
        xl6OutputPuts(
            "extern char* xrtPathJoin(const char*, const char*);\n"
            "extern void xrtFree(void*);\n"
            "extern size_t xrtValueCount(const xvalue*);\n"
            "extern xvalue* xrtValueArrayGet(const xvalue*, size_t);\n"
            "extern bool xrtValueGetString(const xvalue*, xstrview*);\n"
            "void* xl6_xrt_path_join(xlir_string first, xlir_string second, xvalue* rest)\n"
            "{\n"
            "    size_t count = rest != NULL ? xrtValueCount(rest) : 0u; size_t i;\n"
            "    const char* a = xlir_string_cstr(first); const char* b = xlir_string_cstr(second);\n"
            "    char* joined = a != NULL && b != NULL ? xrtPathJoin(a, b) : NULL;\n"
            "    if (joined == NULL) return NULL;\n"
            "    for (i = 0; i < count; ++i) {\n"
            "        xstrview part = {0}; char* next; char* cpart;\n"
            "        if (!xrtValueGetString(xrtValueArrayGet(rest, i), &part) || part.Data == NULL) { xrtFree(joined); return NULL; }\n"
            "        if (memchr(part.Data, 0, part.Size) != NULL) { xrtFree(joined); xrtSetErrorKind(XERR_VALUE); return NULL; }\n"
            "        cpart = xrtStrDupN(part.Data, part.Size);\n"
            "        if (cpart == NULL) { xrtFree(joined); return NULL; }\n"
            "        next = xrtPathJoin(joined, cpart); xrtFree(cpart);\n"
            "        xrtFree(joined); if (next == NULL) return NULL; joined = next;\n"
            "    }\n"
            "    return joined;\n"
            "}\n\n",
            out);
    return 1;
}

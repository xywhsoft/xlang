/* Same symbols and layouts as their full counterparts. CAPTURE also has
 * a generator-only variant. The remaining executor and retirement objects
 * are shared, including the code that acquires and releases real pins. */
XL6_TYPED_ASYNC_OBJECT(CAPTURE, "src/runtime/xl6_capture.c",
    D(R(FOREIGN_ERROR)), {"XRT_MODULE_MEMORY","XRT_MODULE_FUTURE"})
XL6_TYPED_ASYNC_OBJECT(FUTURE_PAYLOAD, "src/runtime/xl6_future_payload.c",
    D(R(FOREIGN_ERROR)), {"XRT_MODULE_MEMORY","XRT_MODULE_FUTURE"})
XL6_TYPED_ASYNC_OBJECT(FUTURE_WAIT, "src/runtime/xl6_future_wait.c",
    D(R(CONTINUATION_FRAME)), {"XRT_MODULE_FUTURE"})
XL6_TYPED_ASYNC_OBJECT(OWNERSHIP_CATALOG, "src/runtime/xl6_ownership_catalog.c",
    D(R(FOREIGN_ERROR)), {"XRT_MODULE_MEMORY","XRT_MODULE_ERROR"})
XL6_TYPED_ASYNC_OBJECT(OWNERSHIP_DOMAIN_FUTURE_PAYLOAD, "src/runtime/xl6_ownership_domain_future_payload.c",
    D(R(OWNERSHIP_CATALOG),R(FUTURE_PAYLOAD)), {NULL})

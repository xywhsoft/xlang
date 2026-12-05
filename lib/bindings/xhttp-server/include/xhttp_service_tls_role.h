#ifndef XL6_XHTTP_SERVICE_TLS_ROLE_H
#define XL6_XHTTP_SERVICE_TLS_ROLE_H
/* Exact data declarations from the matched host SDK. */
typedef struct XL6_TlsSelectorOpsV1 {
    void* (*Ref)(void*);
    void (*Drop)(void*);
    xrtownershipref (*Ownership)(const void*);
    xtlsserverselectproc Select;
} XL6_TlsSelectorOpsV1;

typedef struct XL6_TlsSelectorV1 {void* data;const XL6_TlsSelectorOpsV1* ops;} XL6_TlsSelectorV1;

typedef struct XL6_TlsResumeLookupOpsV1 {
    void* (*Ref)(void*);
    void (*Drop)(void*);
    xrtownershipref (*Ownership)(const void*);
    xtlsserverresumeownedprocV1 Lookup;
} XL6_TlsResumeLookupOpsV1;

typedef struct XL6_TlsResumeLookupV1 {void* data;const XL6_TlsResumeLookupOpsV1* ops;} XL6_TlsResumeLookupV1;

typedef struct XL6_TlsProtocolsV1 {
    size_t count,bytes;
    xstrview views[];
} XL6_TlsProtocolsV1;

typedef struct XL6_TlsServerContextV1 {
    struct xtlscontext* parameters;
    struct xtlsidentity* identity;
    XL6_TlsProtocolsV1* protocols;
    bool requireProtocol;
    XL6_TlsSelectorV1 selector;
    XL6_TlsResumeLookupV1 resumeLookup;
    uint32 resumeAgeTolerance;
} XL6_TlsServerContextV1;
#endif

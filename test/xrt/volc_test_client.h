/* The Windows system store ignores SSL_CERT_FILE. Only the private test copy
 * of volc.core uses this constructor, with a separate, verified test CA. */
static xhttpclient* fixtureHttpClient(xnetengine* engine, const xhttpclientconfig* source)
{
    const char* anchor = getenv("SSL_CERT_FILE");
    if (!anchor || !*anchor) return NULL;
    xx509store* store = xrtX509StoreCreate();
    if (!store) return NULL;
    xtlsverifier* verifier = NULL;
    if (xrtX509StoreAddFile(store, anchor, NULL)) {
        xtlsverifierconfig options;
        xrtTlsVerifierConfigInit(&options);
        options.Store = store;
        verifier = xrtTlsVerifierCreate(&options);
    }
    xrtX509StoreFree(store);
    if (!verifier) return NULL;
    xhttpclientconfig config = *source;
    config.TlsVerifier = verifier;
    config.SystemTrust = false;
    xhttpclient* client = xrtHttpClientCreate(engine, &config);
    xrtTlsVerifierRelease(verifier);
    return client;
}

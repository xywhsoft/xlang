#include "tcp_store_reference.h"

static xnetengine* engine;
static xnetaddr endpoint;
static xmqttsession* session;
static xtaskpool* pool;
static xmqttstorewrite* writer;
static xmqttclient* client;
static xfuture* result;

static bool wall(void* user, uint64* output)
{
    (void)user;
    *output = 200000;
    return true;
}

bool xmqttBenchTcpStoreStart(uint16 port, void* file)
{
    xnetengineconfig net;
    xmqttsessionconfig sc;
    xmqttjournalconfig jc;
    xmqttstorestateconfig recovery;
    xmqttstorewriteconfig wc;
    xrtNetEngineConfigInit(&net);
    if (!xmqttSessionConfigInit(&sc) ||
        !xmqttJournalConfigInit(&jc) || !xmqttStoreStateConfigInit(&recovery) ||
        !xmqttStoreWriteConfigInit(&wc) || !xrtNetAddrParse(&endpoint, "127.0.0.1", port)) return false;
    net.Workers = 1;
    engine = xrtNetEngineCreate(&net);
    if (!engine || !xrtNetEngineStart(engine)) return false;
    sc.ClientId = XRT_STR_LITERAL("durable-bench");
    jc.Binding = XRT_BYTES_LITERAL("bench/durable-tcp");
    jc.Generation = 1;
    jc.PayloadSchema = XMQTT_STORE_DELTA_SCHEMA;
    recovery.ClientId = sc.ClientId;
    recovery.Binding = jc.Binding;
    recovery.Generation = jc.Generation;
    recovery.WallMilliseconds = 200000;
    xtaskpoolconfig tasks = {.Threads = 1, .QueueLimit = 8};
    pool = xrtTaskPoolCreate(&tasks);
    xmqttjournal* journal = NULL;
    xmqttstorestate* state = NULL;
    return pool && xmqttSessionCreate(&sc, &session) &&
        xmqttJournalCreate(file, &jc, &journal) == XMQTT_JOURNAL_DONE &&
        xmqttStoreStateRecover(journal, &recovery, &state) == XMQTT_STORE_DONE &&
        xmqttStoreWriteCreate(pool, journal, state, &wc, &writer);
}

bool xmqttBenchTcpStoreConnect(void)
{
    xmqttclientconfig config;
    if (!xmqttClientConfigInit(&config)) return false;
    const xmqttclientstoreconfig store = {sizeof(store), writer, wall, NULL};
    xmqttproperty expiry = {.Id = XMQTT_PROPERTY_SESSION_EXPIRY, .Type = XMQTT_PROPERTY_UINT32, .Value.Number = 60};
    const xmqttpacket opening = {.Type = XMQTT_PACKET_CONNECT, .Properties = {&expiry, 1},
        .Body.Connect.ClientId = XRT_STR_LITERAL("durable-bench")};
    return xmqttClientConnectStore(engine, &endpoint, 0, &config, session, &store, &opening, &client);
}

bool xmqttBenchTcpStoreReady(void)
{
    xfuture* ready = xmqttClientReady(client);
    if (!ready) return false;
    const xmqttreadyresult* outcome = xrtFutureWaitFor(ready, 5000) == XWAIT_OK ? xrtFutureValue(ready) : NULL;
    bool accepted = outcome && outcome->Status == XMQTT_STATUS_OK;
    xrtFutureDestroy(ready);
    return accepted;
}

bool xmqttBenchTcpStoreSubmit(uint16 id)
{
    const xmqttpacket packet = {.Type = XMQTT_PACKET_PUBLISH, .Flags = 2, .Identifier = id,
        .Body.Publish = {.Topic = XRT_STR_LITERAL("t"), .Payload = XRT_BYTES_LITERAL("tea")}};
    xfuture* next = NULL;
    if (xmqttClientPublishAsync(client, &packet, 5000, &next) != XMQTT_ADMISSION_ACCEPTED) return false;
    xrtFutureDestroy(result);
    result = next;
    return true;
}

bool xmqttBenchTcpStoreComplete(uint16 id)
{
    if (xrtFutureWaitFor(result, 5000) != XWAIT_OK) return false;
    const xmqttwriteresult* written = xrtFutureValue(result);
    xmqttclientstoreoutcome outcome;
    return written && written->Status == XMQTT_STATUS_OK && written->Delivery == XMQTT_PEER_ACCEPTED &&
        written->Identifier == id && xmqttClientStoreOutcome(written, &outcome) &&
        outcome.Attempt.Effect == XMQTT_JOURNAL_COMMITTED && outcome.Completion.Effect == XMQTT_JOURNAL_COMMITTED;
}

bool xmqttBenchTcpStoreRetire(void)
{
    if (!xmqttClientClose(client) || xmqttClientWaitFor(client, 5000) != XWAIT_OK || !xmqttClientDestroy(client)) return false;
    xrtFutureDestroy(result);
    result = NULL;
    client = NULL;
    return true;
}

bool xmqttBenchTcpStoreStop(void)
{
    xmqttstorewriteinfo info;
    return xmqttStoreWriteInfo(writer, &info) && !info.State.LiveAtCut && !info.State.Outgoing &&
        xmqttStoreWriteDestroy(writer) && xmqttSessionDestroy(session) &&
        xrtTaskPoolDestroy(pool) && xrtNetEngineDestroy(engine);
}

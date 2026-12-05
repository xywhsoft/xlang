#include "server_checkpoint_reference.h"
#include <string.h>

enum { RecordCount = 16, PacketSize = 7 };
static xnetengine* engine;
static xmqttserver* server;
static xmqttserverretainedrecord retained[RecordCount];
static xmqttserversessionrecord sessions[RecordCount * 2];
static uint8 packets[RecordCount][PacketSize];
static uint8 ids[RecordCount][2];

bool xmqttCheckpointBenchPrepare(void)
{
    for (int i = 0; i < RecordCount; ++i) {
        uint8 label = (uint8)('a' + i);
        packets[i][0] = 0x31;
        packets[i][1] = 5;
        packets[i][3] = 1;
        packets[i][4] = label;
        packets[i][6] = 'x';
        ids[i][0] = 's';
        ids[i][1] = label;
        retained[i] = (xmqttserverretainedrecord){
            .Version = XMQTT_VERSION_5,
            .PublisherId = {(const char*)&ids[i][1], 1},
            .Publish = {packets[i], PacketSize},
        };
        sessions[2*i] = (xmqttserversessionrecord){
            .Kind = XMQTT_SERVER_RECORD_SESSION, .Data = {ids[i], 2},
            .Milliseconds = UINT64_MAX, .Code = XMQTT_VERSION_5,
            .Key = {UINT64_C(0xf102030405060708), (uint64)i + 1},
        };
        sessions[2*i + 1] = (xmqttserversessionrecord){
            .Kind = XMQTT_SERVER_RECORD_SUBSCRIPTION, .Data = {&ids[i][1], 1},
        };
    }
    xnetengineconfig config;
    xrtNetEngineConfigInit(&config);
    config.Workers = 2;
    engine = xrtNetEngineCreate(&config);
    return engine && xrtNetEngineStart(engine);
}

xbytesview xmqttCheckpointBenchSource(int row, int column)
{
    if (column == 0) return retained[row].Publish;
    if (column == 1) return sessions[2*row].Data;
    return sessions[2*row + 1].Data;
}

bool xmqttCheckpointBenchOpen(void)
{
    xmqttserverconfig config;
    return xmqttServerConfigInit(&config) && xmqttServerCreate(engine, &config, &server);
}

bool xmqttCheckpointBenchRestoreRetained(void)
{
    return xmqttServerRestoreRetained(server, retained, RecordCount, 1000);
}

bool xmqttCheckpointBenchRestoreSessions(void)
{
    return xmqttServerRestoreSessions(server, sessions, RecordCount * 2, 1000);
}

bool xmqttCheckpointBenchSeal(void)
{
    return xmqttServerCloseForCheckpoint(server) && xmqttServerWaitFor(server, 10000) == XWAIT_OK;
}

static bool retainedFields(const xmqttserverretainedrecord* record, void* context)
{
    *(int*)context += record->Version;
    return true;
}

static bool sessionFields(const xmqttserversessionrecord* record, void* context)
{
    *(int*)context += record->Kind;
    return true;
}

static bool retainedBytes(const xmqttserverretainedrecord* record, void* context)
{
    *(int*)context += (int)(record->PublisherId.Size + record->Publish.Size);
    return true;
}

static bool sessionBytes(const xmqttserversessionrecord* record, void* context)
{
    *(int*)context += (int)(record->Data.Size + record->Group.Size);
    return true;
}

int xmqttCheckpointBenchVisitFields(void)
{
    int total = 0;
    return xmqttServerVisitRetained(server, retainedFields, &total) &&
        xmqttServerVisitSessions(server, sessionFields, &total) ? total : -1;
}

int xmqttCheckpointBenchVisitBytes(void)
{
    int total = 0;
    return xmqttServerVisitRetained(server, retainedBytes, &total) &&
        xmqttServerVisitSessions(server, sessionBytes, &total) ? total : -1;
}

static bool addCopiedBytes(const void* source, size_t count, int* total)
{
    if (!count) return true;
    uint8* copy = xrtMalloc(count);
    if (!copy) return false;
    memcpy(copy, source, count);
    for (size_t i = 0; i < count; ++i) *total += copy[i];
    xrtFree(copy);
    return true;
}

static bool copyRetained(const xmqttserverretainedrecord* record, void* context)
{
    return addCopiedBytes(record->PublisherId.Data, record->PublisherId.Size, context) &&
        addCopiedBytes(record->Publish.Data, record->Publish.Size, context);
}

static bool copySession(const xmqttserversessionrecord* record, void* context)
{
    return addCopiedBytes(record->Data.Data, record->Data.Size, context) &&
        addCopiedBytes(record->Group.Data, record->Group.Size, context);
}

int xmqttCheckpointBenchCopyBytes(void)
{
    int total = 0;
    return xmqttServerVisitRetained(server, copyRetained, &total) &&
        xmqttServerVisitSessions(server, copySession, &total) ? total : -1;
}

bool xmqttCheckpointBenchRetire(void)
{
    return xmqttServerDestroy(server);
}

bool xmqttCheckpointBenchShutdown(void)
{
    return xrtNetEngineDestroy(engine);
}

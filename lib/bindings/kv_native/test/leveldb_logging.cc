// Exercise the virtual interface used by concurrent compaction threads.
#include "../native/leveldb_sst.cc"
#include <cassert>
#include <thread>

namespace {
struct OtherLog : public leveldb::Logger {
    void Logv(const char *, std::va_list) override {}
};

std::string pop(void *handle, uint64_t expected, bool clipped = false)
{
    void *data = nullptr, *failure = nullptr;
    uint64_t number = 99;
    size_t bytes = 5;
    int truncated = 7;
    xl_leveldb_log_take(handle, &data, &bytes, &number, &truncated, &failure);
    assert(!failure && number == expected && truncated == int(clipped));
    if (!expected) {
        assert(!data && !bytes);
        return {};
    }
    assert(data);
    std::string line(static_cast<char *>(data), bytes);
    xl_leveldb_sst_free(data);
    return line;
}
}

int main()
{
    void *provider = nullptr, *error = nullptr;
    xl_leveldb_memory_logger(65536, 65536, &provider, &error);
    assert(!provider && error && xl_leveldb_status_code(error) == invalid_argument);
    xl_leveldb_status_dispose(error);

    OtherLog other;
    leveldb_logger_t handle{&other};
    XlLevelLogActivity stats{};
    xl_leveldb_log_activity(&handle, &stats, &error);
    assert(error && xl_leveldb_status_code(error) == invalid_argument && stats.pending == 0);
    xl_leveldb_status_dispose(error);

    xl_leveldb_memory_logger(3, 8, &provider, &error);
    assert(!error && provider);
    auto *owner = static_cast<XlLevelLoggerProvider *>(provider);
    auto *raw = owner->logger;
    log_line(raw->rep, "%d%c%s", 17, 0, "box");
    log_line(raw->rep, "%08u", 70u);
    log_line(raw->rep, "count=%03d", 183);
    assert(pop(raw, 1) == std::string("17\0box", 6));
    assert(pop(raw, 2) == "00000070");
    assert(pop(raw, 3, true) == "count=18");
    assert(pop(raw, 0).empty());
    xl_leveldb_log_activity(raw, &stats, &error);
    assert(!error && stats.received == 3 && stats.truncated == 1 && !stats.pending && !stats.rejected);
    owner->destroy(owner->state);

    // Sequence numbers reflect the order in which Logv acquired the lock.
    xl_leveldb_memory_logger(128, 24, &provider, &error);
    assert(!error && provider);
    owner = static_cast<XlLevelLoggerProvider *>(provider);
    raw = owner->logger;
    std::vector<std::thread> workers;
    for (int lane = 0; lane < 4; ++lane) {
        workers.emplace_back([=] {
            for (int i = 0; i < 1024; ++i) log_line(raw->rep, "lane %d row %04d", lane, i);
        });
    }
    for (auto &worker : workers) worker.join();
    xl_leveldb_log_activity(raw, &stats, &error);
    assert(!error && stats.received == 4096 && stats.pending == 128 && stats.evicted == 3968);
    assert(!stats.rejected && !stats.truncated);
    int last[4] = {-1, -1, -1, -1};
    for (int i = 3969; i <= 4096; ++i) {
        auto line = pop(raw, i);
        int lane = 0, row = 0;
        assert(line.size() == 15 && std::sscanf(line.c_str(), "lane %d row %d", &lane, &row) == 2);
        assert(lane >= 0 && lane < 4 && last[lane] < row && row < 1024);
        last[lane] = row;
    }
    assert(pop(raw, 0).empty());
    owner->destroy(owner->state);
    std::puts("leveldb concurrent memory logger ok");
}

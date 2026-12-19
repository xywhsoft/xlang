// Standalone probe. Compile with the pinned SDK, without linking the xlang DLL.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include "../native/rocksdb_events.cc"

#ifdef _WIN32
#include <rocksdb/types.h>
static_assert(sizeof(rocksdb::WriteStallCondition) == sizeof(int));
static_assert(static_cast<int>(rocksdb::WriteStallCondition::kDelayed) == 0);
static_assert(static_cast<int>(rocksdb::WriteStallCondition::kStopped) == 1);
static_assert(static_cast<int>(rocksdb::WriteStallCondition::kNormal) == 2);
#endif

int main() {
    auto *subscription = static_cast<Subscription *>(xl_rocksdb_listener_new(2, 100));
    assert(subscription);
    auto queue = subscription->queue;
    queue->submit(Ingest, [](Snapshot& e) { e.assign(e.path, "a\0b", 3); });
    queue->submit(BackgroundError, [](Snapshot& e) {
        e.assign(e.error, "failure", 7);
        throw std::bad_alloc();
    });
    queue->submit(CompactDone, [](Snapshot& e) { e.reserve(e.inputs, SIZE_MAX); });
    queue->submit(Sealed, [](Snapshot& e) { e.assign(e.family, "default", 7); });
    size_t count;
    uint64_t lost;
    queue->stats(&count, &lost);
    assert(count == 2 && lost == 2);
    std::unique_ptr<Snapshot> item(queue->take());
    assert(item && item->path == std::string("a\0b", 3));
    queue->submit(Sealed, [](Snapshot& e) { e.assign(e.family, std::string(96, 'z').data(), 96); });
    queue->stats(&count, &lost);
    assert(count == 1 && lost == 3);
    xl_rocksdb_listener_close(subscription);
    queue->submit(FlushDone, [](Snapshot&) { assert(false); });
    assert(!queue->take());
    assert(queue.use_count() == 1 && item->path.size() == 3);

    const char *path = std::getenv("XLANG_KV_PATH");
    assert(path);
    auto *opts = rocksdb_options_create();
    rocksdb_options_set_create_if_missing(opts, 1);
    rocksdb_options_set_error_if_exists(opts, 1);
    auto *listener = xl_rocksdb_listener_new(128, 1048576);
    assert(listener && xl_rocksdb_listener_attach(listener, opts) == 1);
    assert(xl_rocksdb_listener_attach(listener, opts) == 0);
    auto *copy = rocksdb_options_create_copy(opts);
    rocksdb_options_destroy(opts);
    char *error = nullptr;
    auto *db = rocksdb_open(copy, path, &error);
    assert(db && !error);
    rocksdb_options_destroy(copy);
    auto *write = rocksdb_writeoptions_create();
    auto *flush_options = rocksdb_flushoptions_create();
    rocksdb_flushoptions_set_wait(flush_options, 1);
    for (int i = 0; i < 3; ++i) {
        rocksdb_put(db, write, "key", 3, "value", 5, &error);
        assert(!error);
        rocksdb_flush(db, flush_options, &error);
        assert(!error);
    }
    rocksdb_compact_range(db, nullptr, 0, nullptr, 0);
    rocksdb_flushoptions_destroy(flush_options);
    rocksdb_writeoptions_destroy(write);
    rocksdb_close(db);

    int flushes = 0, compactions = 0, sealed_tables = 0;
    while (auto *raw = xl_rocksdb_listener_take(listener)) {
        const auto& event = snapshot(raw);
        assert(event.kind != BackgroundError && event.error.empty());
        assert(event.family == "default");
        if (event.kind == FlushDone) {
            assert(!event.path.empty() && event.smallest == event.largest);
            ++flushes;
        } else if (event.kind == Sealed) {
            assert(event.entries == 1 && !event.deletes);
            ++sealed_tables;
        } else if (event.kind == CompactDone) {
            assert(!event.inputs.empty() && !event.outputs.empty());
            ++compactions;
        }
        xl_rocksdb_event_free(raw);
    }
    xl_rocksdb_listener_close(listener);
    assert(flushes == 3 && sealed_tables >= 3 && compactions >= 1);
    std::puts("RocksDB listener ownership, budgets and real jobs ok");
}

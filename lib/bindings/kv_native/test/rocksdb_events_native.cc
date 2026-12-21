// Standalone probe. Compile with the pinned SDK, without linking the xlang DLL.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include "../native/rocksdb_events.cc"

#ifdef _WIN32
#include <rocksdb/status.h>
// Private wrapper from 11.1.1 db/c.cc, solely for injecting SDK Status values.
struct rocksdb_status_ptr_t { rocksdb::Status *rep; };
#include <rocksdb/types.h>
static_assert(sizeof(rocksdb::WriteStallCondition) == sizeof(int));
static_assert(static_cast<int>(rocksdb::WriteStallCondition::kDelayed) == 0);
static_assert(static_cast<int>(rocksdb::WriteStallCondition::kStopped) == 1);
static_assert(static_cast<int>(rocksdb::WriteStallCondition::kNormal) == 2);
#endif

// Exercise the adapter with a real Status, independent of disk fault timing.
static void deliver(Receiver queue, unsigned reason, rocksdb::Status& status) {
#ifdef _WIN32
    rocksdb_status_ptr_t borrowed{&status};
    background(&queue, reason, &borrowed);
#else
    Adapter(queue).OnBackgroundError(static_cast<db::BackgroundErrorReason>(reason), &status);
#endif
}

static void test_background() {
    auto *sub = static_cast<Subscription *>(xl_rocksdb_listener_new(32, 8192));
    assert(sub);
    auto queue = sub->queue;
#ifdef _WIN32
    assert(queue->arm(7, "async", 5) == 1 && queue->cancel());
#else
    assert(queue->arm(7, "async", 5) == -1);
#endif
    uint64_t total;
    assert(!xl_rocksdb_listener_reset_stats(sub, &total) && total == 0);
    auto error = rocksdb::Status::IOError();
    deliver(queue, 0, error);
    std::unique_ptr<Snapshot> observed(queue->take());
    assert(error.IsIOError() && observed && !observed->reset && !observed->error.empty());
    auto text = observed->error;
    assert(xl_rocksdb_listener_arm_reset(sub, 0, text.data(), text.size()) == 1);
    text[0] = '!';
    assert(xl_rocksdb_listener_arm_reset(sub, 1, "changed", 7) == 0);
    deliver(queue, 1, error);
    assert(error.IsIOError());
    auto other = rocksdb::Status::NotFound();
    deliver(queue, 0, other);
    assert(other.IsNotFound());
    for (int i = 0; i < 2; ++i) {
        std::unique_ptr<Snapshot> mismatch(queue->take());
        assert(mismatch && !mismatch->reset && !mismatch->error.empty());
    }

    // A failed copy must leave both the status and the rule untouched.
    queue->submit(BackgroundError, [&](Snapshot& e) {
        e.error = observed->error;
        throw std::bad_alloc();
    }, &error, [](void *) noexcept { assert(false); });
    assert(error.IsIOError() && xl_rocksdb_listener_reset_stats(sub, &total) && total == 0);
    std::atomic<int> reset{0};
    std::vector<std::thread> workers;
    for (int i = 0; i < 8; ++i) {
        workers.emplace_back([&] {
            auto copy = rocksdb::Status::IOError();
            deliver(queue, 0, copy);
            if (copy.ok()) ++reset;
            else assert(copy.IsIOError());
        });
    }
    for (auto& thread : workers) thread.join();
    assert(reset == 1 && !xl_rocksdb_listener_reset_stats(sub, &total) && total == 1);
    int marked = 0;
    for (int i = 0; i < 8; ++i) {
        std::unique_ptr<Snapshot> result(queue->take());
        assert(result && result->error == observed->error && result->reason == 0);
        marked += xl_rocksdb_event_reset(result.get());
    }
    assert(marked == 1 && !queue->take());
    assert(!xl_rocksdb_listener_cancel_reset(sub));
    assert(queue->arm(0, observed->error.data(), observed->error.size()) == 1);
    assert(xl_rocksdb_listener_cancel_reset(sub));
    deliver(queue, 0, error);
    assert(error.IsIOError());
    assert(queue->arm(0, observed->error.data(), observed->error.size()) == 1);
    xl_rocksdb_listener_close(sub);
    deliver(queue, 0, error);
    assert(error.IsIOError() && !queue->take() && !queue->resets(&total) && total == 1);
}

int main() {
    test_background();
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

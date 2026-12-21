// Exercise worker replies independently of the scheduling policy, then force
// a real compaction through the pinned engine and answer from a second thread.
#include "../native/rocksdb_service.cc"
#include <cassert>
#include <cstdio>
#include <thread>
#ifndef _WIN32
#include <sys/stat.h>
#endif

static void test_queue() {
    auto *holder = static_cast<Queue *>(xl_rocksdb_service_new(1, 32, 5000));
    assert(holder);
    Queue queue = *holder;
    char input[] = "a\0b";
    auto submit = [&] { return queue->schedule(input, 3, [](Job &job) { job.family = "cf"; }); };
    auto job = submit();
    assert(job && !submit() && queue->dropped == 1);
    auto *task = static_cast<Task *>(xl_rocksdb_service_take(holder));
    assert(task && !submit() && queue->dropped == 2);
    input[0] = 'x';
    assert((*task)->input == std::string("a\0b", 3));
    assert(xl_rocksdb_task_reply(task, 2, nullptr, 1) == -1);
    char answer[] = "r\0x";
    assert(xl_rocksdb_task_reply(task, 2, answer, 3) == 1);
    answer[0] = 'y';
    assert(xl_rocksdb_task_reply(task, 0, nullptr, 0) == 0);
    xl_rocksdb_task_close(task);
    std::string result;
    assert(queue->wait(job->ticket, result) == success && result == std::string("r\0x", 3));
    assert(queue->wait("missing", result) == local);
    job = submit();
    task = static_cast<Task *>(xl_rocksdb_service_take(holder));
    assert(xl_rocksdb_task_reply(task, 1, nullptr, 0) == 1);
    assert(queue->wait(job->ticket, result) == failure);
    xl_rocksdb_task_close(task);
    job = submit();
    xl_rocksdb_task_close(xl_rocksdb_service_take(holder));
    assert(queue->wait(job->ticket, result) == local);
    job = submit();
    job->deadline = Clock::now();
    assert(queue->wait(job->ticket, result) == local && queue->timeouts == 1);
    assert(queue->ready.empty() && queue->pending.empty());
    job = submit();
    task = static_cast<Task *>(xl_rocksdb_service_take(holder));
    queue->cancel(false);
    assert(!xl_rocksdb_task_reply(task, 1, nullptr, 0));
    xl_rocksdb_task_close(task);
    assert(queue->wait(job->ticket, result) == local);
    job = submit();
    task = static_cast<Task *>(xl_rocksdb_service_take(holder));
    std::thread waiter([&] { assert(queue->wait(job->ticket, result) == local); });
    xl_rocksdb_service_close(holder);
    waiter.join();
    assert(!submit() && !xl_rocksdb_task_reply(task, 1, nullptr, 0));
    xl_rocksdb_task_close(task);
}

static void test_compaction(const char *path, bool process) {
    void *service = xl_rocksdb_service_new(8, 1024 * 1024, 30000);
    auto *options = rocksdb_options_create();
    rocksdb_options_set_create_if_missing(options, 1);
    rocksdb_options_set_error_if_exists(options, 1);
    rocksdb_options_set_disable_auto_compactions(options, 1);
    assert(xl_rocksdb_service_attach(service, options) == 1);
    assert(xl_rocksdb_service_attach(service, options) == 0);
    char *error = nullptr;
    auto *db = rocksdb_open(options, path, &error);
    assert(db && !error);
    if (!process) rocksdb_options_destroy(options);
    auto *write = rocksdb_writeoptions_create();
    auto *flush = rocksdb_flushoptions_create();
    rocksdb_flushoptions_set_wait(flush, 1);
    for (char value : {'1', '2', '3'}) {
        rocksdb_put(db, write, "a", 1, &value, 1, &error);
        assert(!error);
        rocksdb_put(db, write, "b", 1, "end", 3, &error);
        assert(!error);
        rocksdb_flush(db, flush, &error);
        assert(!error);
    }
    rocksdb_flushoptions_destroy(flush);
    rocksdb_writeoptions_destroy(write);

    std::atomic<bool> done{false};
    unsigned received = 0;
    std::thread worker([&] {
        while (!done.load()) {
            auto *task = static_cast<Task *>(xl_rocksdb_service_take(service));
            if (!task) {
#ifdef _WIN32
                Sleep(1);
#else
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
#endif
                continue;
            }
            const Job &job = **task;
            assert(job.db == path && !job.identity.empty() && !job.session.empty());
            assert(job.manual && !job.input.empty());
#ifdef _WIN32
            assert(job.has_columns && job.family == "default" && job.base == 0 && job.output > 0);
#else
            assert(!job.has_columns && job.family.empty() && job.base == -1 && job.output == -1);
#endif
            if (process) {
                std::string dest = std::string(path) + "-output-" + job.ticket;
#ifdef _WIN32
                assert(CreateDirectoryA(dest.c_str(), nullptr));
#else
                assert(mkdir(dest.c_str(), 0700) == 0);
#endif
                assert(xl_rocksdb_task_compact(task, options, path, 0) == -1);
                xbytesview message{};
                std::string same = std::string(path) + "/.";
                assert(xl_rocksdb_task_compact(task, options, same.c_str(), 0) == -1);
                xl_rocksdb_task_error(task, &message);
                assert(message.Size);
                void *direct = xl_rocksdb_worker_new(options);
                assert(direct && !xl_rocksdb_worker_new(nullptr));
                assert(!xl_rocksdb_worker_crc(nullptr) && !xl_rocksdb_worker_partition(nullptr, 1));
                assert(!xl_rocksdb_worker_partition(direct, 0));
                assert(xl_rocksdb_worker_crc(direct) && xl_rocksdb_worker_partition(direct, 1));
#ifndef _WIN32
                auto *settings = static_cast<ROCKSDB_NAMESPACE::CompactionServiceOptionsOverride *>(xl_rocksdb_worker_config(direct));
                assert(settings->file_checksum_gen_factory && settings->sst_partitioner_factory);
#endif
                assert(!xl_rocksdb_worker_block(direct, nullptr));
                assert(!xl_rocksdb_worker_cuckoo(direct, nullptr));
                assert(!xl_rocksdb_worker_option(direct, "", "v"));
                assert(!xl_rocksdb_worker_run(direct, path, same.c_str(), job.input.data(), job.input.size()));
                xl_rocksdb_worker_result(direct, 0, &message);
                assert(message.Size);
                assert(!xl_rocksdb_worker_run(direct, path, dest.c_str(), nullptr, 1));
                xl_rocksdb_worker_result(direct, 0, &message);
                assert(!message.Size);
                xl_rocksdb_worker_close(direct);
                assert(xl_rocksdb_task_compact(task, options, dest.c_str(), 0) == 1);
                xl_rocksdb_task_error(task, &message);
                assert(!message.Size);
                assert(xl_rocksdb_task_compact(task, options, dest.c_str(), 0) == 0);
            } else {
                assert(xl_rocksdb_task_reply(task, 0, nullptr, 0) == 1);
            }
            assert(xl_rocksdb_task_reply(task, 1, nullptr, 0) == 0);
            xl_rocksdb_task_close(task);
            ++received;
        }
    });
    rocksdb_compact_range(db, nullptr, 0, nullptr, 0);
    done = true;
    worker.join();
    assert(received > 0);
    if (process) {
        assert((**static_cast<Queue *>(service)).installed == received);
        rocksdb_options_destroy(options);
    }
    xl_rocksdb_service_close(service);
    auto *read = rocksdb_readoptions_create();
    size_t bytes = 0;
    char *value = rocksdb_get(db, read, "a", 1, &bytes, &error);
    assert(!error && value && bytes == 1 && *value == '3');
    rocksdb_free(value);
    rocksdb_readoptions_destroy(read);
    rocksdb_close(db);
}

static void test_length_order() {
    assert(!xl_rocksdb_length_first(nullptr, 1));
    assert(!xl_rocksdb_worker_length_first(nullptr, 0));
    assert(length_first(nullptr, nullptr, 0, nullptr, 0) == 0);
    assert(length_first(nullptr, "\xff", 1, "\x80", 1) > 0);
    assert(length_first(nullptr, "z", 1, "aa", 2) < 0);
    const char older[] = "z\xff\0\0\0\0\0\0\0";
    const char newer[] = "z\0\x01\0\0\0\0\0\0";
    assert(timestamp_order(nullptr, older + 1, 8, newer + 1, 8) < 0);
    assert(versioned_length_first(nullptr, older, 9, newer, 9) > 0);
    assert(versioned_length_first(nullptr, older, 9, newer, 1) > 0);
    assert(without_timestamp(nullptr, older, 9, 1, newer, 9, 1) == 0);
    assert(without_timestamp(nullptr, older, 9, 1, "z", 1, 0) == 0);
    assert(without_timestamp(nullptr, "aa", 2, 0, newer, 9, 1) > 0);
    assert(without_timestamp(nullptr, older, 9, 0, newer, 9, 1) > 0);
    assert(without_timestamp(nullptr, older, 1, 1, nullptr, 0, 0) > 0);
    auto *settings = rocksdb_options_create();
    assert(xl_rocksdb_length_first(settings, 1));
    auto *worker = xl_rocksdb_worker_new(settings);
    assert(worker);
#ifndef _WIN32
    auto *config = static_cast<ROCKSDB_NAMESPACE::CompactionServiceOptionsOverride *>(
        xl_rocksdb_worker_config(worker));
    assert(config->comparator == settings->rep.comparator);
    assert(config->comparator->timestamp_size() == 8);
#endif
    rocksdb_options_destroy(settings);
    assert(xl_rocksdb_worker_length_first(worker, 0));
#ifndef _WIN32
    assert(config->comparator->timestamp_size() == 0);
    assert(config->comparator->Compare("z", "aa") < 0);
#endif
    xl_rocksdb_worker_close(worker);
}

static void test_worker_defaults() {
    assert(!xl_rocksdb_worker_config(nullptr));
    assert(!xl_rocksdb_worker_prefix(nullptr, 1));
    void *worker = xl_rocksdb_worker_default();
    assert(worker && xl_rocksdb_worker_config(worker));
    auto *env = rocksdb_create_mem_env();
    auto *settings = rocksdb_options_create();
    assert(env && settings);
    assert(!xl_rocksdb_worker_environment(worker, nullptr));
    assert(!xl_rocksdb_worker_environment(nullptr, env));
    assert(!xl_rocksdb_worker_log(nullptr, settings));
    assert(!xl_rocksdb_worker_log(worker, nullptr));
    assert(xl_rocksdb_worker_environment(worker, env));
#ifdef _WIN32
    assert(xl_rocksdb_worker_log(worker, settings) == 1);
#else
    assert(xl_rocksdb_worker_log(worker, settings) == -1);
#endif
    assert(xl_rocksdb_worker_prefix(worker, 1));
    assert(xl_rocksdb_worker_prefix(worker, 0));
    assert(xl_rocksdb_worker_prefix(worker, 3));
#ifndef _WIN32
    auto *config = static_cast<ROCKSDB_NAMESPACE::CompactionServiceOptionsOverride *>(
        xl_rocksdb_worker_config(worker));
    rocksdb_options_set_env(settings, env);
    assert(config->env && config->env == settings->rep.env);
    assert(config->table_factory && config->prefix_extractor);
    assert(config->prefix_extractor->Transform("ABCD").ToString() == "ABC");
#endif
    rocksdb_options_destroy(settings);
    xl_rocksdb_worker_close(worker);
    rocksdb_env_destroy(env);
}

static void test_collectors() {
    auto *options = rocksdb_options_create();
    auto *worker = xl_rocksdb_worker_default();
    assert(options && worker && xl_rocksdb_collector_count(options) == 0);
    assert(!xl_rocksdb_collector_at(options, 0) && !xl_rocksdb_collector_at(nullptr, 0));
    assert(!xl_rocksdb_options_add_collector(options, nullptr));
    assert(!xl_rocksdb_worker_add_collector(worker, nullptr));
    rocksdb_options_add_compact_on_deletion_collector_factory_del_ratio(options, 100, 60, 0.5);
    auto *factory = static_cast<Collector *>(xl_rocksdb_collector_at(options, 0));
    assert(factory && !xl_rocksdb_collector_at(options, SIZE_MAX));
    assert(!xl_rocksdb_options_add_collector(nullptr, factory));
    assert(!xl_rocksdb_worker_add_collector(nullptr, factory));
    std::weak_ptr<ROCKSDB_NAMESPACE::TablePropertiesCollectorFactory> owner(factory->rep);
    assert(owner.use_count() == 2);
    auto *inherited = xl_rocksdb_worker_new(options);
    assert(inherited && owner.use_count() == 3);
    for (int i = 0; i < 32; ++i) assert(xl_rocksdb_options_add_collector(options, factory));
    assert(xl_rocksdb_collector_count(options) == 33 && owner.use_count() == 35);
    rocksdb_options_destroy(options);
    assert(owner.use_count() == 2);
    assert(!std::strcmp(xl_rocksdb_collector_name(factory), "CompactOnDeletionCollector"));
    assert(xl_rocksdb_worker_add_collector(worker, factory));
    xl_rocksdb_collector_destroy(factory);
    xl_rocksdb_collector_destroy(nullptr);
    assert(owner.use_count() == 2);
    xl_rocksdb_worker_close(inherited);
    assert(owner.use_count() == 1);
    xl_rocksdb_worker_close(worker);
    assert(owner.expired());
    std::puts("RocksDB shared collector factory lifetime ok");
}

int main() {
    test_collectors();
    test_length_order();
    test_worker_defaults();
    test_queue();
    const char *path = std::getenv("XLANG_KV_PATH");
    assert(path && *path);
    test_compaction(path, false);
    test_compaction((std::string(path) + "-work").c_str(), true);
    std::puts("RocksDB compaction scheduling and worker ownership ok");
}

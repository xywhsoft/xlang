// Exercise EnvWrapper through the virtual API used by the pinned DB implementation.
#include "../native/leveldb_sst.cc"

#include <cassert>
#include <cstdio>
#include <thread>

struct LoggerProbe : public leveldb::Logger {
    int &pins, &closed;
    bool fail = true;

    LoggerProbe(int &p, int &c) : pins(p), closed(c) {}
    ~LoggerProbe() override {
        assert(pins == 1);
        ++closed;
    }
    void Logv(const char *format, std::va_list args) override {
        assert(!std::strcmp(format, "%s"));
        assert(!std::strcmp(va_arg(args, const char *), "40% %s %n"));
        if (fail) {
            fail = false;
            throw std::bad_alloc();
        }
    }
};

struct LogEnv : public leveldb::EnvWrapper {
    int mode = 0, pins = 0, closed = 0;
    LogEnv() : EnvWrapper(leveldb::Env::Default()) {}
    Status NewLogger(const std::string &, leveldb::Logger **out) override {
        assert(pins == 1);
        if (mode == 0) return Status::OK();  // Broken success without a result.
        *out = new LoggerProbe(pins, closed);
        if (mode == 1) throw std::bad_alloc();
        return Status::OK();
    }
};

static void check_logger_ownership()
{
    LogEnv env;
    leveldb_env_t handle{&env, false};
    XlLevelEnvWrapper lease{};
    lease.owner = &env.pins;
    lease.retain = [](void *p) -> void * { ++*static_cast<int *>(p); return p; };
    lease.release = [](void *p) { --*static_cast<int *>(p); };
    void *provider = nullptr, *error = nullptr;
    for (env.mode = 0; env.mode < 2; ++env.mode) {
        xl_leveldb_env_file_logger(&handle, &lease, "a.log", &provider, &error);
        assert(!provider && xl_leveldb_status_code(error) == (env.mode ? no_memory : io_error));
        assert(env.pins == 0 && env.closed == env.mode);
        xl_leveldb_status_dispose(error);
    }
    xl_leveldb_env_file_logger(&handle, &lease, "a.log", &provider, &error);
    assert(provider && !error && env.pins == 1);
    auto *log = static_cast<XlLevelLoggerProvider *>(provider);
    error = xl_leveldb_logger_write(log->logger, "40% %s %n");
    assert(xl_leveldb_status_code(error) == no_memory);
    xl_leveldb_status_dispose(error);
    assert(!xl_leveldb_logger_write(log->logger, "40% %s %n"));
    log->destroy(log->state);
    assert(!env.pins && env.closed == 2);
}

// A custom Env can fail after publishing an output pointer. Each operation
// must release that output, including a lock that needs its issuing Env.
struct FileProbe final : leveldb::SequentialFile, leveldb::RandomAccessFile,
                         leveldb::WritableFile, leveldb::Logger, leveldb::FileLock {
    int &closed;
    explicit FileProbe(int &count) : closed(count) {}
    ~FileProbe() override { ++closed; }
    Status Read(size_t, Slice *, char *) override { return Status::OK(); }
    Status Read(uint64_t, size_t, Slice *, char *) const override { return Status::OK(); }
    Status Skip(uint64_t) override { return Status::OK(); }
    Status Append(const Slice &) override { return Status::OK(); }
    Status Close() override { return Status::OK(); }
    Status Flush() override { return Status::OK(); }
    Status Sync() override { return Status::OK(); }
    void Logv(const char *, std::va_list) override {}
};

struct FaultyFiles : leveldb::EnvWrapper {
    int mode = 0, closed = 0, unlocked = 0;
    FaultyFiles() : EnvWrapper(leveldb::Env::Default()) {}

    template <typename T>
    Status fail(T **out)
    {
        *out = nullptr;
        if (!mode) return Status::OK();
        *out = new FileProbe(closed);
        if (mode == 2) throw std::bad_alloc();
        return Status::NotSupported("injected failure");
    }
    Status NewSequentialFile(const std::string &, leveldb::SequentialFile **out) override { return fail(out); }
    Status NewRandomAccessFile(const std::string &, leveldb::RandomAccessFile **out) override { return fail(out); }
    Status NewWritableFile(const std::string &, leveldb::WritableFile **out) override { return fail(out); }
    Status NewAppendableFile(const std::string &, leveldb::WritableFile **out) override { return fail(out); }
    Status NewLogger(const std::string &, leveldb::Logger **out) override { return fail(out); }
    Status LockFile(const std::string &, leveldb::FileLock **out) override { return fail(out); }
    Status UnlockFile(leveldb::FileLock *lock) override {
        assert(lock);
        ++unlocked;
        delete lock;
        return Status::OK();
    }
};

static void check_file_errors()
{
    FaultyFiles env;
    leveldb_env_t handle{&env, false};
    BufferedReadEnv buffered(&env);
    leveldb_env_t view{&buffered, false};
    const int expected[] = {io_error, not_supported, no_memory};
    for (env.mode = 0; env.mode != 3; ++env.mode) {
        void *output = nullptr, *error = nullptr;
        auto check = [&] {
            assert(!output && error && xl_leveldb_status_code(error) == expected[env.mode]);
            xl_leveldb_status_dispose(error);
            error = nullptr;
        };
        xl_leveldb_sst_sequential_in(&handle, "a", &output, &error);
        check();
        xl_leveldb_sst_random_in(&handle, "b", &output, &error);
        check();
        xl_leveldb_sst_random_in(&view, "b", &output, &error);
        check();
        xl_leveldb_sst_writable_in(&handle, "c", 0, &output, &error);
        check();
        xl_leveldb_sst_writable_in(&handle, "c", 1, &output, &error);
        check();
        xl_leveldb_env_logger_in(&handle, "d", &output, &error);
        check();
        xl_leveldb_env_lock_in(&handle, "e", &output, &error);
        check();
        assert(env.closed == 7 * env.mode && env.unlocked == env.mode);
    }
}

int main()
{
    check_file_errors();
    check_logger_ownership();
    auto *holder = leveldb_create_default_env();
    auto *delegate = leveldb_create_default_env();
    assert(holder && delegate && !xl_leveldb_env_memory(delegate));
    XlLevelEnvWrapper wrapper{};
    wrapper.holder = holder;
    wrapper.delegate = wrapper.base = delegate;
    XlLevelEnvActivity before{};
    assert(!xl_leveldb_env_activity(&wrapper, &before));
    assert(!xl_leveldb_env_observe(&wrapper));
    assert(!holder->is_default && holder->rep != delegate->rep);
    auto *observer = static_cast<ObservedEnv *>(wrapper.tracker);
    assert(observer->target() == delegate->rep && observer == holder->rep);
    void *error = xl_leveldb_env_observe(&wrapper);
    assert(xl_leveldb_status_code(error) == invalid_argument);
    xl_leveldb_status_dispose(error);
    auto *env = holder->rep;
    std::string name = "/archive/item";
    leveldb::SequentialFile *in = nullptr;
    assert(!env->NewSequentialFile(name, &in).ok() && !in);
    assert(env->CreateDir("/archive").ok());
    leveldb::WritableFile *file = nullptr;
    assert(env->NewWritableFile(name, &file).ok() && file);
    assert(file->Append("v").ok() && file->Close().ok());
    delete file;
    file = nullptr;
    assert(env->NewAppendableFile(name, &file).ok() && file);
    assert(file->Close().ok());
    delete file;
    assert(xl_leveldb_env_activity(&wrapper, &before));
    assert(before.sequentialFiles == 1 && before.createdDirectories == 1);
    assert(before.writableFiles == 1 && before.appendableFiles == 1);

    std::vector<std::thread> readers;
    for (int i = 0; i < 4; ++i) {
        readers.emplace_back([&] {
            for (int j = 0; j < 200; ++j) {
                uint64_t bytes = 0;
                assert(env->FileExists(name));
                assert(env->GetFileSize(name, &bytes).ok() && bytes == 1);
            }
        });
    }
    for (auto &reader : readers) reader.join();
    assert(!xl_leveldb_env_rename_with_base(holder, &wrapper, name.c_str(), name.c_str()));
    assert(env->RemoveFile(name).ok());
    assert(env->RemoveDir("/archive").ok());
    std::string test_dir;
    assert(env->GetTestDirectory(&test_dir).ok());
    XlLevelEnvActivity after{};
    assert(xl_leveldb_env_activity(&wrapper, &after));
    assert(!before.existenceChecks && !before.sizeQueries);
    assert(after.existenceChecks == 801 && after.sizeQueries == 800 && after.renames == 0);
    assert(after.removedFiles == 1 && after.removedDirectories == 1 && after.testDirectories == 1);
    leveldb_env_destroy(holder);
    assert(delegate->rep->GetTestDirectory(&test_dir).ok());
    leveldb_env_destroy(delegate);
    std::puts("leveldb observed environment forwarding ok");
}

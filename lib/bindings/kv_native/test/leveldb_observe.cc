// Exercise EnvWrapper through the virtual API used by the pinned DB implementation.
#include "../native/leveldb_sst.cc"

#include <cassert>
#include <cstdio>
#include <thread>

int main()
{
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

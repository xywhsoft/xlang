// Check the private leveldb_env_t layout and deletion route against the pinned SDK.
#include "../native/leveldb_sst.cc"

#include <cassert>
#include <cstdio>

static void check_scratch_views()
{
    char target[] = "......";
    size_t size = 99;
    void *error = nullptr;
    int calls = 0;
    auto shifted = [&](Slice *out, char *scratch, size_t wanted) {
        ++calls;
        assert(wanted == 4);
        std::memcpy(scratch, "ABCD", 4);
        *out = Slice(scratch + 1, 3);
        return Status::OK();
    };
    read_into(target, 6, 3, 4, &size, &error, shifted);
    assert(error && xl_leveldb_status_code(error) == invalid_argument && !size && !calls);
    xl_leveldb_status_dispose(error);
    read_into(target, 6, 1, 4, &size, &error, shifted);
    assert(!error && size == 3 && calls == 1 && std::string(target) == ".BCDD.");

    void *copy = nullptr;
    read_file(4, &copy, &size, &error, shifted);
    assert(!error && size == 3 && std::string(static_cast<char *>(copy), size) == "BCD");
    xl_leveldb_sst_free(copy);

    // Simulate a file returning a borrowed view outside the caller's storage.
    std::string external("x\0y", 3);
    read_into(target, 6, 2, -1, &size, &error, [&](Slice *out, char *, size_t) {
        *out = Slice(external);
        return Status::OK();
    });
    external.assign("zzz");
    assert(!error && size == 3 && std::memcmp(target + 2, "x\0y", 3) == 0);

    auto too_long = [](Slice *out, char *, size_t) {
        *out = Slice("abcdef", 6);
        return Status::OK();
    };
    read_into(target, 6, 2, -1, &size, &error, too_long);
    assert(xl_leveldb_status_code(error) == corruption && size == 0);
    xl_leveldb_status_dispose(error);
    read_file(2, &copy, &size, &error, too_long);
    assert(xl_leveldb_status_code(error) == corruption && !copy && size == 0);
    xl_leveldb_status_dispose(error);

    read_into(target, 6, 0, 4, &size, &error, [](Slice *, char *, size_t) {
        return Status::IOError("read failed");
    });
    assert(xl_leveldb_status_code(error) == io_error && size == 0);
    xl_leveldb_status_dispose(error);
}

static void check_partial_reads()
{
    size_t length = 0;
    void *copy = nullptr;
    void *error = nullptr;
    auto partial = [](Slice *out, char *scratch, size_t n) {
        assert(n == 4);
        std::memcpy(scratch, "ZA\0B", n);
        *out = Slice(scratch + 1, 3);
        return Status::IOError("short sector");
    };
    read_file(4, &copy, &length, &error, partial);
    assert(xl_leveldb_status_code(error) == io_error && !copy && !length);
    xl_leveldb_status_dispose(error);
    read_file(4, &copy, &length, &error, partial, true);
    assert(xl_leveldb_status_code(error) == io_error && length == 3 && copy);
    xl_leveldb_status_dispose(error);
    assert(!std::memcmp(copy, "A\0B", length));
    xl_leveldb_sst_free(copy);

    char buffer[] = "......";
    read_into(buffer, 6, 1, 4, &length, &error, partial, true);
    assert(xl_leveldb_status_code(error) == io_error && length == 3);
    assert(!std::memcmp(buffer, ".A\0B", 4) && buffer[5] == '.');
    xl_leveldb_status_dispose(error);
    auto invalid = [](Slice *out, char *scratch, size_t n) {
        *out = Slice(scratch + n - 1, 2);
        return Status::IOError("invalid subview");
    };
    read_file(4, &copy, &length, &error, invalid, true);
    assert(xl_leveldb_status_code(error) == corruption && !copy && !length);
    xl_leveldb_status_dispose(error);
    read_into(buffer, 6, 0, 4, &length, &error, invalid, true);
    assert(xl_leveldb_status_code(error) == corruption && !length);
    xl_leveldb_status_dispose(error);
    read_file(0, &copy, &length, &error, [](Slice *, char *, size_t n) {
        assert(n == 0);
        return Status::IOError("no data");
    }, true);
    assert(xl_leveldb_status_code(error) == io_error && !copy && !length);
    xl_leveldb_status_dispose(error);
}

int main()
{
    check_scratch_views();
    check_partial_reads();
    std::unique_ptr<leveldb::Env> reference(leveldb::NewMemEnv(leveldb::Env::Default()));
    std::string dir;
    assert(reference->GetTestDirectory(&dir).ok());
    for (int round = 0; round < 16; ++round) {
        auto *environment = leveldb_create_default_env();
        assert(environment && environment->is_default && environment->rep == leveldb::Env::Default());
        assert(!xl_leveldb_env_memory(environment));
        assert(!environment->is_default && environment->rep != leveldb::Env::Default());
        void *error = xl_leveldb_env_memory(environment);
        assert(xl_leveldb_status_code(error) == invalid_argument);
        xl_leveldb_status_dispose(error);
        char *test_dir = leveldb_env_get_test_directory(environment);
        assert(test_dir && dir == test_dir);
        leveldb_free(test_dir);

        // Open a previously absent file twice through the virtual Env used by
        // database code. Both append operations must update the same file.
        const auto log_path = dir + "/append";
        for (const char *piece : {"first", "second"}) {
            leveldb::WritableFile *output = nullptr;
            assert(environment->rep->NewAppendableFile(log_path, &output).ok() && output);
            assert(output->Append(piece).ok() && output->Close().ok());
            delete output;
        }
        assert(environment->rep->RenameFile(log_path, log_path).ok());
        std::string joined;
        assert(leveldb::ReadFileToString(environment->rep, log_path, &joined).ok());
        assert(joined == "firstsecond");
        assert(environment->rep->RemoveFile(log_path).ok());

        std::string name = dir + "/file";
        std::string data(102400, 'x');
        data[8192] = '\0';
        assert(!xl_leveldb_env_write_file_in(environment, name.c_str(), data.data(), data.size()));
        assert(!reference->FileExists(name));
        assert(!xl_leveldb_env_rename_in(environment, name.c_str(), name.c_str()));
        std::string content;
        assert(leveldb::ReadFileToString(environment->rep, name, &content).ok() && content == data);
        void *file = nullptr;
        xl_leveldb_sst_random_in(environment, name.c_str(), &file, &error);
        assert(file && !error);
        assert(!xl_leveldb_env_remove_file_in(environment, name.c_str()));
        assert(!xl_leveldb_env_exists_in(environment, name.c_str()));

        auto *options = leveldb_options_create();
        leveldb_options_set_create_if_missing(options, 1);
        leveldb_options_set_env(options, environment);
        std::string db_path = dir + "/temporary";
        char *failure = nullptr;
        auto *db = leveldb_open(options, db_path.c_str(), &failure);
        assert(db && !failure);
        leveldb_close(db);
        assert(environment->rep->FileExists(db_path + "/CURRENT"));
        assert(!reference->FileExists(db_path + "/CURRENT"));
        leveldb_destroy_db(options, db_path.c_str(), &failure);
        assert(!failure);
        leveldb_options_destroy(options);
        leveldb_env_destroy(environment);

        void *read = nullptr;
        size_t length = 0;
        xl_leveldb_sst_random_read(file, 0, data.size(), &read, &length, &error);
        assert(!error && read && std::string(static_cast<char *>(read), length) == data);
        xl_leveldb_sst_free(read);
        xl_leveldb_sst_random_drop(file);
    }
    std::puts("leveldb native memory environment lifetime ok");
}

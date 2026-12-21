#pragma once

// Linux 9.11.2 exposes compaction overrides only in C++. Use a temporary
// C options wrapper to adopt callback objects before sharing their owners.
#ifndef _WIN32
#include <rocksdb/options.h>
#include <rocksdb/version.h>
static_assert(ROCKSDB_MAJOR == 9 && ROCKSDB_MINOR == 11 && ROCKSDB_PATCH == 2,
              "Recheck the options wrapper against db/c.cc");
struct rocksdb_options_t { ROCKSDB_NAMESPACE::Options rep; };
#endif

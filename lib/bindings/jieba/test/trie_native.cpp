#include "allocation_failure.hpp"
#include "../native/jieba_binding.cpp"

// No C++ heap blocks from a discarded suffix may survive deletion or rollback.
// LocalVector's own C allocator is outside this counter.
int main()
{
    auto *owner = xl_jieba_trie_create();
    assert(owner && xl_jieba_trie_insert(owner, "A", "original", 1, "") == 1);
    assert(xl_jieba_trie_insert(owner, "AB", "sibling", 2, "") == 1);
    const size_t base = live_blocks;
    const char *key = "ACDEFGHIJKLMNOPQRSTUVWXYZ";
    size_t failures = 0;
    for (size_t i = 1; i < 512; ++i) {
        injected = false;
        fail_at = i;
        int status = xl_jieba_trie_insert(owner, key, "target", 3, "");
        fail_at = 0;
        if (!injected) {
            assert(status == 1 && live_blocks > base);
            assert(xl_jieba_trie_delete(owner, key) == 1);
            assert(live_blocks == base);
            break;
        }
        assert(status == -1 && owner->entries.size() == 2 && live_blocks == base);
        void *entry = nullptr;
        assert(xl_jieba_trie_lookup(owner, key, &entry) == 1 && !entry);
        assert(xl_jieba_trie_lookup(owner, "AB", &entry) == 1 && entry);
        ++failures;
    }
    assert(failures > 50 && failures < 511);

    // The pinned decoder maps these two bytes to the same rune as "A".
    const char *alias = "\xC1\x81";
    assert(xl_jieba_trie_insert(owner, alias, "updated", 4, "") == 1);
    assert(owner->entries.size() == 2);
    void *entry = nullptr;
    assert(xl_jieba_trie_lookup(owner, "A", &entry) == 1 && entry);
    assert(static_cast<TrieEntry *>(entry)->text == "updated");
    assert(xl_jieba_trie_delete(owner, "A") == 1);
    assert(xl_jieba_trie_delete(owner, alias) == 0);
    assert(xl_jieba_trie_lookup(owner, "AB", &entry) == 1 && entry);

    fail_at = 1;
    xl_jieba_trie_close(owner);
    assert(fail_at == 1);
    fail_at = 0;
    std::cout << "Jieba trie pruning, aliases and " << failures << " allocation failures ok\n";
}

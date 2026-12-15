// Trie values may have different spellings from their keys. Keep each
// DictUnit alive at a stable address until replacement, deletion or close.
struct TrieEntry : cppjieba::DictUnit {
    std::string text;
};

struct UserTrie {
    std::unordered_map<std::string, std::unique_ptr<TrieEntry>> entries;
    cppjieba::Trie trie{{}, {}};
};

XL_EXPORT UserTrie *xl_jieba_trie_create() { return new_handle<UserTrie>(); }
XL_EXPORT void xl_jieba_trie_close(UserTrie *owner) { delete owner; }

XL_EXPORT int xl_jieba_trie_insert(UserTrie *owner, const char *key, const char *text,
                                    double weight, const char *tag)
{
    return change_dictionary([&] {
        auto entry = std::make_unique<TrieEntry>();
        cppjieba::Unicode runes;
        if (!cppjieba::DecodeUTF8RunesInString(key, runes) || runes.empty() ||
            !cppjieba::DecodeUTF8RunesInString(text, entry->word)) return 0;
        entry->text = text;
        entry->weight = weight;
        entry->tag = tag;
        auto slot = owner->entries.try_emplace(key);
        try {
            owner->trie.InsertNode(runes, entry.get());
        } catch (...) {
            if (slot.second) owner->entries.erase(slot.first);
            throw;
        }
        slot.first->second = std::move(entry);
        return 1;
    });
}

XL_EXPORT int xl_jieba_trie_delete(UserTrie *owner, const char *key)
{
    return change_dictionary([&] {
        auto slot = owner->entries.find(key);
        if (slot == owner->entries.end()) return 0;
        cppjieba::Unicode runes;
        if (!cppjieba::DecodeUTF8RunesInString(key, runes)) return -1;
        owner->trie.DeleteNode(runes, slot->second.get());
        owner->entries.erase(slot);
        return 1;
    });
}

XL_EXPORT int xl_jieba_trie_lookup(const UserTrie *owner, const char *key, void **out)
{
    return trie_lookup(&owner->trie, key, out);
}

XL_EXPORT WordGraph *xl_jieba_trie_graph(const UserTrie *owner, const char *text, size_t limit)
{
    return trie_graph(&owner->trie, text, limit);
}

XL_EXPORT const char *xl_jieba_trie_text(const cppjieba::DictUnit *item)
{
    return static_cast<const TrieEntry *>(item)->text.c_str();
}

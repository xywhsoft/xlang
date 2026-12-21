// Trie values may have different spellings from their keys. Keep each
// DictUnit alive at a stable address until replacement, deletion or close.
struct TrieEntry : cppjieba::DictUnit {
    std::string text;
};

struct UserTrie {
    // The SDK identifies keys by decoded runes, even when its permissive
    // decoder accepts multiple byte sequences for the same key.
    using Key = std::vector<cppjieba::Rune>;
    std::map<Key, std::unique_ptr<TrieEntry>> entries;
    cppjieba::Trie trie{{}, {}};
};

XL_EXPORT UserTrie *xl_jieba_trie_create() { return new_handle<UserTrie>(); }
XL_EXPORT void xl_jieba_trie_close(UserTrie *owner) { delete owner; }

XL_EXPORT int xl_jieba_trie_insert_view(void *handle, xstrview key_view, xstrview text_view, double weight, xstrview tag_view)
{
    auto owner = static_cast<UserTrie *>(handle);
    return change_dictionary([&] {
        auto key = counted_text(key_view);
        auto text = counted_text(text_view);
        auto tag = counted_text(tag_view);
        auto entry = std::make_unique<TrieEntry>();
        cppjieba::Unicode runes;
        if (!cppjieba::DecodeUTF8RunesInString(key, runes) || runes.empty() ||
            !cppjieba::DecodeUTF8RunesInString(text, entry->word)) return 0;
        entry->text = text;
        entry->weight = weight;
        entry->tag = tag;
        auto slot = owner->entries.try_emplace(UserTrie::Key(runes.begin(), runes.end()));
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

XL_EXPORT int xl_jieba_trie_insert(UserTrie *owner, const char *key, const char *text,
                                    double weight, const char *tag)
{
    return xl_jieba_trie_insert_view(legacy_handle(owner), legacy_text(key), legacy_text(text), weight, legacy_text(tag));
}

XL_EXPORT int xl_jieba_trie_delete_view(void *handle, xstrview key_view)
{
    auto owner = static_cast<UserTrie *>(handle);
    return change_dictionary([&] {
        auto key = counted_text(key_view);
        cppjieba::Unicode runes;
        if (!cppjieba::DecodeUTF8RunesInString(key, runes) || runes.empty()) return 0;
        auto slot = owner->entries.find(UserTrie::Key(runes.begin(), runes.end()));
        if (slot == owner->entries.end()) return 0;
        owner->trie.DeleteNode(runes, slot->second.get());
        owner->entries.erase(slot);
        return 1;
    });
}

XL_EXPORT int xl_jieba_trie_delete(UserTrie *owner, const char *key)
{
    return xl_jieba_trie_delete_view(legacy_handle(owner), legacy_text(key));
}

XL_EXPORT int xl_jieba_trie_lookup_view(void *handle, xstrview key_view, void **out)
{
    auto owner = static_cast<const UserTrie *>(handle);
    return trie_lookup(&owner->trie, key_view, out);
}

XL_EXPORT int xl_jieba_trie_lookup(const UserTrie *owner, const char *key, void **out)
{
    return xl_jieba_trie_lookup_view(legacy_handle(owner), legacy_text(key), out);
}

XL_EXPORT void *xl_jieba_trie_graph_view(void *handle, xstrview text_view, size_t limit)
{
    auto owner = static_cast<const UserTrie *>(handle);
    return trie_graph(&owner->trie, text_view, limit);
}

XL_EXPORT WordGraph *xl_jieba_trie_graph(const UserTrie *owner, const char *text, size_t limit)
{
    return static_cast<WordGraph *>(xl_jieba_trie_graph_view(legacy_handle(owner), legacy_text(text), limit));
}

XL_EXPORT xstrview xl_jieba_trie_text_view(void *handle)
{
    auto item = static_cast<const cppjieba::DictUnit *>(handle);
    const auto &value = static_cast<const TrieEntry *>(item)->text;
    return {value.data(), value.size()};
}

XL_EXPORT const char *xl_jieba_trie_text(const cppjieba::DictUnit *item)
{
    return static_cast<const TrieEntry *>(item)->text.c_str();
}

#pragma once

#include <concepts>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>

template <typename T>
concept Hashable = requires(T a) {
    { std::hash<T>{}(a) } -> std::convertible_to<std::size_t>;
};

namespace dir
{

namespace detail
{
// Remembers id -> name lookups so the same owner/group is resolved once per
// process, not once per file. The name is held as a shared_ptr<const string>,
// so every entry with the same id points at one copy. Works for both uid_t
// and gid_t; the getter returns nullopt for ids with no passwd/group entry,
// and such misses are cached as null too.
template <Hashable Key, typename Getter> class NameCache
{
  public:
    explicit NameCache(Getter getter) : fGetter(std::move(getter)) {}

    std::shared_ptr<const std::string> get(Key key)
    {
        if (auto it = fMap.find(key); it != fMap.end())
            return it->second;
        // miss, read it from the getter.
        std::shared_ptr<const std::string> value;
        if (auto name = fGetter(key))
            value = std::make_shared<const std::string>(std::move(*name));
        fMap.emplace(key, value);
        return value;
    }

    void reset() { fMap.clear(); }

  private:
    Getter fGetter;
    std::unordered_map<Key, std::shared_ptr<const std::string>> fMap;
};

// Builds a NameCache for Key with the getter's type deduced.
template <typename Key, typename Getter> auto make_name_cache(Getter &&getter)
{
    return NameCache<Key, std::remove_cvref_t<Getter>>(std::forward<Getter>(getter));
}
} // namespace detail

} // namespace dir

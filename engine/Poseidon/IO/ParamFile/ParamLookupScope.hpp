#pragma once

#include <memory>
#include <cstddef>
#include <Poseidon/Foundation/Strings/RString.hpp>

namespace Poseidon
{
class ParamClass;
class ParamEntry;

// The indexed classes may append entries, but must keep existing entry names and order.
class ParamLookupScope
{
    friend class ParamClass;
    friend class ParamFile;

    struct Index;
    static thread_local Index* _current;

    std::unique_ptr<Index> _index;
    static void Invalidate(const ParamClass* owner);

  public:
    ParamLookupScope();
    explicit ParamLookupScope(const ParamClass& immutableConfig);
    ~ParamLookupScope();
    ParamLookupScope(const ParamLookupScope&) = delete;
    ParamLookupScope& operator=(const ParamLookupScope&) = delete;

    class Fields
    {
        friend class ParamLookupScope;

        struct Names;
        std::shared_ptr<const Names> _names;

      public:
        Fields(const char* const* names, size_t count);
        bool Resolve(const ParamEntry& source, const ParamEntry** target, size_t count) const;
        const ParamEntry* const* ResolveShared(const ParamEntry& source) const;
    };

    static RStringB InternString(const char* text);
};
} // namespace Poseidon

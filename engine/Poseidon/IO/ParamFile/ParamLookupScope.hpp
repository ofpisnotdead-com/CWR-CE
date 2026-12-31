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
    ~ParamLookupScope();
    ParamLookupScope(const ParamLookupScope&) = delete;
    ParamLookupScope& operator=(const ParamLookupScope&) = delete;
};
} // namespace Poseidon

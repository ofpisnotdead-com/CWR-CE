#pragma once

#include <memory>

#include <Poseidon/Foundation/Containers/Array.hpp>
#include <Poseidon/IO/ParamFileExt.hpp>

namespace Poseidon
{
struct ExtSoundInfo
{
    RStringB name;
    AutoArray<SoundPars> pars;
};

struct EnvironmentSoundSet : RefCount
{
    AutoArray<ExtSoundInfo> entries;

    const ExtSoundInfo* Find(const RStringB& name) const;
};

class EnvironmentSoundScope
{
    struct Cache;
    static thread_local Cache* _current;

    std::unique_ptr<Cache> _cache;

  public:
    explicit EnvironmentSoundScope(const ParamFile& config);
    ~EnvironmentSoundScope();
    EnvironmentSoundScope(const EnvironmentSoundScope&) = delete;
    EnvironmentSoundScope& operator=(const EnvironmentSoundScope&) = delete;

    static Ref<const EnvironmentSoundSet> Load(const ParamEntry& entry);
};
} // namespace Poseidon

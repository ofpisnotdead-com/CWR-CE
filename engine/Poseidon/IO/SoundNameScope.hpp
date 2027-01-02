#pragma once

#include <memory>
#include <Poseidon/Foundation/Strings/RString.hpp>

namespace Poseidon
{

class SoundNameScope
{
    friend RString GetSoundName(RString baseName);

    struct Cache;
    static thread_local Cache* _current;
    std::unique_ptr<Cache> _cache;

  public:
    SoundNameScope();
    ~SoundNameScope();
    SoundNameScope(const SoundNameScope&) = delete;
    SoundNameScope& operator=(const SoundNameScope&) = delete;
};

} // namespace Poseidon

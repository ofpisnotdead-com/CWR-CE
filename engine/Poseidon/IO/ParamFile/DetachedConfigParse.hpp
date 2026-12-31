#pragma once

#include <Poseidon/Foundation/Framework/AppFrame.hpp>

namespace Poseidon
{
class DetachedConfigParse
{
    static thread_local bool _active;

  public:
    struct NeedsMainThread
    {
    };

    DetachedConfigParse() { _active = true; }
    ~DetachedConfigParse() { _active = false; }

    static void RequireMainThread()
    {
        if (_active)
            throw NeedsMainThread{};
    }
};

template <typename... Args>
void ReportConfigError(const char* format, Args... args)
{
    DetachedConfigParse::RequireMainThread();
    Poseidon::Foundation::ErrorMessage(format, args...);
}

template <typename... Args>
void ReportConfigError(ErrorMessageLevel level, const char* format, Args... args)
{
    DetachedConfigParse::RequireMainThread();
    Poseidon::Foundation::ErrorMessage(level, format, args...);
}

} // namespace Poseidon

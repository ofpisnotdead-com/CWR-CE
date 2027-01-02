#pragma once

#include <functional>
#include <string>
#include <string_view>

namespace Poseidon::Foundation
{
template <class Range, class Projection>
std::string JoinStrings(const Range& values, std::string_view separator, Projection project)
{
    std::string joined;
    bool first = true;
    for (const auto& value : values)
    {
        if (!first)
            joined += separator;
        joined += std::invoke(project, value);
        first = false;
    }
    return joined;
}

template <class Range>
std::string JoinStrings(const Range& values, std::string_view separator)
{
    return JoinStrings(values, separator, [](const auto& value) -> const auto& { return value; });
}
} // namespace Poseidon::Foundation

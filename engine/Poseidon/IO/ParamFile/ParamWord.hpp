#pragma once

#include <Poseidon/IO/Streams/QStream.hpp>
#include <cctype>
#include <cstring>
#include <optional>

namespace Poseidon
{

template <char... Terminators>
std::optional<bool> ReadConfigWord(char* buffer, int capacity, QIStream& input, bool* quoted = nullptr)
{
    if (input.fail() || !input.rest())
        return std::nullopt;

    const auto* bytes = reinterpret_cast<const unsigned char*>(input.act());
    const int size = input.rest();
    int start = 0;
    while (start < size && std::isspace(bytes[start]))
        ++start;

    const auto terminates = [](unsigned char ch) { return ((ch == Terminators) || ...); };
    const bool isQuoted = start < size && bytes[start] == '"';
    start += isQuoted;
    int end = start;
    if (isQuoted)
    {
        while (end < size && bytes[end] != '"' && bytes[end] != '\n' && bytes[end] != '\r')
            ++end;
        if (end == size || bytes[end] != '"' || (end + 1 < size && bytes[end + 1] == '"'))
            return std::nullopt;
    }
    else
    {
        while (end < size && bytes[end] && bytes[end] != '\n' && bytes[end] != '\r' && !terminates(bytes[end]))
            ++end;
        if (end == size || !terminates(bytes[end]))
            return std::nullopt;
    }
    if (end - start >= capacity)
        return std::nullopt;

    int trimmed = end;
    if (!isQuoted)
    {
        while (trimmed > start && std::isspace(bytes[trimmed - 1]))
            --trimmed;
    }
    const int length = trimmed - start;
    std::memcpy(buffer, bytes + start, length);
    buffer[length] = 0;
    if (quoted)
        *quoted = isQuoted;
    input.seekg(end + isQuoted, QIOS::cur);
    if (!input.rest())
        input.get();
    return isQuoted || length > 0;
}

} // namespace Poseidon

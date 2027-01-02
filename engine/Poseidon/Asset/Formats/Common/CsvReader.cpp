#include <Poseidon/Asset/Formats/Common/CsvReader.hpp>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <utility>

namespace Poseidon::Asset::Formats
{

std::string CsvReadCell(QIStream& stream)
{
    if (stream.rest() <= 0)
    {
        stream.get();
        return {};
    }

    const char* source = stream.act();
    const char* limit = source + stream.rest();
    const auto isDelimiter = [](char ch) { return ch == ',' || ch == '\r' || ch == '\n'; };
    const char* start = source;
    while (start != limit && !isDelimiter(*start) && std::isspace(static_cast<unsigned char>(*start)))
        ++start;

    const bool quoted = start != limit && *start == '"';
    start += quoted;
    const char* end = start;
    std::string result;
    if (quoted)
    {
        for (;;)
        {
            const auto* close = static_cast<const char*>(std::memchr(start, '"', limit - start));
            if (!close || close + 1 == limit || close[1] != '"')
            {
                end = close ? close : limit;
                break;
            }
            result.append(start, static_cast<size_t>(close + 1 - start));
            start = close + 2;
        }
    }
    else
    {
        while (end != limit && !isDelimiter(*end))
            ++end;
    }

    const char* after = end + (quoted && end != limit);
    const int consumed = static_cast<int>(after - source);
    if (stream.fail())
    {
        for (int i = 0; i < consumed; ++i)
            stream.get();
    }
    else
    {
        stream.seekg(consumed, QIOS::cur);
    }
    if (after == limit)
        stream.get();
    result.append(start, static_cast<size_t>(end - start));
    return result;
}

bool CsvReadRow(QIStream& stream, std::vector<std::string>& row)
{
    row.clear();

    if (stream.eof())
        return false;

    int c = stream.get();
    if (c == EOF)
        return false;
    stream.unget();

    row.push_back(CsvReadCell(stream));

    while (true)
    {
        c = stream.get();
        if (c == EOF || c == '\r' || c == '\n')
            break;
        if (c == ',')
            row.push_back(CsvReadCell(stream));
    }

    // Consume CRLF pair
    if (c == '\r')
    {
        int next = stream.get();
        if (next != '\n' && next != EOF)
            stream.unget();
    }

    return true;
}

std::vector<std::vector<std::string>> CsvReadAll(QIStream& stream)
{
    std::vector<std::vector<std::string>> result;
    std::vector<std::string> row;
    while (CsvReadRow(stream, row))
        result.push_back(std::move(row));
    return result;
}

} // namespace Poseidon::Asset::Formats

#include <catch2/catch_test_macros.hpp>
#include <Poseidon/Asset/Formats/Common/CsvReader.hpp>
#include <Poseidon/IO/Streams/QStream.hpp>
#include <cstring>

TEST_CASE("CsvReadAll reads all rows", "[csv]")
{
    const char* data = "1,2,3\n4,5,6\n";
    QIStream stream(data, static_cast<int>(strlen(data)));
    auto rows = Poseidon::Asset::Formats::CsvReadAll(stream);
    REQUIRE(rows.size() == 2);
    CHECK(rows[0][0] == "1");
    CHECK(rows[0][2] == "3");
    CHECK(rows[1][0] == "4");
    CHECK(rows[1][2] == "6");
}

TEST_CASE("CsvReadAll returns empty for empty input", "[csv]")
{
    const char* data = "";
    QIStream stream(data, 0);
    auto rows = Poseidon::Asset::Formats::CsvReadAll(stream);
    CHECK(rows.empty());
}

TEST_CASE("CsvReadAll includes header row", "[csv]")
{
    const char* data = "name,value\nfoo,42\n";
    QIStream stream(data, static_cast<int>(strlen(data)));
    auto rows = Poseidon::Asset::Formats::CsvReadAll(stream);
    REQUIRE(rows.size() == 2);
    CHECK(rows[0][0] == "name");
    CHECK(rows[1][0] == "foo");
}

TEST_CASE("CSV cells retain escaped quotes and leave delimiters unread", "[csv]")
{
    const char data[] = "  \"one\"\"two\r\nthree\", tail  ,\"end\"";
    QIStream stream(data, sizeof(data) - 1);
    using Poseidon::Asset::Formats::CsvReadCell;

    CHECK(CsvReadCell(stream) == "one\"two\r\nthree");
    CHECK(stream.get() == ',');
    CHECK(CsvReadCell(stream) == "tail  ");
    CHECK(stream.get() == ',');
    CHECK(CsvReadCell(stream) == "end");
    CHECK(stream.eof());
}

TEST_CASE("CSV cells preserve stream errors and consume unterminated quotes", "[csv]")
{
    const char data[] = ",\"unfinished";
    QIStream stream(data, sizeof(data) - 1);
    stream.seekg(-1, QIOS::beg);
    REQUIRE(stream.fail());
    using Poseidon::Asset::Formats::CsvReadCell;

    CHECK(CsvReadCell(stream).empty());
    CHECK(stream.get() == ',');
    CHECK(CsvReadCell(stream) == "unfinished");
    CHECK(stream.eof());
    CHECK(stream.fail());
}

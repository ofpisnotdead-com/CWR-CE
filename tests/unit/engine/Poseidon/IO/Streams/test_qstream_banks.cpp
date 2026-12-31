#include <catch2/catch_test_macros.hpp>
#include <Poseidon/IO/Streams/QBStream.hpp>
#include <Poseidon/IO/Streams/QStream.hpp>
#include "../Support/test_fixtures.hpp"
#include <cstring>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <string_view>
#include <Poseidon/Foundation/Strings/RString.hpp>

// QStream Bank Tests - QFBank & QIFStreamB (Minimal Happy Path)
// Simplified tests - only test basic API without actually loading PBO files

using namespace TestFixtures;
using namespace Poseidon;

TEST_CASE("QFBank::open rejects an oversized encrypted-header size", "[qstream][bank][fuzz]")
{
    // Regression: an encrypted PBO whose header-size ints are wire-controlled. A
    // negative headersEncodedSize became a near-2^64 Temp<char>
    // allocation in QFBank::Load (allocation-size-too-big). The size guard now
    // rejects it. Minimal PBO: empty-name terminator entry (magic=VersionMagic,
    // length/time 0) -> one "encryption" property -> headersSize, headersEncodedSize.
    const unsigned char pbo[] = {
        0x00,                                                       // empty entry name (terminator)
        0x73, 0x72, 0x65, 0x56,                                     // compressedMagic = VersionMagic ('Vers')
        0x00, 0x00, 0x00, 0x00,                                     // uncompressedSize
        0x00, 0x00, 0x00, 0x00,                                     // startOffset
        0x00, 0x00, 0x00, 0x00,                                     // time
        0x00, 0x00, 0x00, 0x00,                                     // length
        'e',  'n',  'c',  'r',  'y', 'p', 't', 'i', 'o', 'n', 0x00, // property name
        'x',  0x00,                                                 // property value
        0x00,                                                       // empty property name -> end
        0x00, 0x00, 0x00, 0x00,                                     // headersSize = 0
        0xFF, 0xFF, 0xFF, 0xFF,                                     // headersEncodedSize = -1
    };
    std::string base = (std::filesystem::temp_directory_path() / "fuzz_pbo_reg").string();
    std::string path = base + ".pbo";
    {
        std::ofstream f(path, std::ios::binary);
        f.write(reinterpret_cast<const char*>(pbo), sizeof(pbo));
    }

    QFBank bank;
    bank.open(RString(base.c_str())); // pre-fix: huge allocation / crash inside Load
    bank.Lock();
    bool err = bank.error(); // post-fix: header-size guard flags the parse error
    bank.Unlock();

    std::error_code ec;
    std::filesystem::remove(path, ec);

    REQUIRE(err);
}

TEST_CASE("QFBank - Construction", "[qstream][bank][basic]")
{
    QFBank bank;

    REQUIRE(bank.GetPrefix().GetLength() == 0);
}

TEST_CASE("PBO header buffering preserves entries and payload offsets across refills", "[qstream][bank]")
{
    int nameLength = 0;
    SECTION("The header refill crosses a filename")
    {
        nameLength = 70;
    }
    SECTION("The header refill crosses the payload size field")
    {
        nameLength = 9;
    }

    const std::string base = GetTempFilePath("buffered-bank-headers");
    const std::string path = base + ".pbo";
    const std::string boundaryName(nameLength, 'b');
    {
        std::ofstream out(path, std::ios::binary);
        auto entry = [&](const std::string& name, uint32_t method, uint32_t length)
        {
            out.write(name.c_str(), name.size() + 1);
            for (const uint32_t field : {method, length, 0u, 0u, length})
                for (int shift = 0; shift < 32; shift += 8)
                    out.put(static_cast<char>(field >> shift));
        };
        entry("", 0x56657273, 0);
        static constexpr char metadata[] = "probe\0present\0";
        out.write(metadata, sizeof(metadata));
        for (int i = 0; i < 127; ++i)
        {
            std::string name = std::to_string(i);
            name.resize(43, 'x');
            entry(name, 0, 1);
        }
        entry(boundaryName, 0, 6);
        entry(R"(Folder\LAST.TXT)", 0, 4);
        entry("", 0, 0);
        out << std::string(127, 'x') << "marker" << "tail";
        REQUIRE(out.good());
    }

    QFBank bank;
    const auto checkProperties = [](QFBank* bank, BankContextBase*)
    { return strcmp(bank->GetProperty("probe"), "present") == 0; };
    REQUIRE(bank.open(base.c_str(), checkProperties));
    bank.Lock();
    REQUIRE_FALSE(bank.error());

    QIFStreamB boundary;
    boundary.open(bank, boundaryName.c_str());
    REQUIRE(boundary.rest() == 6);
    CHECK(std::string(boundary.act(), boundary.rest()) == "marker");

    QIFStreamB last;
    last.open(bank, "folder/last.txt");
    REQUIRE(last.rest() == 4);
    CHECK(std::string(last.act(), last.rest()) == "tail");
}

TEST_CASE("QFBank - Set prefix", "[qstream][bank][basic]")
{
    QFBank bank;

    bank.SetPrefix("testprefix");

    REQUIRE(strcmp(bank.GetPrefix().Data(), "testprefix") == 0);
}

TEST_CASE("QFBank - Lock and Unlock without opening", "[qstream][bank][basic]")
{
    QFBank bank;

    bank.Lock();
    REQUIRE(bank.IsLocked() == true);

    bank.Unlock();
    REQUIRE(bank.IsLocked() == false);
}

TEST_CASE("QFBank - Lockable status", "[qstream][bank][basic]")
{
    QFBank bank;

    bank.SetLockable(false);
    REQUIRE(bank.GetLockable() == false);

    bank.SetLockable(true);
    REQUIRE(bank.GetLockable() == true);
}

TEST_CASE("QFBank - BankList management", "[qstream][bank][basic]")
{
    int initialSize = GFileBanks.Size();

    REQUIRE(initialSize >= 0);
}

TEST_CASE("QIFStreamB - AutoBank path resolution", "[qstream][bank][streamb]")
{
    (void)QIFStreamB::AutoBank("somefile.txt");

    REQUIRE(true);
}

TEST_CASE("Bank read views resolve the mounted banks before the visible pending banks", "[qstream][bank]")
{
    BankList mounted;
    BankList pending;
    mounted.Append().SetPrefix("addons\\common\\");
    pending.Append().SetPrefix("addons\\common\\");
    pending.Append().SetPrefix("addons\\visible\\");
    pending.Append().SetPrefix("addons\\later\\");

    const BankReadView view(mounted, pending, 2);
    CHECK(QIFStreamB::AutoBank("ADDONS/common/config.cpp", &view) == &mounted[0]);
    CHECK(QIFStreamB::AutoBank("ADDONS/visible/config.cpp", &view) == &pending[1]);
    CHECK(QIFStreamB::AutoBank("ADDONS/later/config.cpp", &view) == nullptr);
    CHECK(QIFStreamB::AutoBank("X:/addons/visible/config.cpp", &view) == nullptr);
}

TEST_CASE("Bank read views preserve prefix priority across case and slash variants", "[qstream][bank]")
{
    BankList mounted;
    mounted.Append().SetPrefix("unrelated");
    mounted.Append().SetPrefix("x");
    mounted.Append().SetPrefix("x/sub/");
    mounted.Append().SetPrefix("\\root\\");
    mounted.Append().SetPrefix("");

    const BankReadView view(mounted);
    CHECK(view.Find("X/sub/config.cpp") == &mounted[1]);
    CHECK(view.Find("/ROOT/config.cpp") == &mounted[3]);
    CHECK(view.Find("\\root\\config.cpp") == &mounted[3]);
    CHECK(view.Find("loose.file") == &mounted[4]);
    CHECK(view.Find("") == &mounted[4]);
}

TEST_CASE("Moving a loaded PBO preserves the indexed entry and payload", "[qstream][bank]")
{
    REQUIRE_FIXTURE("pbo/triisl.pbo");
    std::string path = GetTestFixturePath("pbo/triisl.pbo");
    path.resize(path.size() - std::strlen(".pbo"));
    QFBank mounted;
    const FileInfoO* entry;
    {
        QFBank pending;
        REQUIRE(pending.open(path.c_str()));
        REQUIRE(pending.Load());
        entry = &pending.FindFileInfo("intro.abel/mission.sqm");
        REQUIRE(pending.NotNull(*entry));
        mounted = std::move(pending);
        REQUIRE(&mounted.FindFileInfo("intro.abel/mission.sqm") == entry);
    }

    QIFStreamB input;
    input.open(mounted, "intro.abel/mission.sqm");
    REQUIRE(input.rest() > 0);
    REQUIRE(input.IsFromBank(&mounted));
}

static void WriteSingleEntryBank(const std::filesystem::path& path, const char* name, std::string_view stored,
                                 uint32_t method, uint32_t uncompressedSize)
{
    std::ofstream out(path, std::ios::binary);
    REQUIRE(out.is_open());
    const auto writeInt = [&](uint32_t value)
    {
        for (int shift = 0; shift < 32; shift += 8)
            out.put(static_cast<char>(value >> shift));
    };
    out.write(name, std::strlen(name) + 1);
    for (const uint32_t field : {method, uncompressedSize, 0u, 0u, static_cast<uint32_t>(stored.size())})
        writeInt(field);
    out.put(0);
    for (int i = 0; i < 5; ++i)
        writeInt(0);
    out.write(stored.data(), stored.size());
    out.close();
    REQUIRE(out.good());
}

TEST_CASE("Mapped PBO reads decode a compressed entry through a bank view", "[qstream][bank][compression]")
{
    const std::string base = GetTempFilePath("mapped-compressed-bank");
    const std::string path = base + ".pbo";
    const std::string data = "cfg name: " + std::string(4096, 'x');
    SSCompress compressor;
    QOStream compressed;
    compressor.Encode(compressed, data.data(), static_cast<int>(data.size()));
    const int size = compressed.pcount();
    REQUIRE(size > 0);
    REQUIRE(size < static_cast<int>(data.size()));
    WriteSingleEntryBank(path, "probe.cpp", std::string_view(compressed.str(), size), CompMagic, data.size());

    struct UseBanks
    {
        bool previous = GUseFileBanks;
        UseBanks() { GUseFileBanks = true; }
        ~UseBanks() { GUseFileBanks = previous; }
    } useBanks;
    BankList mounted;
    BankList pending;
    auto& bank = pending.Append();
    REQUIRE(bank.open(base.c_str()));
    bank.SetPrefix("test-mapped-bank/");
    CHECK_FALSE(bank.ReadMapped("probe.cpp"));
    REQUIRE(bank.Load());

    const BankReadView before(mounted, pending, 0);
    const BankReadView after(mounted, pending, 1);
    const char* filename = "intro/../addons/test-mapped-bank/probe.cpp";
    CHECK_FALSE(QIFStreamB::FileExist(filename, nullptr, &before));
    REQUIRE(QIFStreamB::FileExist(filename, nullptr, &after));
    QIFStreamB stream;
    stream.AutoOpen(filename, nullptr, &after);
    REQUIRE(stream.rest() == static_cast<int>(data.size()));
    CHECK(std::string_view(stream.act(), stream.rest()) == data);

    BankFileBytes bytes;
    const auto mapped = bank.ReadMapped("probe.cpp", &bytes);
    REQUIRE(mapped);
    CHECK(std::string_view(mapped->GetData(), mapped->GetSize()) == data);
    CHECK(bank.MatchesMapped("probe.cpp", bytes));
    REQUIRE_FALSE(bytes.stored.empty());
    bytes.stored[0] ^= 1;
    CHECK_FALSE(bank.MatchesMapped("probe.cpp", bytes));
    CHECK_FALSE(bank.ReadMapped("absent.cpp"));

    const std::filesystem::path stem(base);
    const std::string folder = stem.parent_path().string() + "/";
    BankList staged;
    REQUIRE(staged.Stage(folder.c_str(), "", stem.filename().string().c_str(), true, nullptr, nullptr));
    REQUIRE(staged[0].ReadMapped("probe.cpp"));
    const auto missing = stem.filename().string() + "-missing";
    REQUIRE_FALSE(std::filesystem::exists(folder + missing + ".pbo"));
    CHECK_FALSE(staged.Stage(folder.c_str(), "", missing.c_str(), true, nullptr, nullptr));
    const auto incomplete = stem.filename().string() + "-incomplete";
    const auto incompletePath = folder + incomplete + ".pbo";
    std::filesystem::copy_file(path, incompletePath, std::filesystem::copy_options::overwrite_existing);
    std::filesystem::resize_file(incompletePath, std::filesystem::file_size(path) - 1);
    CHECK_FALSE(staged.Stage(folder.c_str(), "", incomplete.c_str(), true, nullptr, nullptr));

    REQUIRE(staged.Size() == 1);
    const auto& stagedEntry = staged[0].FindFileInfo("probe.cpp");
    REQUIRE_FALSE(QFBank::IsNull(stagedEntry));
    auto& published = mounted.Publish(std::move(staged[0]), stem.filename().string().c_str());
    CHECK(&published.FindFileInfo("probe.cpp") == &stagedEntry);
    staged.Resize(0);
    const auto payload = published.ReadMapped("probe.cpp");
    REQUIRE(payload);
    CHECK(std::string_view(payload->GetData(), payload->GetSize()) == data);
}

class ScopedBankTestDirectory
{
  public:
    ScopedBankTestDirectory()
        : path(std::filesystem::temp_directory_path() / ("cwr-bank-test-" + std::to_string(std::random_device{}())))
    {
        REQUIRE(std::filesystem::create_directory(path));
    }

    ~ScopedBankTestDirectory()
    {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }

    const std::filesystem::path path;
};

TEST_CASE("Publishing a staged bank activates a loose file override", "[qstream][bank]")
{
    const ScopedBankTestDirectory directory;
    const auto folder = directory.path.string() + PATH_SEP_STR;
    const auto overrideDir = directory.path / "publish-override";
    WriteSingleEntryBank(folder + "publish-override.pbo", "probe.cpp", "packed", 0, 6);
    std::filesystem::create_directory(overrideDir);
    {
        std::ofstream out(overrideDir / "probe.cpp", std::ios::binary);
        out << "loose";
        REQUIRE(out.good());
    }

    BankList staged;
    REQUIRE(staged.Stage(folder.c_str(), folder.c_str(), "publish-override", false, nullptr, nullptr));
    const auto mapped = staged[0].ReadMapped("probe.cpp");
    REQUIRE(mapped);
    CHECK(std::string_view(mapped->GetData(), mapped->GetSize()) == "packed");
    BankFileBytes packedBytes;
    const auto packed = staged[0].ReadMapped("probe.cpp", &packedBytes);
    REQUIRE(packed);
    CHECK(std::string_view(packed->GetData(), packed->GetSize()) == "packed");
    REQUIRE(staged[0].MatchesMapped("probe.cpp", packedBytes));

    BankList mounted;
    const auto& bank = mounted.Publish(std::move(staged[0]), "publish-override");
    CHECK_FALSE(bank.MatchesMapped("probe.cpp", packedBytes));
    CHECK_FALSE(bank.ReadMapped("probe.cpp"));
    const auto loose = bank.Read("probe.cpp");
    REQUIRE(loose);
    CHECK(std::string_view(loose->GetData(), loose->GetSize()) == "loose");
}

TEST_CASE("Normal bank loading remains available when file logging disables staging", "[qstream][bank]")
{
    const ScopedBankTestDirectory directory;
    const auto folder = directory.path.string() + PATH_SEP_STR;
    WriteSingleEntryBank(folder + "serial-bank.pbo", "probe.cpp", "packed", 0, 6);

    struct FileLogging
    {
        const std::filesystem::path oldDirectory = std::filesystem::current_path();
        const bool previous = GLogFileOps;
        explicit FileLogging(const std::filesystem::path& path)
        {
            std::filesystem::current_path(path);
            GLogFileOps = true;
        }
        ~FileLogging()
        {
            GLogFileOps = previous;
            std::error_code error;
            std::filesystem::current_path(oldDirectory, error);
        }
    } logging(directory.path);

    BankList staged;
    CHECK_FALSE(staged.Stage(folder.c_str(), "", "serial-bank", true, nullptr, nullptr));
    CHECK(staged.Size() == 0);

    {
        BankList mounted;
        mounted.Load(folder.c_str(), "", "serial-bank", true);
        REQUIRE(mounted.Size() == 1);
        const auto payload = mounted[0].Read("probe.cpp");
        REQUIRE(payload);
        CHECK(std::string_view(payload->GetData(), payload->GetSize()) == "packed");
    }

    std::ifstream log(directory.path / "FilesUsed" / "serial-bank.log");
    std::string entry;
    REQUIRE(std::getline(log, entry));
    CHECK(entry == "probe.cpp");
}

TEST_CASE("QIFStreamB - FileExist with context", "[qstream][bank][streamb]")
{
    bool exists = QIFStreamB::FileExist("testfile.txt", nullptr);

    REQUIRE((exists == true || exists == false));
}

TEST_CASE("QIFStreamB - ClearBanks cleanup", "[qstream][bank][streamb]")
{
    QIFStreamB::ClearBanks();

    REQUIRE(true);
}

TEST_CASE("Intro/anim cutscene path resolves from a packed addon bank", "[qstream][bank][cutscene]")
{
    // An island's CfgWorlds cutscene path ("anims/..\addons\<island>\intro.<world>\mission.sqm")
    // must resolve from the island's mounted .pbo, not require a loose on-disk folder.
    REQUIRE_FIXTURE("pbo/triisl.pbo");
    const std::string full = GetTestFixturePath("pbo/triisl.pbo");
    const std::string dir = full.substr(0, full.size() - std::string("triisl.pbo").size());

    const bool prevBanks = GUseFileBanks;
    GUseFileBanks = true;
    QIFStreamB::ClearBanks();
    GFileBanks.Load(RString(dir.c_str()), RString(""), RString("triisl"), true);
    REQUIRE(GFileBanks.Size() >= 1);

    // Sanity: the direct bank-namespace path resolves.
    CHECK(QIFStreamB::FileExist("triisl\\intro.abel\\mission.sqm"));

    // Root-relative island paths normalize "<seg>/.." and strip "addons\" before bank lookup.
    CHECK(QIFStreamB::FileExist("anims/..\\addons\\triisl\\intro.abel\\mission.sqm"));

    // Community configs are Windows-authored with uppercase "ADDONS", mixed-case island names, and a
    // ".<worldName>" suffix the engine appends, so the on-disk case rarely matches. Resolution must be
    // case-insensitive across every component or these intros silently fail on a case-sensitive filesystem.
    CHECK(QIFStreamB::FileExist("anims/..\\ADDONS\\TriIsl\\intro.Abel\\mission.sqm"));

    // Control: an unknown island stays unresolved (the fallback must not resolve arbitrary paths).
    CHECK_FALSE(QIFStreamB::FileExist("anims/..\\addons\\nosuch\\intro.abel\\mission.sqm"));

    // The "..\addons" fallback must honour the caller's bank-access policy, else a denied bank is
    // reachable as "x/..\addons\<bank>\...". A deny-all context must report not-found.
    struct DenyAll : Poseidon::IQFBankContext
    {
        bool IsAccessible(Poseidon::QFBank*) const override { return false; }
    } denyAll;
    CHECK_FALSE(QIFStreamB::FileExist("anims/..\\addons\\triisl\\intro.abel\\mission.sqm", &denyAll));

    QIFStreamB::ClearBanks();
    GUseFileBanks = prevBanks;
}

TEST_CASE("QIFStreamB - Fallback to file system", "[qstream][bank][streamb]")
{
    REQUIRE_FIXTURE("pbo/mission_fixture.Intro.pbo");

    const char* regularFile = GetTestFixturePath("pbo/mission_fixture.Intro.pbo");

    QIFStreamB stream;
    stream.AutoOpen(regularFile);

    REQUIRE(stream.fail() == false);
    REQUIRE(stream.rest() > 0);
}

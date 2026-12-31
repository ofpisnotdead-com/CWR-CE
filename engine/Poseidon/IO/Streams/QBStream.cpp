#include <Poseidon/IO/Streams/QBStream.hpp>
#include <Poseidon/Core/ModSystem.hpp>
#ifndef _WIN32
#include <climits>
#include <dirent.h>
#endif
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <string>
#include <utility>
#include <vector>
#include <Poseidon/Foundation/Containers/Array.hpp>
#include <Poseidon/Foundation/Framework/AppFrame.hpp>
#include <Poseidon/Foundation/Framework/DebugLog.hpp>
#include <Poseidon/Foundation/Framework/Log.hpp>
#include <Poseidon/Foundation/Types/Memtype.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#endif
#include <Poseidon/Foundation/Strings/Bstring.hpp>
#include <Poseidon/Foundation/platform.hpp>
#include <Poseidon/Foundation/Common/Filenames.hpp>

#include <Poseidon/Foundation/Common/Win.h>
#include <Poseidon/IO/Filesystem/FileOps.hpp>
#include <Poseidon/IO/Filesystem/DirScanner.hpp>
#include <Poseidon/IO/Streams/FileAccessPolicy.hpp>

#if MT_SAFE
#define EXCLUSIVE() ScopeLockSection lock(_lock)
#else
#define EXCLUSIVE()
#endif

namespace Poseidon
{
namespace
{
bool EqualPathComponent(const std::string& a, const char* b, size_t bLen)
{
    if (a.size() != bLen)
        return false;
    for (size_t i = 0; i < bLen; ++i)
    {
        if (tolower(static_cast<unsigned char>(a[i])) != tolower(static_cast<unsigned char>(b[i])))
            return false;
    }
    return true;
}

const char* LastPathComponent(const char* path)
{
    const char* last = path;
    for (const char* p = path; *p; ++p)
    {
        if (*p == '/' || *p == '\\')
            last = p + 1;
    }
    return last;
}

struct ModRootAliasContext
{
    const char* prefix;
    size_t prefixLen;
    const char* rest;
    std::string resolved;
};

bool ResolveModRootAliasCallback(RStringB dir, void* opaque)
{
    if (dir.GetLength() == 0)
        return false;

    auto* context = static_cast<ModRootAliasContext*>(opaque);
    if (!EqualPathComponent(LastPathComponent(dir), context->prefix, context->prefixLen))
        return false;

    std::string candidate = (const char*)dir;
    if (!candidate.empty() && candidate.back() != '/' && candidate.back() != '\\')
        candidate += "/";
    candidate += context->rest;
    if (!QIFStream::FileExists(candidate.c_str()))
        return false;

    context->resolved = std::move(candidate);
    return true;
}

std::string ResolveModRootAlias(const char* name)
{
    if (!name || !*name || name[1] == ':' || *name == '/' || *name == '\\')
        return {};

    const char* separator = strpbrk(name, "/\\");
    if (!separator)
        return {};

    ModRootAliasContext context;
    context.prefix = name;
    context.prefixLen = separator - name;
    context.rest = separator + 1;
    if (context.prefixLen == 0 || !*context.rest)
        return {};

    ModSystem::EnumDirectories(ResolveModRootAliasCallback, &context);
    return context.resolved;
}

struct ModOverrideContext
{
    std::string rel;
    std::string resolved;
};

bool ResolveModOverrideCallback(RStringB dir, void* opaque)
{
    if (dir.GetLength() == 0)
        return false; // base game: served by the normal loose open, not treated as an override

    auto* context = static_cast<ModOverrideContext*>(opaque);
    std::string candidate = (const char*)dir;
    if (!candidate.empty() && candidate.back() != '/' && candidate.back() != '\\')
        candidate += "/";
    candidate += context->rel;
    if (!QIFStream::FileExists(candidate.c_str()))
        return false;

    context->resolved = std::move(candidate);
    return true;
}

// Collapse "<seg>/.." pairs into a backslash-joined path. Empty when the name holds no "..",
// or when a ".." would climb above the first component.
std::string CollapseParentDirs(const char* name)
{
    if (!name || !strstr(name, ".."))
        return {};

    std::vector<std::string> parts;
    for (const char* p = name; *p;)
    {
        const char* sep = strpbrk(p, "/\\");
        std::string comp = sep ? std::string(p, sep - p) : std::string(p);
        if (comp == "..")
        {
            if (parts.empty())
                return {};
            parts.pop_back();
        }
        else if (!comp.empty() && comp != ".")
        {
            parts.push_back(std::move(comp));
        }
        if (!sep)
            break;
        p = sep + 1;
    }

    std::string out;
    for (const std::string& part : parts)
    {
        if (!out.empty())
            out += '\\';
        out += part;
    }
    return out;
}

// Strip a leading "addons" off a collapsed path so a root-relative intro path
// ("anims/..\addons\<island>\intro.<world>\...") maps into island <island>'s bank; "" otherwise.
std::string NormalizeAddonBankPath(const char* name)
{
    const std::string collapsed = CollapseParentDirs(name);
    const size_t sep = collapsed.find('\\');
    if (sep == std::string::npos || !EqualPathComponent(collapsed.substr(0, sep), "addons", 6))
        return {};

    return collapsed.substr(sep + 1);
}
} // namespace

std::string ResolveModOverride(const char* relPath)
{
    if (!relPath || !*relPath)
        return {};

    ModOverrideContext context;
    context.rel = relPath;
    for (char& c : context.rel)
        if (c == '\\')
            c = '/';

    ModSystem::EnumDirectories(ResolveModOverrideCallback, &context);
    return context.resolved;
}

QFBank::QFBank()
{
    EXCLUSIVE();
    _openBeforeOpenCallback = nullptr;
    _pos = _wantPos = 0;
    _handle = nullptr;
    _handleOverlapped = nullptr;
    _serialize = false;
    _error = true; // no open called yet
    _locked = true;
    _lockable = false;
}

#define BEG_SERIALIZE                \
    {                                \
        PoseidonAssert(!_serialize); \
        _serialize = true;           \
    }
#define END_SERIALIZE               \
    {                               \
        PoseidonAssert(_serialize); \
        _serialize = false;         \
    }

} // namespace Poseidon

#include <Poseidon/IO/Streams/FileMapping.hpp>

#ifdef _WIN32
#include <Poseidon/IO/Streams/FileOverlapped.hpp>
#endif

namespace Poseidon
{

namespace
{
class BankHeaderReader
{
    HANDLE _file;
    char _buffer[8192];
    DWORD _next = 0;
    DWORD _end = 0;
    bool _failed = false;
    bool _truncated = false;

    bool Fill()
    {
        _next = 0;
        if (!ReadFile(_file, _buffer, sizeof(_buffer), &_end, nullptr))
            _end = 0;
        return _end != 0;
    }

  public:
    explicit BankHeaderReader(HANDLE file) : _file(file) {}

    int get()
    {
        if (_next == _end && !Fill())
        {
            _truncated = true;
            return EOF;
        }
        return static_cast<unsigned char>(_buffer[_next++]);
    }

    void read(void* output, int size)
    {
        _failed = false;
        auto* destination = static_cast<char*>(output);
        while (size > 0)
        {
            if (_next == _end && !Fill())
            {
                _failed = true;
                _truncated = true;
                return;
            }
            const auto count = std::min(static_cast<DWORD>(size), _end - _next);
            memcpy(destination, _buffer + _next, count);
            destination += count;
            _next += count;
            size -= count;
        }
    }

    bool fail() const { return _failed; }
    bool Truncated() const { return _truncated; }

    void SyncFilePosition()
    {
        if (_next < _end)
            SetFilePointer(_file, -static_cast<long>(_end - _next), nullptr, FILE_CURRENT);
        _next = _end = 0;
    }
};
} // namespace

template <class Stream>
static int LoadInt(Stream& f)
{
    int i = 0;
    f.read(&i, sizeof(i));
    if (f.fail())
    {
        i = 0;
    }
    return i;
}

template <class Stream>
static void LoadFileInfo(FileInfoO& i, Stream& f)
{
    // read zero terminated name
    char name[512];
    char* n = name;
    int maxLen = sizeof(name) - 1;
    for (int l = 0; l < maxLen; l++)
    {
        int c = f.get();
        if (c < 0)
        {
            // error during file reading
            i.name = "";
            i.startOffset = 0;
            i.length = 0;
            return;
        }
        if (!c)
        {
            break;
        }
        *n++ = c;
    }
    *n = 0; // zero terminate in any case
    strlwr(name);
    platformPath(name);
    i.name = name;
    i.compressedMagic = LoadInt(f);
    i.uncompressedSize = LoadInt(f);
    i.startOffset = LoadInt(f);
    i.time = LoadInt(f);
    i.length = LoadInt(f);
}

} // namespace Poseidon

bool GLogFileOps = false;

namespace Poseidon
{

// simple logging - log what is used, do not check for double files

class QFBankLog : public IBankLog
{
    FILE* _file;
    FindArray<RString> _files; // files aready there

  public:
    void Init(const char* bankName) override;
    void LogFileOp(const char* name) override;
    void Flush(const char* bankName) override;

    QFBankLog();
    ~QFBankLog() override;

  private:
    void Close();
};

void QFBankLog::Init(const char* bankName)
{
    Close();

    char logName[256];
    snprintf(logName, sizeof(logName), "%s", (const char*)"FilesUsed");
    ::CreateDirectory(logName, nullptr);
    strncat(logName, PATH_SEP_STR, sizeof(logName) - strlen(logName) - 1);
    strncat(logName, bankName, sizeof(logName) - strlen(logName) - 1);
    size_t len = strlen(logName);
    if (len > 0 && (logName[len - 1] == '\\' || logName[len - 1] == '/'))
    {
        logName[len - 1] = 0;
    }
    strncat(logName, ".log", sizeof(logName) - strlen(logName) - 1);

#ifndef _WIN32
    unixPath(logName);
#endif
    FILE* file = fopen(logName, "r");
    if (file)
    {
        // read filenames already there
        for (;;)
        {
            char buf[1024];
            *buf = 0;
            fgets(buf, sizeof(buf), file);
            if (!*buf)
            {
                break;
            }
            if (buf[strlen(buf) - 1] == '\n')
            {
                buf[strlen(buf) - 1] = 0;
            }
            _files.Add(buf);
        }
        fclose(file), file = nullptr;
    }
    _file = fopen(logName, "a+");
}

void QFBankLog::LogFileOp(const char* name)
{
    if (!_file)
    {
        return;
    }
    // check if file is already there
    if (_files.Find(name) >= 0)
    {
        return;
    }
    fprintf(_file, "%s\n", name);
}

void QFBankLog::Flush(const char* bankName)
{
    if (_file)
    {
        fflush(_file);
    }
}

QFBankLog::QFBankLog()
{
    _file = nullptr;
}

void QFBankLog::Close()
{
    if (_file)
    {
        fclose(_file);
        _file = nullptr;
    }
}

QFBankLog::~QFBankLog()
{
    Close();
}

static RString LoadHeaderProperty(BankHeaderReader& header)
{
    BString<1024> buf;
    for (int c; (c = header.get()) > 0;)
    {
        const char text[] = {static_cast<char>(c), 0};
        buf += text;
    }
    return RString(buf);
}

bool SaveToFile(HANDLE file, RString value)
{
    int len = value.GetLength();
    DWORD size = sizeof(len);
    BOOL ok = WriteFile(file, &len, size, &size, nullptr);
    return ok != FALSE;
}
static RString BankFilename(const RString& name)
{
    char fullName[1024];
    snprintf(fullName, sizeof(fullName), "%s", (const char*)name);
    strncat(fullName, ".pbo", sizeof(fullName) - strlen(fullName) - 1);
    return fullName;
}

void QFBank::SetOpenParameters(RString filename, OpenCallback beforeOpen, BankContextBase* context)
{
    _openName = std::move(filename);
    _openBeforeOpenCallback = beforeOpen;
    _openContext = context;
    _files.Clear();
    _error = false;
}

// The callback runs when Load reads the header.
bool QFBank::open(RString name, OpenCallback beforeOpen, BankContextBase* context)
{
    RString filename = BankFilename(name);
    HANDLE handle = OpenFileForRead(filename);
    if (handle == INVALID_HANDLE_VALUE)
    {
        Foundation::ErrorMessage("Cannot open file '%s'", (const char*)filename);
        _openName = "";
        return false;
    }
    CloseHandle(handle);
    SetOpenParameters(std::move(filename), beforeOpen, context);
    return true;
}

// All banks are locked by default; an app that wants a bank unloadable must unlock it.
void QFBank::Lock() const
{
    _locked = true;
    Load();
}

void QFBank::Unlock() const
{
    _locked = false;
    if (_fileAccess && _fileAccess->RefCounter() == 1)
    {
        Unload();
    }
}

bool QFBank::CanBeUnloaded() const
{
    return _fileAccess && _fileAccess->RefCounter() == 1;
}

// Meyer's singleton for bank functions - no global constructor!
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wexit-time-destructors"
static QFBankFunctions& GetDefaultQFBankFunctions()
{
    static QFBankFunctions instance;
    return instance;
}
#pragma clang diagnostic pop

// Constant-init nullptr (SIOF-safe); DefaultFunctions() falls back to a no-op base
// instance until a real implementation registers.
QFBankFunctions* QFBank::_defaultFunctions = nullptr;

struct QFBank::Header
{
    BankHeaderReader reader;
    FileInfoO entry;
    int64_t payloadSize = 0;
    RString encryption;

    explicit Header(HANDLE handle) : reader(handle) {}
};

void QFBank::AttachReadHandle(WINHANDLE handle)
{
    _handle = handle;
#ifdef _WIN32
    _handleOverlapped =
        CreateFile(_openName, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (_handleOverlapped == INVALID_HANDLE_VALUE)
        _handleOverlapped = nullptr;
#endif
}

bool QFBank::ReadHeader(Header& bankHeader)
{
    auto& header = bankHeader.reader;
    auto& info = bankHeader.entry;
    auto& startOffset = bankHeader.payloadSize;
    for (;;)
    {
        LoadFileInfo(info, header);

        info.startOffset = static_cast<int>(startOffset);
        startOffset += info.length;
        if (info.name.GetLength() <= 0 || startOffset < 0 || startOffset > INT_MAX)
        {
            break;
        }

        _files.Add(info);
    }
    const bool hasProperties =
        _files.NItems() == 0 && info.compressedMagic == VersionMagic && info.length == 0 && info.time == 0;
    if (hasProperties)
    {
        // read properties
        for (;;)
        {
            RString name = LoadHeaderProperty(header);
            if (name.GetLength() == 0)
            {
                break;
            }
            RString value = LoadHeaderProperty(header);
            QFProperty& prop = _properties.Append();
            prop.name = name;
            prop.value = value;
        }
    }

    if (_openBeforeOpenCallback)
    {
        header.SyncFilePosition();
        if (!_openBeforeOpenCallback(this, _openContext))
        {
            if (!hasProperties)
                _files.Clear();
            CloseHandle(_handle), _handle = nullptr;
            _error = true;
            return false;
        }
    }

    if (hasProperties)
    {
        bankHeader.encryption = GetProperty("encryption");
        if (bankHeader.encryption.GetLength() == 0)
        {
            for (;;)
            {
                LoadFileInfo(info, header);

                info.startOffset = startOffset;
                startOffset += info.length;
                if (info.name.GetLength() <= 0)
                {
                    break;
                }

                _files.Add(info);
            }
        }
    }
    return true;
}

bool QFBank::ReadEncryptedHeader(Header& bankHeader)
{
    auto& header = bankHeader.reader;
    auto& info = bankHeader.entry;
    auto& startOffset = bankHeader.payloadSize;
    const auto& encryption = bankHeader.encryption;
    int headersSize = LoadInt(header);
    int headersEncodedSize = LoadInt(header);
    // Both sizes come straight off the wire; reject negative or absurd values
    // before they drive a Temp<char> allocation (a negative int becomes a
    // near-2^64 size_t). A PBO header block far above this is malformed.
    constexpr int kMaxHeaderBytes = 64 * 1024 * 1024;
    if (headersSize < 0 || headersSize > kMaxHeaderBytes || headersEncodedSize < 0 ||
        headersEncodedSize > kMaxHeaderBytes)
    {
        CloseHandle(_handle), _handle = nullptr;
        _error = true;
        return false;
    }
    // read encoded headers into memory
    Temp<char> headers(headersEncodedSize);
    DWORD rd = 0;
    header.SyncFilePosition();
    ReadFile(_handle, headers.Data(), headers.Size(), &rd, nullptr);
    if (rd == static_cast<DWORD>(headers.Size()))
    {
        Ref<IFilebankEncryption> ss = CreateFilebankEncryption(encryption, nullptr);
        if (ss)
        {
            QIStream headersEncoded(headers.Data(), headers.Size());
            Temp<char> headerDecodedData(headersSize);
            ss->Decode(headerDecodedData.Data(), headerDecodedData.Size(), headersEncoded);
            QIStream headersDecoded(headerDecodedData.Data(), headerDecodedData.Size());
            for (;;)
            {
                LoadFileInfo(info, headersDecoded);

                info.startOffset = startOffset;
                startOffset += info.length;
                if (info.name.GetLength() <= 0)
                {
                    break;
                }

                _files.Add(info);
            }
        }
    }
    return true;
}

uint32_t QFBank::SeekPayloadEnd(int headerSize, int64_t payloadSize)
{
    // filemapping uses offset from end of header; direct access uses file offset
    if (_files.NItems() > 0)
    {
        // !!! avoid GetTable when NItems == 0
        for (int i = 0; i < _files.NTables(); i++)
        {
            AutoArray<FileInfoO>& container = _files.GetTable(i);
            for (int j = 0; j < container.Size(); j++)
            {
                FileInfoO& info = container[j];
                // int64 add then truncate: a corrupt bank's offset + headerSize
                // could overflow int (UB); a bogus result fails later on read.
                info.startOffset = static_cast<int>(static_cast<int64_t>(info.startOffset) + headerSize);
            }
        }
    }
    const auto end = payloadSize + headerSize;
    const DWORD position = SetFilePointer(_handle, end, nullptr, FILE_BEGIN);
    if (static_cast<int>(position) == end)
        _pos = position;
    return position;
}

bool QFBank::Load()
{
    if (!_locked)
    {
        RptF("Cannot open bank %s that is not locked", (const char*)_prefix);
        return false;
    }
    if (_error)
    {
        return false;
    }
    if (_handle)
    {
        return true;
    }
    _files.Clear();
    EXCLUSIVE();
    // note: name should not contain extension
    // automatic optimal bank type is performed with different extensions
    // like .pbf and .pbo
    if (GLogFileOps)
        LOG_DEBUG(Core, "Load bank {}", (const char*)_openName);
    PoseidonAssert(!_fileAccess);

    HANDLE handle = OpenFileForRead((const char*)_openName);
    if (handle == INVALID_HANDLE_VALUE)
    {
        Foundation::ErrorMessage("Cannot open file '%s'", (const char*)_openName);
        _handle = nullptr;
    }
    else
    {
        AttachReadHandle((WINHANDLE)(intptr_t)handle);
#ifdef _WIN32
        if (!_handleOverlapped)
            LOG_DEBUG(Core, "Cannot open overlapped file access on {}", (const char*)_openName);
#endif
    }

    _pos = _wantPos = 0;
    Header header((HANDLE)(intptr_t)_handle);
    if (!ReadHeader(header) || (header.encryption.GetLength() > 0 && !ReadEncryptedHeader(header)))
        return false;

    header.reader.SyncFilePosition();
    const int headerSize = SetFilePointer(_handle, 0, nullptr, FILE_CURRENT);
    BEG_SERIALIZE
    const DWORD checkEof = SeekPayloadEnd(headerSize, header.payloadSize);
    if (static_cast<int>(checkEof) != header.payloadSize + headerSize)
        Foundation::ErrorMessage("Data file too short '%s'.", (const char*)_openName);

    _fileAccess =
        QFileAccess::TryOpenMappedBankAccess((HANDLE)(intptr_t)_handle, checkEof - headerSize, (const char*)_openName);
    ScanPatchFiles(_prefix, RString());

    END_SERIALIZE
    return true;
}

bool QFBank::TryPrepare(RString name, OpenCallback beforeOpen, BankContextBase* context)
{
    RString filename = BankFilename(name);
    HANDLE handle = OpenFileForRead(filename);
    if (handle == INVALID_HANDLE_VALUE)
        return false;

    SetOpenParameters(std::move(filename), beforeOpen, context);
    AttachReadHandle((WINHANDLE)(intptr_t)handle);
    _pos = _wantPos = 0;
    Header header(handle);
    if (!ReadHeader(header) || header.encryption.GetLength() > 0 || header.reader.Truncated())
        return false;

    header.reader.SyncFilePosition();
    const int headerSize = SetFilePointer(_handle, 0, nullptr, FILE_CURRENT);
    if (headerSize < 0 || header.entry.name.GetLength() != 0 || header.entry.length != 0 ||
        header.payloadSize > INT_MAX - headerSize)
        return false;

    BEG_SERIALIZE
    const auto end = header.payloadSize + headerSize;
    if (static_cast<int>(SeekPayloadEnd(headerSize, header.payloadSize)) == end)
    {
        Ref<IFileBuffer> mapped = new FileBufferMapped(handle, 0, INT_MAX);
        if (!mapped->GetError() && mapped->GetSize() >= end)
            _fileAccess = mapped;
    }
    END_SERIALIZE
    return _fileAccess.NotNull();
}

void QFBank::Unload()
{
    // if error, there is nothing to undo
    if (_error)
    {
        return;
    }
    // if there is no handle, there is nothing to undo
    if (!_handle)
    {
        return;
    }
    if (_fileAccess && _fileAccess->RefCounter() > 1)
    {
        // if some file from bank is still used, we cannot unload it
        LOG_DEBUG(Core, "Cannot unload bank {}, {} files are still open", (const char*)_openName,
                  _fileAccess->RefCounter() - 1);
        return;
    }
    if (GLogFileOps)
        LOG_DEBUG(Core, "Unload bank {}", (const char*)_openName);
    Clear();
}

bool QFBank::error() const
{
    // if bank was not opened yet, it cannot have any fatal errors
    if (!_error)
    {
        return false;
    }
    // if there is no handle, there is some fatal error
    if (!_handle || (HANDLE)(intptr_t)_handle == INVALID_HANDLE_VALUE)
    {
        return true;
    }
    return false;
}

const RString& QFBank::GetProperty(const RString& name) const
{
    for (int i = 0; i < _properties.Size(); i++)
    {
        if (!strcmpi(_properties[i].name, name))
        {
            return _properties[i].value;
        }
    }
// Empty string constant for error return
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wexit-time-destructors"
    const static RString empty;
#pragma clang diagnostic pop
    return empty;
}

void QFBank::ScanPatchFiles(RString prefix, RString subdir)
{
#if _ENABLE_PATCHING
    if (prefix.GetLength() <= 0)
    {
        // patching bank with no prefix is nonsense
        // most likely cause is temporary bank (like in single missions)
        return;
    }

    // check if there is folder containing patch files
    BString<1024> wildname;
    strcpy(wildname, prefix);
    strcat(wildname, subdir);

#ifdef _WIN32

    strcat(wildname, "*.*");
    _finddata_t find;
    intptr_t hf = _findfirst(wildname, &find); // _findfirst returns intptr_t (x64)
    if (hf >= 0)
    {
        do
        {
            char lowName[256];
            snprintf(lowName, sizeof(lowName), "%s", (const char*)find.name);
            strlwr(lowName);
            RString name = lowName;
            if (find.attrib & _A_SUBDIR)
            {
                if (!strcmp(find.name, ".") || !strcmp(find.name, ".."))
                {
                    continue;
                }
                ScanPatchFiles(prefix, subdir + name + RString("\\"));
            }
            else
            {
                RString subname = subdir + name;
                const FileInfoO& file = _files[subname];
                if (_files.NotNull(file))
                {
                    LOG_DEBUG(Core, "Plain file version of {} used", (const char*)(subname));
                    FileInfoO fileSet = file;
                    fileSet.loadFromFile = true;
                    _files.Add(fileSet);
                }
            }

        } while (_findnext(hf, &find) == 0);

        _findclose(hf);
    }

#else

    unixPath((char*)(const char*)wildname);
    int len = strlen(wildname);
    if (len > 0 && wildname[len - 1] == PATH_SEP)
        wildname[--len] = (char)0;
    DIR* dir = opendir(wildname);
    if (!dir)
        return;
    struct dirent* entry;
    while ((entry = readdir(dir)))
    {
        if (entry->d_name[0] == '.' && (!entry->d_name[1] || entry->d_name[1] == '.' && !entry->d_name[2]))
            continue;
        // stat the entry <= subdirectories must be handled differently
        wildname += "/";
        wildname += entry->d_name;
        struct stat st;
        if (!stat(wildname, &st))
        {
            if (S_ISDIR(st.st_mode))
            { // directory
                ScanPatchFiles(prefix, subdir + entry->d_name);
            }
            else
            { // regular file
                RString subname = subdir + entry->d_name;
                const FileInfoO& file = _files[subname];
                if (_files.NotNull(file))
                {
                    LOG_DEBUG(Core, "Plain file version of {} used", (const char*)(subname));
                    FileInfoO fileSet = file;
                    fileSet.loadFromFile = true;
                    _files.Add(fileSet);
                }
            }
        }
        wildname[len] = (char)0;
    }
    closedir(dir);

#endif

#endif
}

void QFBank::SetPrefix(RString prefix)
{
    char buf[256];
    snprintf(buf, sizeof(buf), "%s", (const char*)prefix);
    platformPath(buf);
    _prefix = buf;
    // create log
    if (GLogFileOps)
    {
        _log = new QFBankLog();
        _log->Init(_prefix);
    }
}

const FileInfoO& QFBank::FindFileInfo(const char* name) const
{
    EXCLUSIVE();
    char lowName[128];
    snprintf(lowName, sizeof(lowName), "%s", (const char*)name);
    strlwr(lowName);
    platformPath(lowName);
    return _files[lowName];
}

bool QFBank::FileExists(const char* name) const
{
    if (!Load())
    {
        return false;
    }
    const FileInfoO& info = FindFileInfo(name);
    return NotNull(info);
}

void QFBank::Seek(long pos) const
{
    EXCLUSIVE();
    _wantPos = pos;
}

void QFBank::Read(char* buf, long size, const char* name) const
{
    PoseidonAssert(!_error);
    BEG_SERIALIZE
    EXCLUSIVE(); // seek to wanted position
    if (_pos != _wantPos)
    {
        DWORD nPos = SetFilePointer(_handle, _wantPos, nullptr, FILE_BEGIN);
        if ((int)nPos != _wantPos)
        {
            Foundation::ErrorMessage("Read: Data file seek error (%s: %d,%d).", name, nPos, _wantPos);
        }
        else
        {
            _pos = nPos;
        }
    }
    // read into the temporary buffer
    DWORD bytes;
    if (!ReadFile(_handle, buf, size, &bytes, nullptr) || (int)bytes != size)
    {
        Foundation::ErrorMessage("Data file read error (%s).", name);
    }
    _pos += bytes;
    _wantPos += size;
    END_SERIALIZE
}

} // namespace Poseidon
#include <Poseidon/IO/Streams/FileCompress.hpp>

namespace Poseidon
{

// Orders files within the bank: a smaller result is nearer the start. Equal
// results mean unknown relative order, and the values are not contiguous. Lets a
// caller loading many files schedule reads for near-sequential access.
int QFBank::GetFileOrder(const char* file)
{
    const FileInfoO& info = FindFileInfo(file);
    if (IsNull(info))
    {
        return 0;
    }
    return info.startOffset;
}

const FileInfoO* QFBank::FindMappedFile(const char* name) const
{
    if (_error || !_fileAccess || _log)
        return nullptr;
    const auto& info = FindFileInfo(name);
    if (IsNull(info))
        return nullptr;
#if _ENABLE_PATCHING
    if (info.loadFromFile)
        return nullptr;
#endif
    return &info;
}

Ref<IFileBuffer> QFBank::ReadMapped(const char* name, BankFileBytes* witness, BankReadErrors errors) const
{
    const auto* info = FindMappedFile(name);
    if (!info)
        return nullptr;
    const char* payload = MappedPayload(*info);
    if (!payload)
        return nullptr;

    const bool compressed = info->compressedMagic == CompMagic;
    constexpr int maxExpansion = 9;
    if ((info->compressedMagic != 0 && !compressed) ||
        (compressed && (info->uncompressedSize < 0 || static_cast<int64_t>(info->uncompressedSize) >
                                                          maxExpansion * static_cast<int64_t>(info->length))))
        return nullptr;

    if (!compressed && !witness)
        return new FileBufferSub(_fileAccess, info->startOffset, info->length);

    if (witness)
    {
        witness->stored.assign(payload, info->length);
        witness->method = info->compressedMagic;
        witness->unpackedSize = info->uncompressedSize;
        payload = witness->stored.data();
    }

    Ref<FileBufferMemory> data = new FileBufferMemory(compressed ? info->uncompressedSize : info->length);
    if (compressed)
    {
        QIStream input(payload, info->length);
        SSCompress decoder;
        if (!decoder.Decode(data->GetWritableData(), info->uncompressedSize, input, errors == BankReadErrors::Report))
            return nullptr;
    }
    else if (info->length)
    {
        memcpy(data->GetWritableData(), payload, info->length);
    }
    return data.GetRef();
}

bool QFBank::MatchesMapped(const char* name, const BankFileBytes& witness) const
{
    const auto* info = FindMappedFile(name);
    if (!info || info->length < 0 || static_cast<size_t>(info->length) != witness.stored.size() ||
        info->compressedMagic != witness.method || info->uncompressedSize != witness.unpackedSize)
        return false;

    const char* payload = MappedPayload(*info);
    return payload && memcmp(payload, witness.stored.data(), info->length) == 0;
}

const char* QFBank::MappedPayload(const FileInfoO& info) const
{
    if (!_fileAccess || info.startOffset < 0 || info.length < 0)
        return nullptr;
    const int size = _fileAccess->GetSize();
    if (info.startOffset > size || info.length > size - info.startOffset)
        return nullptr;
    return _fileAccess->GetData() + info.startOffset;
}

Ref<IFileBuffer> QFBank::Read(const char* name) const
{
    if (!Load())
    {
        return nullptr;
    }
    // log every file opened, even when the open later fails
    if (_log)
    {
        _log->LogFileOp(name);
    }

    const FileInfoO& info = FindFileInfo(name);
    if (IsNull(info))
    {
        return nullptr;
    }
#if _ENABLE_PATCHING
    if (info.loadFromFile)
    {
        // patch file provided - use it
        char fullName[512];
        snprintf(fullName, sizeof(fullName), "%s", (const char*)GetPrefix());
        strncat(fullName, name, sizeof(fullName) - strlen(fullName) - 1);
        Ref<IFileBuffer> data = QFileAccess::OpenFileBufferAuto(fullName);
        if (!data->GetError())
        {
            return (IFileBuffer*)data;
        }
    }
#endif

    if (info.compressedMagic == CompMagic) // some compression
    {
        const char* payload = MappedPayload(info);
        Temp<char> compressed;
        if (!payload)
        {
            compressed.Realloc(info.length);
            Seek(info.startOffset);
            Read(compressed.Data(), info.length, name);
            payload = compressed.Data();
        }
        QIStream inBuf(payload, info.length);
        // uncompress
        Ref<FileBufferMemory> data = new FileBufferMemory(info.uncompressedSize);
        SSCompress ss;
        if (!ss.Decode(data->GetWritableData(), info.uncompressedSize, inBuf))
        {
            RptF("Error decoding %s from %s", name, (const char*)_prefix);
            return nullptr;
        }
        return (IFileBuffer*)data;
    }
    else if (info.compressedMagic == EncrMagic)
    {
        Seek(info.startOffset);
        QIStream inBuf;
        // read compressed data into temporary buffer
        Temp<char> cData(info.length);
        inBuf.init(cData, info.length);
        Read(cData.Data(), info.length, name);
        // ask compression manager to create encryptor/decryptor
        // uncompress
        Ref<FileBufferMemory> data = new FileBufferMemory(info.uncompressedSize);
        Ref<IFilebankEncryption> ss = CreateFilebankEncryption(GetProperty("encryption"), nullptr);
        if (!ss || !ss->Decode(data->GetWritableData(), info.uncompressedSize, inBuf))
        {
            RptF("Error decoding %s from %s", name, (const char*)_prefix);
            return nullptr;
        }
        return (IFileBuffer*)data;
    }
    else if (info.compressedMagic == 0)
    {
        // no compression

        if (_fileAccess)
        {
            // use memory mapped file subsection
            Ref<IFileBuffer> data = new FileBufferSub(_fileAccess, info.startOffset, info.length);
            return data;
        }
        Seek(info.startOffset);
        // read directly from file
        Ref<FileBufferMemory> data = new FileBufferMemory(info.length);
        Read(data->GetWritableData(), info.length, name);
        return data.GetRef();
    }
    else
    {
        // some unknown compression manager
        Fail("Unknown compression manager");
        return nullptr;
    }
}

Ref<IFileBuffer> QFBank::ReadOverlapped(const char* file) const
{
    if (!Load())
    {
        return nullptr;
    }
    if (!_handleOverlapped)
    {
        // overlapped IO not supported - fall back to normal case
        return Read(file);
    }
#ifdef _WIN32
    const FileInfoO& info = FindFileInfo(file);
    if (IsNull(info))
    {
        return nullptr;
    }
#if _ENABLE_PATCHING
    if (info.loadFromFile)
    {
        return Read(file);
    }
#endif
    if (info.compressedMagic == CompMagic)
    {
        Ref<IFileBuffer> data =
            new FileBufferOverlapped(_handleOverlapped, info.uncompressedSize, info.startOffset, info.length);
        return data;
    }
    Ref<IFileBuffer> data = new FileBufferOverlapped(_handleOverlapped, info.startOffset, info.length);
    return data;
#else
    return Read(file);
#endif
}

bool QFBank::BufferOwned(const FileBufferMapped* buffer) const
{
    return buffer->GetFileHandle() == (HANDLE)(intptr_t)_handle;
}

bool QFBank::BufferOwned(const FileBufferOverlapped* buffer) const
{
#ifdef _WIN32
    return buffer->GetFileHandle() == _handleOverlapped;
#else
    return false;
#endif
}

void QFBank::ForEach(void (*Func)(const FileInfoO& fi, const FileBankType* files, void* context), void* context) const
{
    if (!Load())
    {
        return;
    }
    EXCLUSIVE();
    _files.ForEach(Func, context);
}

void QFBank::Clear()
{
    EXCLUSIVE();
    // clear variables that are not part of Global structure
    _files.Clear();
    _fileAccess.Free();
    if (_handle)
    {
        CloseHandle(_handle), _handle = nullptr;
    }
    if (_handleOverlapped)
    {
        CloseHandle(_handleOverlapped), _handleOverlapped = nullptr;
    }
}

QFBank::~QFBank()
{
    EXCLUSIVE();
    Clear();
}

// Growing BankList move-constructs each bank and then destroys the source.
// The move must detach the source handles so Clear() leaves them open for the destination.
QFBank::QFBank(QFBank&& other) : QFBank()
{
    *this = std::move(other);
}

QFBank& QFBank::operator=(QFBank&& other)
{
    if (this == &other)
        return *this;

    Clear();
    _log = std::move(other._log);
    _openName = std::move(other._openName);
    _openBeforeOpenCallback = std::exchange(other._openBeforeOpenCallback, nullptr);
    _openContext = std::move(other._openContext);
    _locked = other._locked;
    _lockable = other._lockable;
    _prefix = std::move(other._prefix);
    _files.Swap(other._files);
    _properties.Move(other._properties);
    _fileAccess = std::move(other._fileAccess);
    _handle = std::exchange(other._handle, nullptr);
    _handleOverlapped = std::exchange(other._handleOverlapped, nullptr);
    _pos = other._pos;
    _wantPos = other._wantPos;
    _error = std::exchange(other._error, true);
    return *this;
}

void QIFStreamB::open(const QFBank& bank, const char* name)
{
    _error = LSUnknownError;
    _sharedData = bank.Read(name);
    if (!_sharedData)
    {
        return;
    }
    init(_sharedData->GetData(), _sharedData->GetSize());
    _bank = &bank;
}

// Global file bank state
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wexit-time-destructors"
#pragma clang diagnostic ignored "-Wglobal-constructors"
BankList GFileBanks;
RString GFileBankPrefix; // HW config dependent banks
#pragma clang diagnostic pop

} // namespace Poseidon

bool GUseFileBanks;

namespace Poseidon
{

bool QFBankFunctions::FreeUnusedBanks(size_t sizeNeeded) const
{
    return GFileBanks.UnloadUnused();
}

#ifdef _WIN32

FindBank::FindBank()
{
    _info = nullptr; // Initialize to prevent invalid delete
    _handle = -1;    // -1 is the error value for _findfirst
}

FindBank::~FindBank()
{
    Close();
}

bool FindBank::First(const char* path)
{
    strcpy(_wild, path);
    strcat(_wild, "\\*.pbo");
    _info = new _finddata_t;
    _handle = _findfirst(_wild, (_finddata_t*)_info);
    return _handle != -1;
}

bool FindBank::Next()
{
    if (!_info || _handle == -1)
    {
        return false;
    }
    return _findnext(_handle, (_finddata_t*)_info) == 0;
}

void FindBank::Close()
{
    if (_info)
    {
        delete (_finddata_t*)_info;
        _info = nullptr;
    }
    if (_handle != -1)
    {
        _findclose(_handle);
        _handle = -1;
    }
}

const char* FindBank::GetName() const
{
    if (!_info)
    {
        return "";
    }
    return ((_finddata_t*)_info)->name;
}

#else

FindBank::FindBank() {}

FindBank::~FindBank()
{
    Close();
}

bool FindBank::First(const char* path)
{
    Close();
    LocalPath(dirName, path);
    return _scanner.First(dirName, ".pbo");
}

bool FindBank::Next()
{
    return _scanner.Next();
}

void FindBank::Close()
{
    _scanner.Close();
}

const char* FindBank::GetName() const
{
    return _scanner.GetName();
}

#endif

// The callback may be invoked even after Load returns; the context is stored in
// the bank meanwhile.
void BankList::Load(const RString& path, const RString& bankPrefix, const RString& bName, bool emptyPrefix,
                    OpenCallback beforeOpen, OpenCallback afterOpen, BankContextBase* context)
{
    int oldSize = Size();
    int index = Add();
    QFBank& bank = Set(index);
    // path can differ from bankPrefix (for example if Mod is used)
    if (!bank.open(path + bName, beforeOpen, context))
    {
        Resize(oldSize);
        return;
    }
    Log("Open bank %s", (const char*)(bankPrefix + bName));

    if (bank.error())
    {
        Resize(oldSize);
        return;
    }

    RString prefix;
    if (emptyPrefix)
    {
        prefix = bName;
    }
    else
    {
        prefix = bankPrefix + bName;
    }

    RString prefixPath = prefix + PATH_SEP_STR;
    bank.SetPrefix(prefixPath);

    if (afterOpen && !afterOpen(&bank, context))
    {
        Resize(oldSize);
        return;
    }
}

bool BankList::Stage(const RString& path, const RString& bankPrefix, const RString& name, bool emptyPrefix,
                     OpenCallback beforeOpen, BankContextBase* context)
{
    if (GLogFileOps)
        return false;

    const int index = Size();
    QFBank& bank = Append();
    bank.SetPrefix((emptyPrefix ? name : bankPrefix + name) + PATH_SEP_STR);
    if (bank.TryPrepare(path + name, beforeOpen, context))
        return true;
    Resize(index);
    return false;
}

QFBank& BankList::Publish(QFBank&& pending, const RString& name)
{
    auto& bank = Append();
    bank = std::move(pending);
    Log("Open bank %s", static_cast<const char*>(name));
    bank.ScanPatchFiles(bank.GetPrefix(), RString());
    return bank;
}

void BankList::Unload(const RString& bankPrefix, const RString& bName, bool emptyPrefix)
{
    // find corresponding bank
    RString prefix;
    if (emptyPrefix)
    {
        prefix = bName;
    }
    else
    {
        prefix = bankPrefix + bName;
    }

    RString prefixPath = prefix + PATH_SEP_STR;

    for (int i = 0; i < Size(); i++)
    {
        const QFBank& b = Get(i);
        if (b.GetPrefix() == prefixPath)
        {
            Delete(i);
            return;
        }
    }
}

void BankList::Lock(const RString& prefix)
{
    for (int i = 0; i < Size(); i++)
    {
        const QFBank& b = Get(i);
        if (b.GetPrefix() == prefix)
        {
            b.Lock();
            return;
        }
    }
    LOG_DEBUG(Core, "Lock: Bank {} not found", (const char*)prefix);
}
void BankList::Unlock(const RString& prefix)
{
    for (int i = 0; i < Size(); i++)
    {
        const QFBank& b = Get(i);
        if (b.GetPrefix() == prefix)
        {
            b.Unlock();
            return;
        }
    }
    LOG_DEBUG(Core, "Unlock: Bank {} not found", (const char*)prefix);
}

void BankList::SetLockable(const RString& prefix, bool lockable)
{
    for (int i = 0; i < Size(); i++)
    {
        QFBank& b = Set(i);
        if (b.GetPrefix() == prefix)
        {
            b.SetLockable(lockable);
            return;
        }
    }
    LOG_DEBUG(Core, "MakeLockable: Bank {} not found", (const char*)prefix);
}

bool BankList::UnloadUnused()
{
    // if it is not locked, is is probably already unloaded
    // but we still may want to try it first
    for (int i = 0; i < GFileBanks.Size(); i++)
    {
        QFBank& bank = GFileBanks[i];
        if (bank.IsLocked())
        {
            continue;
        }
        if (!bank.CanBeUnloaded())
        {
            continue;
        }
        LOG_DEBUG(Core, "Unloading bank {}", (const char*)bank.GetPrefix());
        bank.Unload();
        return true;
    }
    // if no unlocked bank is available for unloading, try locked banks
    for (int i = 0; i < GFileBanks.Size(); i++)
    {
        QFBank& bank = GFileBanks[i];
        if (!bank.CanBeUnloaded())
        {
            continue;
        }
        LOG_DEBUG(Core, "Unloading locked bank {}", (const char*)bank.GetPrefix());
        bank.Unload();
        return true;
    }
    return false;
}

void QIFStreamB::ClearBanks()
{
    GFileBanks.Clear();
}

QFBank* BankReadView::Find(const char* name) const
{
    const auto normalize = [](char c) { return Foundation::NormalizePathSeparator(myLower(c)); };
    const char first = normalize(*name);
    const auto find = [name, first, normalize](BankList& banks, int count) -> QFBank*
    {
        for (int i = 0; i < count; ++i)
        {
            QFBank& bank = banks[i];
            const char* prefix = bank.GetPrefix();
            if (!*prefix || (first == normalize(*prefix) && !CmpStartStr(name + 1, prefix + 1)))
                return &bank;
        }
        return nullptr;
    };
    if (auto* bank = find(_mounted, _mounted.Size()))
        return bank;
    return _pending ? find(*_pending, _pendingCount) : nullptr;
}

QFBank* QIFStreamB::AutoBank(const char* name, const BankReadView* banks)
{
    if (!*name || name[1] == ':')
        return nullptr;
    return banks ? banks->Find(name) : BankReadView(GFileBanks).Find(name);
}

QIFStreamB::QIFStreamB() : _bank(nullptr) {}

void QIFStreamB::AutoOpen(const char* name, IQFBankContext* context, const BankReadView* banks)
{
    const char* name0 = name;
    if (GUseFileBanks)
    {
        QFBank* bank = AutoBank(name, banks);
        if (bank)
        {
            if (context && !context->IsAccessible(bank))
            {
                RptF("AutoOpen %s: access denied", name0);
                return;
            }
            // check if we should use bank version of the file
            // skip bank name
            name += bank->GetPrefix().GetLength();
            open(*bank, name);
            if (_sharedData)
            {
                _bank = bank;
                return;
            }
            // if file does not exist in bank, try to open it from file
            LOG_DEBUG(Core, "File {} not in bank", name0);
        }
    }
    QIFStream::open(name0);
    if (_sharedData && !_sharedData->GetError())
    {
        return;
    }

    std::string modAlias = ResolveModRootAlias(name0);
    if (!modAlias.empty())
    {
        QIFStream::open(modAlias.c_str());
        if (_sharedData && !_sharedData->GetError())
        {
            return;
        }
    }

    // A path can leave its own prefix and re-enter by mod folder name
    // ("voice\..\<mod>\voice\..."); only the collapsed form names a mod root.
    const std::string collapsed = CollapseParentDirs(name0);
    if (!collapsed.empty())
    {
        QIFStream::open(collapsed.c_str());
        if (_sharedData && !_sharedData->GetError())
        {
            return;
        }

        std::string collapsedAlias = ResolveModRootAlias(collapsed.c_str());
        if (!collapsedAlias.empty())
        {
            QIFStream::open(collapsedAlias.c_str());
            if (_sharedData && !_sharedData->GetError())
            {
                return;
            }
        }
    }

    if (GUseFileBanks)
    {
        std::string norm = NormalizeAddonBankPath(name0);
        if (!norm.empty())
        {
            QFBank* bank = AutoBank(norm.c_str(), banks);
            if (bank)
            {
                if (context && !context->IsAccessible(bank))
                {
                    RptF("AutoOpen %s: access denied", name0);
                    return;
                }
                open(*bank, norm.c_str() + bank->GetPrefix().GetLength());
                if (_sharedData)
                {
                    _bank = bank;
                }
            }
        }
    }
}

bool QIFStreamB::IsFromBank(const QFBank* bank) const
{
    // check request to flush all banks
    if (!bank)
    {
        return true;
    }
    return bank == _bank;
}

bool QIFStreamB::FileExist(const char* name, IQFBankContext* context, const BankReadView* banks)
{
    if (GUseFileBanks)
    {
        QFBank* bank = AutoBank(name, banks);
        if (bank)
        {
            if (context && !context->IsAccessible(bank))
            {
                const char* rName = name + bank->GetPrefix().GetLength();
                if (bank->FileExists(rName))
                {
                    return false;
                }
                LOG_DEBUG(Core, "FileExist {}: access denied", name);
                return false;
            }
            const char* rName = name + bank->GetPrefix().GetLength();
            if (bank->FileExists(rName))
            {
                return true;
            }
        }
    }
    if (QIFStream::FileExists(name))
    {
        return true;
    }

    std::string modAlias = ResolveModRootAlias(name);
    if (!modAlias.empty())
    {
        return true;
    }

    const std::string collapsed = CollapseParentDirs(name);
    if (!collapsed.empty())
    {
        if (QIFStream::FileExists(collapsed.c_str()))
        {
            return true;
        }
        if (!ResolveModRootAlias(collapsed.c_str()).empty())
        {
            return true;
        }
    }

    if (GUseFileBanks)
    {
        std::string norm = NormalizeAddonBankPath(name);
        if (!norm.empty())
        {
            QFBank* bank = AutoBank(norm.c_str(), banks);
            if (bank && (!context || context->IsAccessible(bank)) &&
                bank->FileExists(norm.c_str() + bank->GetPrefix().GetLength()))
            {
                return true;
            }
        }
    }
    return false;
}

struct EncryptorInformation
{
    RString name;
    IFilebankEncryption* (*createFunction)(const void* context);
};

template <>
struct FindArrayKeyTraits<EncryptorInformation>
{
    typedef const char* KeyType;
    static bool IsEqual(const char* a, const char* b) { return !strcmpi(a, b); }
    static const char* GetKey(const EncryptorInformation& a) { return a.name; }
};

// Global encryption registry
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wexit-time-destructors"
#pragma clang diagnostic ignored "-Wglobal-constructors"
static FindArrayKey<EncryptorInformation> GEncryptors;
#pragma clang diagnostic pop

void RegisterFilebankEncryption(const char* name, IFilebankEncryption* (*createFunction)(const void* context))
{
    // check if given encyption already exists
    int index = GEncryptors.FindKey(name);
    if (index >= 0)
    {
        LOG_ERROR(Core, "Ecryption {} already registered", name);
        return;
    }
    EncryptorInformation& ei = GEncryptors.Append();
    ei.name = name;
    ei.createFunction = createFunction;
}

Ref<IFilebankEncryption> CreateFilebankEncryption(const char* name, const void* context)
{
    int index = GEncryptors.FindKey(name);
    if (index < 0)
    {
        LOG_ERROR(Core, "Unknown encryption {}", name);
        return nullptr;
    }
    return GEncryptors[index].createFunction(context);
}

} // namespace Poseidon

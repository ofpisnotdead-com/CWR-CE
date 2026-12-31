
#include <Poseidon/IO/PreprocC/PreprocC.hpp>
#include <Poseidon/IO/PreprocC/Preproc.h>
#include <Poseidon/Dev/Diag/ScopedTimer.hpp>

#include <Poseidon/IO/Streams/QBStream.hpp>
#include <string>
#include <vector>
#include <string.h>
#include <Poseidon/Foundation/Framework/AppFrame.hpp>

namespace Poseidon
{
static std::string RelativeInclude(const char* parent, const char* filename)
{
    const char* slash = strrchr(parent, '/');
    if (!slash)
        slash = strrchr(parent, '\\');
    if (!slash || slash == parent)
        return {};
    return std::string(parent, slash - parent) + "/" + filename;
}

class Preprocessor : public Preproc
{
    std::vector<std::string> _includeStack;

  protected:
    QIStream* OnEnterInclude(const char* filename) override
    {
        std::string resolved = filename;
        if (!QIFStreamB::FileExist(resolved.c_str()))
        {
            if (_includeStack.empty())
                return nullptr;
            resolved = RelativeInclude(_includeStack.back().c_str(), filename);
            if (resolved.empty() || !QIFStreamB::FileExist(resolved.c_str()))
                return nullptr;
        }

        QIFStreamB* stream = new QIFStreamB();
        stream->AutoOpen(resolved.c_str());
        _includeStack.push_back(resolved);
        return stream;
    }
    void OnExitInclude(QIStream* stream) override
    {
        if (!_includeStack.empty())
        {
            _includeStack.pop_back();
        }
        if (stream)
        {
            delete static_cast<QIFStreamB*>(stream);
        }
    }
};

class AddonPreprocessor final : public Preproc
{
    struct OpenInclude
    {
        QIStream stream;
        Ref<IFileBuffer> content;
        std::string name;

        OpenInclude(Ref<IFileBuffer> data, const std::string& path)
            : stream(data->GetData(), data->GetSize()), content(std::move(data)), name(path)
        {
        }
    };

    const BankReadView& _banks;
    PreparedAddonConfig& _config;
    std::vector<std::unique_ptr<OpenInclude>> _stack;

    Ref<IFileBuffer> Read(const char* path, BankFileBytes& bytes) const
    {
        if (const auto* bank = QIFStreamB::AutoBank(path, &_banks))
            return bank->ReadMapped(path + bank->GetPrefix().GetLength(), &bytes, BankReadErrors::Quiet);
        return nullptr;
    }

  protected:
    QIStream* OnEnterInclude(const char* filename) override
    {
        PreparedAddonConfig::Include include;
        include.requested = filename;
        if (!_stack.empty())
            include.relative = RelativeInclude(_stack.back()->name.c_str(), filename);
        include.resolved = include.requested;
        auto content = Read(include.resolved.c_str(), include.bytes);
        if (!content && !include.relative.empty())
        {
            include.resolved = include.relative;
            content = Read(include.resolved.c_str(), include.bytes);
        }
        if (!content)
            return nullptr;

        _stack.push_back(std::make_unique<OpenInclude>(std::move(content), include.resolved));
        _config._includes.push_back(std::move(include));
        return &_stack.back()->stream;
    }

    void OnExitInclude(QIStream*) override { _stack.pop_back(); }

  public:
    AddonPreprocessor(const BankReadView& banks, PreparedAddonConfig& config)
        : Preproc(false), _banks(banks), _config(config)
    {
    }
};

std::unique_ptr<PreparedAddonConfig> PreparedAddonConfig::Prepare(const char* name, const BankReadView& banks)
{
    if (!QIFStreamB::AutoBank(name, &banks))
        return nullptr;
    auto config = std::make_unique<PreparedAddonConfig>();
    AddonPreprocessor preprocessor(banks, *config);
    QOStream out;
    if (!preprocessor.Process(&out, name, true))
        return nullptr;
    config->_typed = ParamFile::PrepareTyped(name, std::string_view(out.str(), out.pcount()));
    if (!config->_typed)
        config->_text.assign(out.str(), out.pcount());
    return config;
}

std::unique_ptr<PreparedAddonConfig> PreparedAddonConfig::PrepareBinary(const char* name, const BankReadView& banks)
{
    const auto* bank = QIFStreamB::AutoBank(name, &banks);
    if (!bank)
    {
        return nullptr;
    }

    Include source;
    source.requested = name;
    source.resolved = name;
    const auto bytes = bank->ReadMapped(name + bank->GetPrefix().GetLength(), &source.bytes, BankReadErrors::Quiet);
    if (!bytes)
    {
        return nullptr;
    }

    QIStream input(bytes->GetData(), bytes->GetSize());
    auto parsed = ParamFile::PrepareBinary(name, input);
    if (!parsed)
    {
        return nullptr;
    }

    auto config = std::make_unique<PreparedAddonConfig>();
    config->_binaryVariables.assign(input.act(), input.rest());
    config->_includes.push_back(std::move(source));
    config->_typed = parsed;
    return config;
}

SRef<ParamFile> PreparedAddonConfig::PublishBinary(const char* name)
{
    if (!_typed || _binaryVariables.empty() || !Validate(name))
    {
        return {};
    }
    SCOPED_PERF_TIMER(Config, "Publish prepared binary config");
    _typed->PublishPreparedBinary(name, _binaryVariables);
    return _typed;
}

bool PreparedAddonConfig::Validate(const char* name) const
{
    if (!GUseFileBanks || _includes.empty() || _includes.front().requested != name)
        return false;

    for (const auto& include : _includes)
    {
        if (include.resolved != include.requested && QIFStreamB::FileExist(include.requested.c_str()))
            return false;
        const auto* bank = QIFStreamB::AutoBank(include.resolved.c_str());
        if (!bank || !bank->MatchesMapped(include.resolved.c_str() + bank->GetPrefix().GetLength(), include.bytes))
            return false;
    }
    return true;
}

bool CPreprocessorFunctions::Preprocess(QOStream& out, const char* name)
{
    Preprocessor preprocessor;
    if (!preprocessor.Process(&out, name, true))
    {
        Poseidon::Foundation::ErrorMessage("Preprocessor failed on file %s - error %d.", name, preprocessor.error);
        return false;
    }
    return true;
}

} // namespace Poseidon

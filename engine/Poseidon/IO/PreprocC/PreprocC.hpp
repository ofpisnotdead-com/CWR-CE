#ifdef _MSC_VER
#pragma once
#endif

#ifndef _PREPROC_C_HPP
#define _PREPROC_C_HPP

#include <Poseidon/IO/PreprocC/IPreproc.hpp>
#include <Poseidon/IO/ParamFile/ParamFile.hpp>

#include <memory>
#include <string>
#include <vector>

namespace Poseidon
{

class PreparedAddonConfig
{
    friend class AddonPreprocessor;

    struct Include
    {
        std::string requested;
        std::string relative;
        std::string resolved;
        BankFileBytes bytes;
    };

    std::vector<Include> _includes;
    std::string _text;
    std::string _binaryVariables;
    SRef<ParamFile> _typed;

  public:
    static std::unique_ptr<PreparedAddonConfig> Prepare(const char* name, const BankReadView& banks);
    static std::unique_ptr<PreparedAddonConfig> PrepareBinary(const char* name, const BankReadView& banks);
    bool Validate(const char* name) const;
    SRef<ParamFile> TakeTyped() { return _typed; }
    SRef<ParamFile> PublishBinary(const char* name);
    const std::string& Text() const { return _text; }
};

class CPreprocessorFunctions final : public PreprocessorFunctions
{
  public:
    [[nodiscard]] bool Preprocess(QOStream& out, const char* name) override;
};

} // namespace Poseidon

using Poseidon::CPreprocessorFunctions;

#endif

#pragma once

#include <string.h>
#include <Poseidon/Foundation/Framework/DebugLog.hpp>
#include <Poseidon/Foundation/Containers/Array.hpp>
#include <Poseidon/Foundation/Containers/BankArray.hpp>
#include <Poseidon/Foundation/Strings/RString.hpp>
#include <unordered_map>


namespace Poseidon::Foundation
{
template <class Type, class Traits = BankTraits<Type>>
class BankInitArray : public Traits::ContainerType
{
    typedef typename Traits::NameType TypeNameType;

  protected:
    int Find(TypeNameType name);
    int Load(TypeNameType name);

  public:
    Type* New(TypeNameType name);
};

template <class Type, class Traits>
int BankInitArray<Type, Traits>::Find(TypeNameType name)
{
    for (int i = 0; i < this->Size(); i++)
    {
        Type* ii = this->Get(i);
        if (ii && !Traits::CompareNames(ii->GetName(), name))
        {
            return i;
        }
    }
    return -1;
}

template <class Type, class Traits>
int BankInitArray<Type, Traits>::Load(TypeNameType name)
{
    Type* item = new Type();
    item->Init(name);
    return this->Add(item);
}

template <class Type, class Traits>
Type* BankInitArray<Type, Traits>::New(TypeNameType name)
{
    int index = Find(name);
    if (index < 0)
    {
        index = Load(name);
    }
    if (index < 0)
    {
        return nullptr;
    }
    return this->Get(index);
}

template <class Type>
class IndexedBankInitArray : private BankInitArray<Type>
{
    struct HashName
    {
        size_t operator()(const char* name) const { return CalculateStringHashValueCI(name); }
    };

    struct EqualName
    {
        bool operator()(const char* a, const char* b) const { return strcmpi(a, b) == 0; }
    };

    struct Slot
    {
        RString name;
        int index;
    };

    std::unordered_map<const char*, Slot, HashName, EqualName> _names;

  public:
    Type* New(const char* name)
    {
        const auto existing = _names.find(name ? name : "");
        if (existing != _names.end())
            return this->Get(existing->second.index);

        const int index = this->Load(name);
        if (index < 0)
            return nullptr;
        auto* item = this->Get(index).GetRef();
        const RString publishedName = item->GetName();
        _names.try_emplace(publishedName.Data(), Slot{publishedName, index});
        return item;
    }

    void Clear()
    {
        _names.clear();
        BankInitArray<Type>::Clear();
    }
};

} // namespace Poseidon::Foundation
using ::Poseidon::Foundation::BankInitArray;
using ::Poseidon::Foundation::IndexedBankInitArray;



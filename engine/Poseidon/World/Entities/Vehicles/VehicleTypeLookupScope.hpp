#pragma once

#include <memory>

namespace Poseidon
{
class VehicleTypeBank;
class ParamEntry;
class ParamFile;
struct ViewPars;

class VehicleTypeLookupScope
{
    friend class VehicleTypeBank;

    struct Index;
    static thread_local Index* _current;

    std::unique_ptr<Index> _index;

  public:
    explicit VehicleTypeLookupScope(const VehicleTypeBank& bank, const ParamFile* config = nullptr);
    ~VehicleTypeLookupScope();

    static const ViewPars* FindView(const ParamEntry& entry);
};
} // namespace Poseidon

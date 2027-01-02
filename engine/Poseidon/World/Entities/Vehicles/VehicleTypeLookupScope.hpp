#pragma once

#include <memory>

namespace Poseidon
{
class VehicleTypeBank;

class VehicleTypeLookupScope
{
    friend class VehicleTypeBank;

    struct Index;
    static thread_local Index* _current;

    std::unique_ptr<Index> _index;

  public:
    explicit VehicleTypeLookupScope(const VehicleTypeBank& bank);
    ~VehicleTypeLookupScope();
};
} // namespace Poseidon

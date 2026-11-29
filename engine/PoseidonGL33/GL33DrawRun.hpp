#pragma once

#include <Poseidon/Graphics/Core/RenderState.hpp>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace Poseidon
{

// Queue flushes recorded in draw order while a run of alpha decals is open,
// with all their indices in one array for a single upload. Neighbouring
// flushes that share special flags, pass and either their array texture or,
// without one, their texture become one draw; nothing is reordered.
template <typename Texture>
class GL33DrawRun
{
  public:
    struct Draw
    {
        Texture* texture;
        unsigned int arrayTexture;
        int level;
        int special;
        PassId passId;
        int firstIndex;
        int indexCount;
    };

    bool Fits(int indexCount, int capacity) const { return static_cast<int>(_indices.size()) + indexCount <= capacity; }

    void Add(Texture* texture, unsigned int arrayTexture, int level, int special, PassId passId,
             const std::uint16_t* indices, int indexCount)
    {
        if (indexCount <= 0)
            return;
        const int first = static_cast<int>(_indices.size());
        _indices.insert(_indices.end(), indices, indices + indexCount);
        if (!_draws.empty())
        {
            Draw& last = _draws.back();
            const bool sameTexture =
                arrayTexture ? last.arrayTexture == arrayTexture : !last.arrayTexture && last.texture == texture;
            if (sameTexture && last.special == special && last.passId == passId)
            {
                last.level = std::min(last.level, level);
                last.indexCount += indexCount;
                return;
            }
        }
        _draws.push_back({texture, arrayTexture, level, special, passId, first, indexCount});
    }

    bool Empty() const { return _draws.empty(); }
    const std::vector<Draw>& Draws() const { return _draws; }
    const std::vector<std::uint16_t>& Indices() const { return _indices; }

    void Clear()
    {
        _draws.clear();
        _indices.clear();
    }

  private:
    std::vector<Draw> _draws;
    std::vector<std::uint16_t> _indices;
};

} // namespace Poseidon

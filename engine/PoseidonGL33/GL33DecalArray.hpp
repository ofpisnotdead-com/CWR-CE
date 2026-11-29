#pragma once

#include <vector>

namespace Poseidon
{

struct DecalFrameShape
{
    int width = 0;
    int height = 0;
    int levels = 0;
    int format = -1;
    bool interpolated = false;
};

// Most texels a stacked animation may hold in its top level, summed over frames.
constexpr long long kDecalArrayMaxTexels = 1ll << 22;

// The frames of an animated texture stack into one texture array when every
// frame has the same size, upload format and mip count, none is an
// interpolated texture, and the stack fits the layer and texel limits.
inline bool CanStackDecalFrames(const DecalFrameShape* frames, int count, int maxLayers)
{
    if (count < 2 || count > maxLayers)
        return false;
    const DecalFrameShape& first = frames[0];
    if (first.width <= 0 || first.height <= 0 || first.levels <= 0 || first.format < 0)
        return false;
    if (static_cast<long long>(first.width) * first.height * count > kDecalArrayMaxTexels)
        return false;
    for (int i = 0; i < count; i++)
    {
        const DecalFrameShape& f = frames[i];
        if (f.interpolated || f.width != first.width || f.height != first.height || f.levels != first.levels ||
            f.format != first.format)
            return false;
    }
    return true;
}

// Splits textures into stacks of identical shape, in first-seen order. A
// texture that matches no other one, or overflows the limits, stays out.
inline std::vector<std::vector<int>> GroupStackableTextures(const std::vector<DecalFrameShape>& shapes, int maxLayers)
{
    std::vector<std::vector<int>> groups;
    std::vector<bool> used(shapes.size(), false);
    for (size_t i = 0; i < shapes.size(); i++)
    {
        if (used[i])
            continue;
        std::vector<int> group{static_cast<int>(i)};
        std::vector<DecalFrameShape> members{shapes[i]};
        for (size_t j = i + 1; j < shapes.size() && static_cast<int>(group.size()) < maxLayers; j++)
        {
            if (used[j])
                continue;
            members.push_back(shapes[j]);
            if (CanStackDecalFrames(members.data(), static_cast<int>(members.size()), maxLayers))
                group.push_back(static_cast<int>(j));
            else
                members.pop_back();
        }
        if (group.size() < 2)
            continue;
        for (int index : group)
            used[static_cast<size_t>(index)] = true;
        groups.push_back(std::move(group));
    }
    return groups;
}

} // namespace Poseidon

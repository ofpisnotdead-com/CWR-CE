#pragma once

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

} // namespace Poseidon

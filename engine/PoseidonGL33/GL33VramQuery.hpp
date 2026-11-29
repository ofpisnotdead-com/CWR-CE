#pragma once

#include <cstring>

namespace Poseidon
{

struct GL33VramQueries
{
    bool nvxGpuMemoryInfo = false;
    bool atiMeminfo = false;
};

// Which video-memory queries a context offers, from its extension names.
template <typename GetExtension>
GL33VramQueries DetectVramQueries(int count, GetExtension getExtension)
{
    GL33VramQueries found;
    for (int i = 0; i < count; ++i)
    {
        const char* ext = getExtension(i);
        if (!ext)
            continue;
        if (std::strcmp(ext, "GL_NVX_gpu_memory_info") == 0)
            found.nvxGpuMemoryInfo = true;
        else if (std::strcmp(ext, "GL_ATI_meminfo") == 0)
            found.atiMeminfo = true;
    }
    return found;
}

} // namespace Poseidon

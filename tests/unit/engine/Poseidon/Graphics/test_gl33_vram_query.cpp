#include <catch2/catch_test_macros.hpp>

#include <PoseidonGL33/GL33VramQuery.hpp>

#include <vector>

namespace
{
Poseidon::GL33VramQueries Detect(const std::vector<const char*>& extensions)
{
    return Poseidon::DetectVramQueries(static_cast<int>(extensions.size()),
                                       [&](int i) { return extensions[static_cast<size_t>(i)]; });
}
} // namespace

TEST_CASE("VRAM queries report the memory-info extensions a context offers", "[Graphics][GL33][VramQuery]")
{
    const auto none = Detect({"GL_ARB_texture_storage", nullptr, "GL_KHR_debug"});
    CHECK_FALSE(none.nvxGpuMemoryInfo);
    CHECK_FALSE(none.atiMeminfo);

    const auto nvidia = Detect({"GL_KHR_debug", "GL_NVX_gpu_memory_info"});
    CHECK(nvidia.nvxGpuMemoryInfo);
    CHECK_FALSE(nvidia.atiMeminfo);

    const auto both = Detect({"GL_ATI_meminfo", "GL_NVX_gpu_memory_info"});
    CHECK(both.nvxGpuMemoryInfo);
    CHECK(both.atiMeminfo);
}

TEST_CASE("VRAM queries match whole extension names only", "[Graphics][GL33][VramQuery]")
{
    const auto partial = Detect({"GL_NVX_gpu_memory_info_ext", "GL_ATI_meminfo2"});
    CHECK_FALSE(partial.nvxGpuMemoryInfo);
    CHECK_FALSE(partial.atiMeminfo);
}

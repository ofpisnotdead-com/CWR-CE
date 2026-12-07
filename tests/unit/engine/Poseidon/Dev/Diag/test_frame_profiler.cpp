#include <catch2/catch_test_macros.hpp>
#include <Poseidon/Dev/Diag/FrameProfiler.hpp>

using Poseidon::Dev::FrameProfiler;

TEST_CASE("Frame profiler reports object-pass GPU time once a frame carries one", "[Dev][FrameProfiler]")
{
    FrameProfiler perf;
    perf.BeginFrame();
    perf.EndFrame(10, 2, 0, -1.0f);
    CHECK_FALSE(perf.HasGpuObjTimes());

    for (float ms : {2.0f, 4.0f, 6.0f})
    {
        perf.BeginFrame();
        perf.EndFrame(10, 2, 0, ms);
    }
    REQUIRE(perf.HasGpuObjTimes());
    CHECK(perf.GpuObjStats().maxMs == 6.0f);
    CHECK(perf.GpuObjStats().avgMs == 4.0f);
}

TEST_CASE("Frame profiler averages vertex refills per frame", "[Dev][FrameProfiler]")
{
    FrameProfiler perf;
    for (int refills : {100, 300})
    {
        perf.BeginFrame();
        perf.EndFrame(10, 2, refills, -1.0f);
    }
    CHECK(perf.AvgVertexRefills() == 200.0f);
}

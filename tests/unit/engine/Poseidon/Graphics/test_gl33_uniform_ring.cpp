#include <catch2/catch_test_macros.hpp>

#include <PoseidonGL33/GL33UniformRing.hpp>

TEST_CASE("Uniform ring hands out aligned, never overlapping slots", "[Graphics][GL33][UniformRing]")
{
    Poseidon::GL33UniformRingCursor ring(4096, 256);

    const auto first = ring.Next(1136);
    CHECK(first.offset == 0);
    CHECK(first.orphan);

    const auto second = ring.Next(432);
    CHECK(second.offset == 1280);
    CHECK_FALSE(second.orphan);

    const auto third = ring.Next(1136);
    CHECK(third.offset == 1792);
    CHECK_FALSE(third.orphan);
    CHECK(third.offset >= second.offset + 432);
}

TEST_CASE("Uniform ring orphans the buffer when the next slot does not fit", "[Graphics][GL33][UniformRing]")
{
    Poseidon::GL33UniformRingCursor ring(2048, 256);
    ring.Next(1000);

    const auto wrapped = ring.Next(1100);
    CHECK(wrapped.orphan);
    CHECK(wrapped.offset == 0);

    const auto after = ring.Next(100);
    CHECK_FALSE(after.orphan);
    CHECK(after.offset == 1280);
}

TEST_CASE("Uniform ring keeps the whole bound range inside the buffer", "[Graphics][GL33][UniformRing]")
{
    constexpr int Capacity = 4096;
    constexpr int Bound = 2048;
    Poseidon::GL33UniformRingCursor ring(Capacity, 256);

    // only the written bytes advance the ring, the unwritten rest of a bound range is reused
    for (int expected = 0; expected + Bound <= Capacity; expected += 256)
    {
        const auto slot = ring.Next(64, Bound);
        CHECK(slot.offset == expected);
        CHECK(slot.orphan == (expected == 0));
    }

    const auto wrapped = ring.Next(64, Bound);
    CHECK(wrapped.orphan);
    CHECK(wrapped.offset == 0);

    const auto batch = ring.Next(Bound, Bound);
    CHECK_FALSE(batch.orphan);
    CHECK(batch.offset == 256);
    CHECK(ring.Next(64, Bound).orphan);
}

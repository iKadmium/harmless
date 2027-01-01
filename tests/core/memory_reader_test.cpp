// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#include "test.h"

#include <harmless/core/reader.h>

#include <array>
#include <cstdint>
#include <limits>

using harmless::MemoryReader;

TEST(memory_reader_reads_in_range)
{
    const std::array<std::byte, 4> data{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
    MemoryReader reader(data);
    std::array<std::byte, 2> out{};
    REQUIRE(reader.read_at(2, out));
    CHECK(out[0] == std::byte{3});
    CHECK(out[1] == std::byte{4});
    CHECK(reader.read_at(4, std::span<std::byte>{}));
}

TEST(memory_reader_rejects_out_of_range)
{
    const std::array<std::byte, 4> data{};
    MemoryReader reader(data);
    std::array<std::byte, 2> out{};
    CHECK(!reader.read_at(3, out));
    CHECK(!reader.read_at(5, std::span<std::byte>{}));
    CHECK(!reader.read_at(std::numeric_limits<std::uint64_t>::max(), out));
}

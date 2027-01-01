// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#include "formats/rez_builder.h"
#include "test.h"

#include <harmless/formats/rez.h>

using harmless::MemoryReader;
using harmless::rez::Archive;
using harmless::rez::Error;
using namespace harmless::test;

namespace {

RezDir sample()
{
    RezDir root;
    root.files.push_back({"README", "TXT", bytes_of("hello"), {}, {}});
    RezDir worlds{"WORLDS", {}, {}};
    worlds.files.push_back({"MISSION1", "DAT", bytes_of("world"), {}, {}});
    RezDir single{"SINGLE", {}, {}};
    single.files.push_back({"A", "DTX", bytes_of("texture"), {}, {}});
    worlds.dirs.push_back(single);
    root.dirs.push_back(worlds);
    return root;
}

Error open_error(const std::vector<std::byte>& bytes)
{
    MemoryReader reader(bytes);
    auto archive = Archive::open(reader);
    return archive ? static_cast<Error>(-1) : archive.error();
}

} // namespace

TEST(rez_lists_nested_entries_in_order)
{
    const auto bytes = build_rez(sample());
    MemoryReader reader(bytes);
    auto archive = Archive::open(reader);
    REQUIRE(archive.has_value());
    const auto& e = archive->entries();
    REQUIRE(e.size() == 3);
    CHECK(e[0].path == "README.TXT");
    CHECK(e[1].path == "WORLDS\\MISSION1.DAT");
    CHECK(e[2].path == "WORLDS\\SINGLE\\A.DTX");
    CHECK(e[2].size == 7);
    CHECK(e[0].id == 1);
}

TEST(rez_find_ignores_case_and_separator)
{
    const auto bytes = build_rez(sample());
    MemoryReader reader(bytes);
    auto archive = Archive::open(reader);
    REQUIRE(archive.has_value());
    const auto* a = archive->find("worlds/single/a.dtx");
    REQUIRE(a != nullptr);
    CHECK(a->path == "WORLDS\\SINGLE\\A.DTX");
    CHECK(archive->find("\\ReadMe.txt") != nullptr);
    CHECK(archive->find("WORLDS") == nullptr);
    CHECK(archive->find("missing.dat") == nullptr);
}

TEST(rez_read_returns_file_bytes)
{
    const auto bytes = build_rez(sample());
    MemoryReader reader(bytes);
    auto archive = Archive::open(reader);
    REQUIRE(archive.has_value());
    auto data = archive->read(*archive->find("WORLDS\\MISSION1.DAT"));
    REQUIRE(data.has_value());
    CHECK(*data == bytes_of("world"));
}

TEST(rez_file_without_extension_has_no_dot)
{
    RezDir root;
    root.files.push_back({"NOEXT", "", bytes_of("x"), {}, {}});
    const auto bytes = build_rez(root);
    MemoryReader reader(bytes);
    auto archive = Archive::open(reader);
    REQUIRE(archive.has_value());
    REQUIRE(archive->entries().size() == 1);
    CHECK(archive->entries()[0].path == "NOEXT");
}

TEST(rez_description_is_skipped)
{
    RezDir root;
    root.files.push_back({"A", "TXT", bytes_of("a"), {}, "some description"});
    root.files.push_back({"B", "TXT", bytes_of("b"), {}, {}});
    const auto bytes = build_rez(root);
    MemoryReader reader(bytes);
    auto archive = Archive::open(reader);
    REQUIRE(archive.has_value());
    REQUIRE(archive->entries().size() == 2);
    CHECK(archive->entries()[1].path == "B.TXT");
}

TEST(rez_empty_archive_opens)
{
    const auto bytes = build_rez(RezDir{});
    MemoryReader reader(bytes);
    auto archive = Archive::open(reader);
    REQUIRE(archive.has_value());
    CHECK(archive->entries().empty());
}

TEST(rez_empty_directories_may_share_an_offset)
{
    // The builder gives consecutive empty directories the same offset, as
    // retail NOLF2 archives do.
    RezDir root;
    root.dirs.push_back(RezDir{"EMPTY1", {}, {}});
    root.dirs.push_back(RezDir{"EMPTY2", {}, {}});
    root.files.push_back({"A", "TXT", bytes_of("a"), {}, {}});
    const auto bytes = build_rez(root);
    const std::uint32_t root_at = get_u32(bytes, rez_root_offset_at);
    const std::size_t first_dir = 4 * 7 + 2 + 1; // after A.TXT's entry
    REQUIRE(get_u32(bytes, root_at + first_dir + 4) ==
            get_u32(bytes, root_at + first_dir + 16 + 7 + 4));
    MemoryReader reader(bytes);
    auto archive = Archive::open(reader);
    REQUIRE(archive.has_value());
    CHECK(archive->entries().size() == 1);
}

TEST(rez_duplicate_path_finds_first)
{
    RezDir root;
    root.files.push_back({"SAME", "TXT", bytes_of("first"), {}, {}});
    root.files.push_back({"same", "txt", bytes_of("second"), {}, {}});
    const auto bytes = build_rez(root);
    MemoryReader reader(bytes);
    auto archive = Archive::open(reader);
    REQUIRE(archive.has_value());
    CHECK(archive->entries().size() == 2);
    CHECK(archive->find("same.txt") == &archive->entries()[0]);
}

TEST(rez_rejects_other_files)
{
    CHECK(open_error(bytes_of("too short")) == Error::not_rez);
    auto bytes = build_rez(sample());
    bytes[2] = std::byte{'X'}; // break the "RezMgr" marker
    CHECK(open_error(bytes) == Error::not_rez);
}

TEST(rez_rejects_other_versions)
{
    CHECK(open_error(build_rez(sample(), 2)) == Error::unsupported_version);
}

TEST(rez_rejects_directory_outside_archive)
{
    auto bytes = build_rez(sample());
    set_u32(bytes, rez_root_size_at, get_u32(bytes, rez_root_size_at) + 1);
    CHECK(open_error(bytes) == Error::bad_extent);
}

TEST(rez_rejects_file_outside_archive)
{
    RezDir root;
    root.files.push_back({"BIG", "DAT", bytes_of("x"), 0x7FFFFFFFu, {}});
    CHECK(open_error(build_rez(root)) == Error::bad_extent);
}

TEST(rez_rejects_truncated_entry)
{
    auto bytes = build_rez(sample());
    // Cut the last byte of the root block: the final name loses its NUL.
    set_u32(bytes, rez_root_size_at, get_u32(bytes, rez_root_size_at) - 1);
    CHECK(open_error(bytes) == Error::corrupt_directory);
}

TEST(rez_rejects_directory_cycle)
{
    RezDir root;
    root.dirs.push_back(RezDir{"LOOP", {}, {}});
    auto bytes = build_rez(root);
    // The root's only entry is LOOP; point it back at the root.
    const std::uint32_t root_at = get_u32(bytes, rez_root_offset_at);
    set_u32(bytes, root_at + 4, root_at);
    set_u32(bytes, root_at + 8, get_u32(bytes, rez_root_size_at));
    CHECK(open_error(bytes) == Error::corrupt_directory);
}

TEST(fold_path_normalises_game_paths)
{
    CHECK(harmless::fold_path("/Worlds/A.DAT") == "worlds\\a.dat");
    CHECK(harmless::fold_path("\\\\X") == "x");
}

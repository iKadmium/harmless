// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#include "formats/iso_builder.h"
#include "formats/rez_builder.h"
#include "test.h"

#include <harmless/formats/iso9660.h>
#include <harmless/formats/rez.h>

using harmless::MemoryReader;
using harmless::iso9660::Error;
using harmless::iso9660::Image;
using namespace harmless::test;

namespace {

IsoDir sample()
{
    IsoDir root;
    root.files.push_back({"Setup.exe", bytes_of("setup"), {}, {}});
    root.files.push_back({"README", bytes_of("readme"), "README.", {}});
    IsoDir data{"Data", {}, {}};
    data.files.push_back({"Game.rez", bytes_of("archive"), {}, {}});
    IsoDir deep{"Deep", {}, {}};
    deep.files.push_back({"x.txt", bytes_of("x"), {}, {}});
    data.dirs.push_back(deep);
    root.dirs.push_back(data);
    return root;
}

Error open_error(const std::vector<std::byte>& bytes)
{
    MemoryReader reader(bytes);
    auto image = Image::open(reader);
    return image ? static_cast<Error>(-1) : image.error();
}

std::uint32_t root_lba(const std::vector<std::byte>& img)
{
    return iso_get_u32(img, iso_root_record_at + 2);
}

} // namespace

TEST(iso_lists_primary_names_without_versions)
{
    const auto img = build_iso(sample());
    MemoryReader reader(img);
    auto image = Image::open(reader);
    REQUIRE(image.has_value());
    CHECK(!image->joliet());
    const auto& e = image->entries();
    REQUIRE(e.size() == 4);
    CHECK(e[0].path == "SETUP.EXE");
    CHECK(e[1].path == "README"); // stored as "README.;1"
    CHECK(e[2].path == "DATA\\GAME.REZ");
    CHECK(e[3].path == "DATA\\DEEP\\X.TXT");
}

TEST(iso_prefers_joliet_names)
{
    IsoDir root;
    root.files.push_back({"LongFileName.txt", bytes_of("long"), "LONGFI~1.TXT", {}});
    const auto img = build_iso(root, true);
    MemoryReader reader(img);
    auto image = Image::open(reader);
    REQUIRE(image.has_value());
    CHECK(image->joliet());
    REQUIRE(image->entries().size() == 1);
    CHECK(image->entries()[0].path == "LongFileName.txt");
    CHECK(image->find("longfilename.TXT") != nullptr);
}

TEST(iso_reads_file_contents)
{
    const auto img = build_iso(sample(), true);
    MemoryReader reader(img);
    auto image = Image::open(reader);
    REQUIRE(image.has_value());
    const auto* e = image->find("data/deep/X.TXT");
    REQUIRE(e != nullptr);
    auto file = image->open_file(*e);
    std::vector<std::byte> out(file.size());
    REQUIRE(file.read_at(0, out));
    CHECK(out == bytes_of("x"));
    std::byte one{};
    CHECK(!file.read_at(1, std::span<std::byte>(&one, 1)));
}

TEST(iso_directory_may_span_sectors)
{
    IsoDir root;
    for (int i = 0; i < 100; ++i) {
        root.files.push_back({"file_number_" + std::to_string(i) + ".dat", bytes_of("d"), {}, {}});
    }
    const auto img = build_iso(root, true);
    MemoryReader reader(img);
    auto image = Image::open(reader);
    REQUIRE(image.has_value());
    CHECK(image->entries().size() == 100);
    CHECK(image->find("file_number_99.dat") != nullptr);
}

TEST(iso_rez_inside_image)
{
    RezDir rez_root;
    rez_root.files.push_back({"MISSION1", "DAT", bytes_of("world"), {}, {}});
    IsoDir root;
    IsoDir data{"Data", {}, {}};
    data.files.push_back({"GAME.REZ", build_rez(rez_root), {}, {}});
    root.dirs.push_back(data);
    const auto img = build_iso(root);

    MemoryReader reader(img);
    auto image = Image::open(reader);
    REQUIRE(image.has_value());
    const auto* e = image->find("Data\\game.rez");
    REQUIRE(e != nullptr);
    auto file = image->open_file(*e);
    auto archive = harmless::rez::Archive::open(file);
    REQUIRE(archive.has_value());
    auto bytes = archive->read(*archive->find("mission1.dat"));
    REQUIRE(bytes.has_value());
    CHECK(*bytes == bytes_of("world"));
}

TEST(iso_rejects_other_files)
{
    CHECK(open_error(bytes_of("short")) == Error::not_iso);
    auto img = build_iso(sample());
    img[iso_pvd_at + 1] = std::byte{'X'};
    CHECK(open_error(img) == Error::not_iso);
}

TEST(iso_rejects_other_block_sizes)
{
    auto img = build_iso(sample());
    img[iso_pvd_at + 128] = std::byte{0x00};
    img[iso_pvd_at + 129] = std::byte{0x02}; // 512
    CHECK(open_error(img) == Error::unsupported);
}

TEST(iso_rejects_multi_extent_files)
{
    IsoDir root;
    root.files.push_back({"A.TXT", bytes_of("a"), {}, {}});
    auto img = build_iso(root);
    img[root_lba(img) * iso_sector + iso_first_child_record + 25] |= std::byte{0x80};
    CHECK(open_error(img) == Error::unsupported);
}

TEST(iso_rejects_file_outside_image)
{
    IsoDir root;
    root.files.push_back({"BIG.DAT", bytes_of("x"), {}, 0x7FFFFFFFu});
    CHECK(open_error(build_iso(root)) == Error::bad_extent);
}

TEST(iso_rejects_directory_cycle)
{
    IsoDir root;
    root.dirs.push_back(IsoDir{"LOOP", {}, {}});
    auto img = build_iso(root);
    const std::uint32_t lba = root_lba(img);
    iso_set_u32_both(img, lba * iso_sector + iso_first_child_record + 2, lba);
    CHECK(open_error(img) == Error::corrupt_directory);
}

TEST(iso_rejects_truncated_record)
{
    IsoDir root;
    root.files.push_back({"A.TXT", bytes_of("a"), {}, {}});
    auto img = build_iso(root);
    // A record length that runs past the directory's end.
    img[root_lba(img) * iso_sector + iso_first_child_record] = std::byte{0xFF};
    iso_set_u32_both(img, iso_root_record_at + 10, iso_first_child_record + 40);
    CHECK(open_error(img) == Error::corrupt_directory);
}

/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <catch.hpp>
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <random>
#include <string_view>
#include <system_error>
#include "core/io/disk_filesystem_provider.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/builtin_registry.hpp"
#include "core/resources/tar_filesystem_provider.hpp"

namespace {
constexpr std::string_view toc = R"({"bookName" : "Test","dbVersion" : "2"})";

// A unique temporary directory removed on destruction.
struct TempDir {
  std::filesystem::path path;

  TempDir() {
    std::random_device rd;
    const auto suffix = fmt::format("pepp_test_{:08x}{:08x}", rd(), rd());
    path = std::filesystem::temp_directory_path() / suffix;
    std::filesystem::create_directories(path);
  }
  ~TempDir() {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
  }
  TempDir(const TempDir &) = delete;
  TempDir &operator=(const TempDir &) = delete;
};

void write_file(const std::filesystem::path &path, std::string_view content) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  REQUIRE(out.is_open());
  out.write(content.data(), static_cast<std::streamsize>(content.size()));
  REQUIRE(out.good());
}
} // namespace

TEST_CASE("Registry using external data", "[scope:core][scope:core.io][kind:unit][arch:*]") {
  SECTION("Loads manifest from a directory") {
    TempDir dir;
    write_file(dir.path / "csde" / "toc.json", toc);
    auto fs = pepp::make_figure_filesystem(dir.path);
    auto reg = pepp::BuiltinRegistry(std::move(fs));

    REQUIRE(reg.books().size() == 1);
  }
  SECTION("Can load default books") {
    auto fs = pepp::TarFilesystemProvider::embedded();
    auto reg = pepp::BuiltinRegistry(std::move(fs));
    REQUIRE(reg.books().size() == 3);
    // TODO: CS4E still has no figures and would fail the next line.
    // for (const auto &book : reg.books()) CHECK(!book->figures().empty());
  }
  SECTION("Reads regular files, only inside a nonempty base") {
    TempDir dir;
    write_file(dir.path / "books" / "inner.txt", "inner");
    write_file(dir.path / "books" / "empty.txt", "");
    write_file(dir.path / "outer.txt", "outer\r\n");
    auto fs = pepp::make_figure_filesystem(dir.path / "books");
    CHECK(fs->read_file("inner.txt") == "inner");
    CHECK(fs->read_file((dir.path / "books" / "inner.txt").string()) == "inner");
    CHECK(fs->read_file("empty.txt") == "");
    CHECK(!fs->read_file(".").has_value());
    CHECK(!fs->read_file("../outer.txt").has_value());
    CHECK(!fs->read_file((dir.path / "outer.txt").string()).has_value());
    CHECK(fs->enumerate_files("..").empty());
    CHECK(fs->dir_of("..").empty());
    const pepp::bts::DiskFilesystemProvider disk({});
    CHECK(disk.read_file((dir.path / "outer.txt").string()) == "outer\r\n");
    const auto children = disk.enumerate_files(dir.path.string());
    REQUIRE(children.size() == 2);
    CHECK(disk.read_file(children.back()) == "outer\r\n");
  }
}

TEST_CASE("Registry using malformed external data", "[scope:core][scope:core.io][kind:unit][arch:*][!throws]") {
  SECTION("Does not crash on malformed TOC") {
    TempDir dir;
    write_file(dir.path / "csde" / "toc.json", "{");
    auto fs = pepp::make_figure_filesystem(dir.path);
    auto reg = pepp::BuiltinRegistry(std::move(fs));
    REQUIRE(reg.books().size() == 0);
  }
  SECTION("Does not crash on malformed figure") {
    TempDir dir;
    write_file(dir.path / "csde" / "toc.json", toc);
    write_file(dir.path / "csde" / "ch01" / "manifest.json", "{");
    auto fs = pepp::make_figure_filesystem(dir.path);
    auto reg = pepp::BuiltinRegistry(std::move(fs));
    REQUIRE(reg.books().size() == 1);
    auto book = reg.find_book("Test");
    REQUIRE(book != nullptr);
    REQUIRE(book->figures().empty());
  }
}

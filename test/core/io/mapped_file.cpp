/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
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

#include "core/io/mapped_file.hpp"
#include <catch.hpp>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <numeric>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace {
using pepp::bts::BufferedFile;
using pepp::bts::MappedFile;

void write_file(const std::string &path, const std::vector<u8> &bytes) {
  std::ofstream(path, std::ios::binary)
      .write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

std::vector<u8> read_file(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

std::vector<u8> bytes_of(bits::span<const u8> span) { return {span.begin(), span.end()}; }
} // namespace

// MappedFile returns a BufferedFile only if mapping fails, so test BufferedFile directly.
TEMPLATE_TEST_CASE("Slices of a file", "[scope:core][scope:core.io][kind:unit][arch:*]", MappedFile, BufferedFile) {
  const std::string path = "slices.bin";
  std::vector<u8> initial(16);
  std::iota(initial.begin(), initial.end(), u8(0));
  write_file(path, initial);

  SECTION("Overlapping slices share data") {
    auto file = TestType::open_readwrite(path);
    auto a = file->slice(0, 8), b = file->slice(4, 8);
    a->get()[5] = 0xEE;
    CHECK(b->get()[1] == 0xEE);
    a->flush();
    auto expected = initial;
    expected[5] = 0xEE;
    CHECK(read_file(path) == expected);
    b->get()[7] = 0xDD;
    if constexpr (std::is_same_v<TestType, BufferedFile>) {
      // The first slice ends before offset 11, so flushing it must not write that byte.
      a->flush();
      CHECK(read_file(path) == expected);
    }
    b->flush();
    expected[11] = 0xDD;
    CHECK(read_file(path) == expected);
  }

  SECTION("Read-only slices do not extend file") {
    const auto file = TestType::open_readonly(path);
    CHECK(file->size() == 16);
    const auto slice = std::as_const(*file).slice(12, 8);
    CHECK(slice->readonly());
    CHECK(slice->size() == 8);
    CHECK(bytes_of(slice->get()) == std::vector<u8>{12, 13, 14, 15});
    CHECK(read_file(path) == initial);
  }

  SECTION("Truncating & resizing zero-fill") {
    auto truncated = TestType::open_truncated(path, 4);
    CHECK(read_file(path) == std::vector<u8>(4));
    const auto slice = truncated->slice(0, 4);
    slice->get()[3] = 9;
    slice->flush();
    CHECK(read_file(path) == std::vector<u8>{0, 0, 0, 9});
    auto grown = TestType::open_readwrite(path, 6);
    CHECK(bytes_of(grown->slice(0, 6)->get()) == std::vector<u8>{0, 0, 0, 9, 0, 0});
    CHECK(read_file(path).size() == 6);
  }

  SECTION("Create a missing file") {
    std::filesystem::remove(path);
    const auto slice = TestType::open_readwrite(path, 3)->slice(0, 3);
    slice->get()[1] = 9;
    slice->flush();
    CHECK(read_file(path) == std::vector<u8>{0, 9, 0});
  }
}

TEST_CASE("Reading a missing file throws", "[scope:core][scope:core.io][kind:unit][arch:*][!throws]") {
  std::filesystem::remove("slices_missing.bin");
  CHECK_THROWS(MappedFile::open_readonly("slices_missing.bin"));
}

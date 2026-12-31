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

#include "core/io/in_memory_filesystem_provider.hpp"
#include <catch/catch.hpp>
#include <fstream>
#include <string>
#include <vector>
#include "core/io/disk_filesystem_provider.hpp"

TEST_CASE("InMemoryFilesystemProvider", "[scope:core][scope:core.io][kind:unit][arch:*]") {
  using pepp::bts::DiskFilesystemProvider;
  using pepp::bts::InMemoryFilesystemProvider;

  SECTION("Normalization collapses dots, slashes, and backslashes") {
    CHECK(InMemoryFilesystemProvider::normalize_path("/sys//include/./stdint.h") == "/sys/include/stdint.h");
    CHECK(InMemoryFilesystemProvider::normalize_path("/a/b/../c/foo.h") == "/a/c/foo.h");
    CHECK(InMemoryFilesystemProvider::normalize_path("src\\sub\\..\\hdr.h") == "src/hdr.h");
    CHECK(InMemoryFilesystemProvider::normalize_path("/../../etc/x.h") == "/etc/x.h");
    CHECK(InMemoryFilesystemProvider::normalize_path("../hdr.h") == "../hdr.h");
    CHECK(InMemoryFilesystemProvider::normalize_path(".") == ".");
  }

  SECTION("fallback provider supplies files absent from memory") {
    std::ofstream("vfs_fallback.h", std::ios::binary) << "disk";
    const DiskFilesystemProvider disk({});
    InMemoryFilesystemProvider vfs;
    vfs.add_file("/mem/a.h", "mem");
    vfs.set_fallback(disk);

    CHECK(*vfs.read_file("/mem/a.h") == "mem");
    const auto disk_contents = vfs.read_file("vfs_fallback.h");
    REQUIRE(disk_contents != nullptr);
    CHECK(*disk_contents == "disk");
    CHECK(vfs.read_file("vfs_missing.h") == nullptr);
    CHECK(vfs.read_file("vfs_fallback.h") == disk_contents);
  }

  SECTION("a directory lists its own children and those of the fallback provider") {
    InMemoryFilesystemProvider lower, upper;
    lower.add_file("/mem/a.h", "");
    lower.add_file("/mem/sub/b.h", "");
    upper.add_file("/mem/sub/c.h", "");
    upper.add_file("/memory.h", "");
    upper.set_fallback(lower);
    CHECK(upper.enumerate_files("/mem/") == std::vector<std::string>{"/mem/a.h", "/mem/sub"});
    CHECK(upper.enumerate_files("/mem/sub") == std::vector<std::string>{"/mem/sub/b.h", "/mem/sub/c.h"});
    CHECK(upper.enumerate_files("/mem/a.h").empty());
  }
}

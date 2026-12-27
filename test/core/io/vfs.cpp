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

#include "core/io/vfs.hpp"
#include <catch/catch.hpp>
#include <fstream>
#include "core/io/disk_filesystem_provider.hpp"

TEST_CASE("VirtualFS", "[scope:core][scope:core.io][kind:unit][arch:*]") {
  using pepp::bts::DiskFilesystemProvider;
  using pepp::bts::VirtualFS;

  SECTION("Normalization collapses dots, slashes, and backslashes") {
    CHECK(VirtualFS::normalize_path("/sys//include/./stdint.h") == "/sys/include/stdint.h");
    CHECK(VirtualFS::normalize_path("/a/b/../c/foo.h") == "/a/c/foo.h");
    CHECK(VirtualFS::normalize_path("src\\sub\\..\\hdr.h") == "src/hdr.h");
    CHECK(VirtualFS::normalize_path("/../../etc/x.h") == "/etc/x.h");
    CHECK(VirtualFS::normalize_path("../hdr.h") == "../hdr.h");
    CHECK(VirtualFS::normalize_path(".") == ".");
  }

  SECTION("fallback provider supplies files absent from memory") {
    std::ofstream("vfs_fallback.h", std::ios::binary) << "disk";
    const DiskFilesystemProvider disk({});
    VirtualFS vfs;
    vfs.add_file("/mem/a.h", "mem");
    vfs.set_fallback(disk);

    CHECK(*vfs.read_file("/mem/a.h") == "mem");
    const auto disk_contents = vfs.read_file("vfs_fallback.h");
    REQUIRE(disk_contents != nullptr);
    CHECK(*disk_contents == "disk");
    CHECK(vfs.read_file("vfs_missing.h") == nullptr);
    CHECK(vfs.exists("vfs_fallback.h"));
    CHECK(vfs.read_file("vfs_fallback.h") == disk_contents);
  }
}

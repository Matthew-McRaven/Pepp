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

#include "core/langs/c/vfs.hpp"
#include <catch/catch.hpp>

TEST_CASE("C VirtualFS", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using pepp::tc::c::VirtualFS;

  SECTION("Normalization collapses dots, slashes, and backslashes") {
    CHECK(VirtualFS::normalize_path("/sys//include/./stdint.h") == "/sys/include/stdint.h");
    CHECK(VirtualFS::normalize_path("/a/b/../c/foo.h") == "/a/c/foo.h");
    CHECK(VirtualFS::normalize_path("src\\sub\\..\\hdr.h") == "src/hdr.h");
    CHECK(VirtualFS::normalize_path("/../../etc/x.h") == "/etc/x.h");
    CHECK(VirtualFS::normalize_path("../hdr.h") == "../hdr.h");
    CHECK(VirtualFS::normalize_path(".") == ".");
  }

  SECTION("fallback reader supplies files absent from memory") {
    VirtualFS vfs;
    vfs.add_file("/mem/a.h", "mem");
    int reads = 0;
    vfs.set_fallback([&reads](std::string_view path) -> std::optional<std::string> {
      if (path == "/disk/b.h") {
        ++reads;
        return std::string("disk");
      }
      return std::nullopt;
    });

    CHECK(*vfs.read("/mem/a.h") == "mem");
    CHECK(*vfs.read("/disk/b.h") == "disk");
    CHECK(vfs.read("/disk/missing.h") == nullptr);
    // exists() reuses the contents that read() cached.
    CHECK(vfs.exists("/disk/b.h"));
    CHECK(reads == 1);
  }
}

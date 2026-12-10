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

  SECTION("quoted and angled includes follow C search order") {
    VirtualFS vfs;
    vfs.add_file("/proj/src/local.h", "/* local */");
    vfs.add_file("/proj/inc/shared.h", "/* quote */");
    vfs.add_file("/sys/shared.h", "/* sys */");
    vfs.add_file("/sys/stdint.h", "/* stdint */");

    const std::vector<std::string> quote_dirs{"/proj/inc"};
    const std::vector<std::string> sys_dirs{"/sys"};

    const auto local = vfs.resolve_include("local.h", "/proj/src/main.c", quote_dirs, sys_dirs, false);
    REQUIRE(local);
    CHECK(local->path == "/proj/src/local.h");
    CHECK(!local->search_index);
    const auto quoted = vfs.resolve_include("shared.h", "/proj/src/main.c", quote_dirs, sys_dirs, false);
    REQUIRE(quoted);
    CHECK(quoted->path == "/proj/inc/shared.h");
    CHECK(quoted->search_index == 0);
    const auto angled = vfs.resolve_include("shared.h", "/proj/src/main.c", quote_dirs, sys_dirs, true);
    REQUIRE(angled);
    CHECK(angled->path == "/sys/shared.h");
    CHECK(angled->search_index == 1);
    // A set first_search_index skips the includer's directory and any earlier search directory.
    const auto next = vfs.resolve_include("shared.h", "/proj/inc/shared.h", quote_dirs, sys_dirs, false, 1);
    REQUIRE(next);
    CHECK(next->path == "/sys/shared.h");
    CHECK(!vfs.resolve_include("local.h", "/proj/src/main.c", quote_dirs, sys_dirs, true));
    CHECK(!vfs.resolve_include("local.h", "/proj/src/main.c", quote_dirs, sys_dirs, false, 0));
    CHECK(!vfs.resolve_include("missing.h", "/proj/src/main.c", quote_dirs, sys_dirs, false));
  }

  SECTION("fallback reader supplies files absent from memory") {
    VirtualFS vfs;
    vfs.add_file("/mem/a.h", "mem");
    vfs.set_fallback([](std::string_view path) -> std::optional<std::string> {
      if (path == "/disk/b.h") return std::string("disk");
      return std::nullopt;
    });

    CHECK(*vfs.read("/mem/a.h") == "mem");
    CHECK(*vfs.read("/disk/b.h") == "disk");
    CHECK(vfs.read("/disk/missing.h") == nullptr);
  }
}

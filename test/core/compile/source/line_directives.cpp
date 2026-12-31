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

#include "core/compile/source/line_directives.hpp"
#include <catch/catch.hpp>

TEST_CASE("C line directives retain the presumed file when the name is omitted",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using pepp::tc::support::LineDirectives;
  using pepp::tc::support::SourceFileID;

  LineDirectives directives;
  const SourceFileID physical_file{1};
  const SourceFileID presumed_file{2};
  directives.add(physical_file, 10, {presumed_file, 30});
  directives.add(physical_file, 5, {{}, 15});
  directives.add(physical_file, 10, {{}, 40});
  directives.add(physical_file, 15, {{}, 55});

  const auto before_rename = directives.presumed_location(physical_file, 5);
  CHECK(before_rename.file == physical_file);
  CHECK(before_rename.line == 15);
  const auto replacement = directives.presumed_location(physical_file, 10);
  CHECK(replacement.file == presumed_file);
  CHECK(replacement.line == 40);
  const auto later = directives.presumed_location(physical_file, 17);
  CHECK(later.file == presumed_file);
  CHECK(later.line == 57);
}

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

#include "core/driver/executable.hpp"
#include <catch/catch.hpp>
#include <string>
#include <utility>
#include "core/link/link_options.hpp"

TEST_CASE("C sources in an executable", "[scope:core][scope:core.driver][kind:int][arch:pep10][!throws]") {
  using namespace pepp::tc;

  const auto build = [](std::string header) {
    CSource main_source{.name = "main.c", .source = R"(#include <stddef.h>
#include "answer.h"
int main(void) {
  size_t answer = ANSWER;
  return (int)answer;
}
)"};
    main_source.vfs.add_file("answer.h", std::move(header));
    ExecutableSpec spec;
    spec.sources.push_back(AssemblySource{"start.pep", Pep10DriverOptions{}, {}, "CALL main\n"});
    spec.sources.push_back(std::move(main_source));
    spec.link.inputs.push_back({pepp::link::LinkInput::Script{pepp::link::pep_user_script()}});
    return assemble_and_link(std::move(spec));
  };
  CHECK(build("#define ANSWER 42\n").ok());

  auto rejected = build("#define ANSWER 42\nint broken = undeclared;\n");
  CHECK_FALSE(rejected.ok());
  CHECK_FALSE(rejected.link.has_value());
  std::size_t message_count = 0;
  rejected.for_each_diagnostic([&](const SourceDiagnostic &diagnostic) {
    ++message_count;
    CHECK(diagnostic.source == 1u);
    CHECK(diagnostic.file == "answer.h");
    CHECK(diagnostic.line == 2);
  });
  CHECK(message_count > 0);
}

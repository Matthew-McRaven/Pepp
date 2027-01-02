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
#pragma once
#include <catch.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/langs/asmb/parse/parser.hpp"

namespace asmb_test {

using namespace pepp::tc;

// A lambda, since argument-dependent lookup would pick std::data over a function for a std::string.
inline constexpr auto data = [](std::string_view text) { return support::SeekableData{text}; };

// Returns each diagnostic as "<line>: <message>", in source order.
inline std::vector<std::string> diagnostics_in(const DiagnosticTable &diag) {
  std::vector<std::string> ret;
  for (const auto &[location, diagnostic] : diag)
    ret.push_back(std::to_string(location.physical_line()) + ": " + diagnostic.message);
  return ret;
}

// Returns the lines of the text. The test fails if the parser reports a diagnostic.
template <typename Parser, typename... Options>
std::span<MachineIR *const> parse(asmb::Context &ctx, std::string_view text, const Options &...options) {
  DiagnosticTable diag;
  const auto lines = Parser(ctx, data(text), options...).parse(diag);
  CAPTURE(text);
  REQUIRE(diagnostics_in(diag) == std::vector<std::string>{});
  return lines;
}

// Returns the only line of the text. The test fails unless it is a Line.
template <typename Line, typename Parser> Line *parse_line(asmb::Context &ctx, std::string_view text) {
  const auto lines = parse<Parser>(ctx, text);
  CAPTURE(text);
  REQUIRE(lines.size() == 1);
  auto *line = dynamic_cast<Line *>(lines[0]);
  REQUIRE(line);
  return line;
}

// Returns the diagnostics reported for the text.
template <typename Parser, typename... Options>
std::vector<std::string> parse_errors(asmb::Context &ctx, std::string_view text, const Options &...options) {
  DiagnosticTable diag;
  (void)Parser(ctx, data(text), options...).parse(diag);
  return diagnostics_in(diag);
}

} // namespace asmb_test

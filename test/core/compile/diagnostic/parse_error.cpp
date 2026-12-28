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

#include "core/compile/diagnostic/parse_error.hpp"
#include <catch/catch.hpp>
#include <stdexcept>
#include "core/langs/expr/error.hpp"

TEST_CASE("Parse error", "[scope:core][scope:core.compile][kind:unit][arch:*][!throws]") {
  using namespace pepp::tc;
  using enum expr::UnaryError;
  using SyntaxError = ParseError<expr::ErrorCode>;
  const support::SourceLocation where{{}, support::Location(3, 1)};

  try {
    throw SyntaxError(Symbol_NoValue, where, "x");
  } catch (const std::runtime_error &caught) {
    CHECK(caught.what() == to_string(Symbol_NoValue, "x"));
    const auto &error = dynamic_cast<const SyntaxError &>(caught);
    CHECK(error.code == expr::ErrorCode{Symbol_NoValue});
    CHECK(error.location == where);
    CHECK(error.argument == "x");
  }
}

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

#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include "core/compile/source/source_table.hpp"

namespace pepp::tc {

// A syntax error thrown by a parser. The namespace of its code must declare to_string(code, argument).
template <typename Code> struct ParseError : std::runtime_error {
  ParseError(Code code, support::SourceLocation location, std::string_view argument = {})
      : std::runtime_error(to_string(code, argument)), code(std::move(code)), location(location), argument(argument) {}

  Code code;
  // May be invalid when the parser cannot determine the source of the error.
  support::SourceLocation location;
  std::string argument;
};

} // namespace pepp::tc

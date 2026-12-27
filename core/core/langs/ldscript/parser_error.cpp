/*
 * Copyright (c) 2026. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "core/langs/ldscript/parser_error.hpp"
#include "core/macros.hpp"
#include "fmt/format.h"

std::string pepp::tc::ldscript::to_string(NullaryError err) {
  switch (err) {
  case NullaryError::Name_Expected: return "expected a name";
  case NullaryError::Expression_Expected: return "expected an expression";
  }
  PEPP_UNREACHABLE();
}

std::string pepp::tc::ldscript::to_string(UnaryError err, std::string_view arg) {
  switch (err) {
  case UnaryError::Token_Expected: return fmt::format("expected \"{}\"", arg);
  case UnaryError::Token_Invalid: return fmt::format("unrecognized token: {}", arg);
  case UnaryError::Format_Unknown: return fmt::format("unknown output format \"{}\"", arg);
  case UnaryError::Architecture_Unknown: return fmt::format("unknown architecture \"{}\"", arg);
  case UnaryError::Expression_Invalid: return fmt::format("invalid expression: {}", arg);
  }
  PEPP_UNREACHABLE();
}

std::string pepp::tc::ldscript::to_string(const ParserErrorCode &code, std::string_view arg) {
  if (const auto *nullary = std::get_if<NullaryError>(&code)) return to_string(*nullary);
  return to_string(std::get<UnaryError>(code), arg);
}

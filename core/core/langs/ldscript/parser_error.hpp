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
#pragma once
#include <string>
#include <string_view>
#include <variant>
#include "core/compile/diagnostic/parse_error.hpp"
#include "core/integers.h"

namespace pepp::tc::ldscript {

enum class NullaryError : u8 {
  Name_Expected, // Expected a symbol, section, or file name.
  Expression_Expected,
};
enum class UnaryError : u8 {
  Token_Expected, // Argument is the missing token (e.g., ;, =).
  Token_Invalid,
  Format_Unknown,
  Architecture_Unknown,
  Expression_Invalid, // Argument is the expression parser's message.
};
using ParseErrorCode = std::variant<NullaryError, UnaryError>;

std::string to_string(NullaryError err);
std::string to_string(UnaryError err, std::string_view arg);
std::string to_string(const ParseErrorCode &code, std::string_view arg);

using ParseError = pepp::tc::ParseError<ParseErrorCode>;

} // namespace pepp::tc::ldscript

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
#include <cstddef>
#include "core/compile/conditional_stack.hpp"

namespace pepp::tc::lex {
struct AsmbToken;
}

namespace pepp::tc::parser {

// The assembler's .IF, .ELSEIF, .ELSE, and .ENDIF groups, with the check for ending a skip.
class Conditionals : public ConditionalStack {
public:
  // Track nesting for a token read while skipping. Returns true if the token is an .ELSEIF or .ELSE at the depth where
  // skipping began with no group taken yet, or the .ENDIF closing that depth. The caller then parses the token.
  bool resumes_at(const lex::AsmbToken &token, std::size_t skip_depth);
};

} // namespace pepp::tc::parser

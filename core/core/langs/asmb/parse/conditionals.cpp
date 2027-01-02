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
#include "core/langs/asmb/parse/conditionals.hpp"
#include "core/langs/asmb/parse/token.hpp"
#include "core/text/ascii.hpp"

bool pepp::tc::asmb::Conditionals::resumes_at(const Token &token, std::size_t skip_depth) {
  if (!token.is_category(Category::Directive)) return false;
  const auto dot = bits::to_upper(token.text);
  // A nested conditional inside a skipped branch is skipped entirely but still needs to be counted due to endif.
  if (dot == "IF") on_if(false);
  // Resume even after a taken group, since the parser reports a repeated .ELSE.
  else if (dot == "ELSEIF" || dot == "ELSE") return skip_depth == depth();
  else if (dot == "ENDIF") {
    // A nested group is open, so the stack cannot be empty.
    if (skip_depth < depth()) (void)on_endif();
    else return true;
  }
  return false;
}

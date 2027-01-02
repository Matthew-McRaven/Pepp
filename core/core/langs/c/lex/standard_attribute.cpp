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
#include "core/langs/c/lex/standard_attribute.hpp"
#include <algorithm>
#include "core/langs/c/lex/identifier.hpp"

namespace pepp::tc::c {

std::optional<StandardAttribute> find_standard_attribute(std::string_view token) {
  // Treat __attr__ as attr (C23 6.7.12p4), and _Noreturn as noreturn (C23 6.7.12.6p1).
  const auto stripped = strip_underscores(token);
  const auto name = stripped == "_Noreturn" ? std::string_view("noreturn") : stripped;
  const auto found = std::ranges::find(standard_attributes, name, &StandardAttributeInfo::name);
  if (found == standard_attributes.end()) return std::nullopt;
  else return static_cast<StandardAttribute>(found - standard_attributes.begin());
}

} // namespace pepp::tc::c

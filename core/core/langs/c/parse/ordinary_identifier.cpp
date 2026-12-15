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

#include "core/langs/c/parse/ordinary_identifier.hpp"

namespace pepp::tc::c {

std::expected<void, ParseErrorCode> check_redeclaration(const OrdinaryIdentifier &previous,
                                                        const OrdinaryIdentifier &next, CStd standard) {
  if (previous.index() != next.index()) return std::unexpected(ParseErrorCode::RedeclaredKind);
  else if (std::holds_alternative<ObjectName>(next)) return {}; // TODO: reject incompatible object types in item 10.
  else if (std::get<TypedefName>(previous).type != std::get<TypedefName>(next).type)
    return std::unexpected(ParseErrorCode::ConflictingTypedef);
  else if (standard < CStd::C11) return std::unexpected(ParseErrorCode::TypedefRedefinitionRequiresC11); // C11 6.7p3
  else return {};
}

} // namespace pepp::tc::c

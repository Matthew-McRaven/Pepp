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

#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/layout.hpp"

namespace pepp::tc::c {

std::optional<ssa::ValueClass> value_class_of(TypeRef type, const DataLayout &layout) noexcept {
  if (is_pointer(type)) return ssa::pointer_class(layout);
  const auto traits = integer_traits(type);
  const auto size = object_layout(type, layout);
  // Reject _Bool and _BitInt types with padding bits, since each operation would need an extension.
  if (!traits || !size || traits->width != 8 * size->size) return std::nullopt;
  return ssa::integer_class(static_cast<u8>(size->size));
}

} // namespace pepp::tc::c

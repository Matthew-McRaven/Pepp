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

#include "core/langs/c/lower/module_state.hpp"
#include "core/langs/c/ast/translation_unit.hpp"

namespace pepp::tc::c {

ssa::Linkage definition_linkage(const Declaration &declaration) {
  return declaration.linkage == Linkage::Internal ? ssa::Linkage::Internal : ssa::Linkage::External;
}

} // namespace pepp::tc::c

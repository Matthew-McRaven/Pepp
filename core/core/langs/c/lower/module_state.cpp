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
#include <stdexcept>
#include "core/langs/c/ast/translation_unit.hpp"

namespace pepp::tc::c {

ssa::Linkage ModuleState::definition_linkage(EntityID entity) const {
  const auto found = declarations.find(entity);
  if (found == declarations.end())
    throw std::logic_error("definition_linkage: the entity has no file-scope declaration");
  return found->second->storage == StorageClass::Static ? ssa::Linkage::Internal : ssa::Linkage::External;
}

} // namespace pepp::tc::c

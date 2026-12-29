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

#include "core/compile/backend/function_lowering_info.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/target.hpp"

inline pepp::tc::backend::FunctionLoweringInfo
lowering_info(const pepp::tc::tac::Function &fn, const pepp::tc::tac::Module &module, bool reorder_blocks = false) {
  using namespace pepp::tc::backend;
  return {.fn = fn,
          .module = module,
          .register_size_in_bytes = pep10::word_bytes,
          .is_predicate_legal = pep10::is_predicate_legal,
          .reorder_blocks = reorder_blocks};
}

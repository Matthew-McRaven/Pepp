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

#include "core/compile/backend/pep10/lower_module.hpp"
#include "core/compile/backend/pep10/lower_function.hpp"
#include "core/compile/backend/pep10/static_data.hpp"
#include "core/compile/backend/pep10/symbols.hpp"

namespace pepp::tc::backend::pep10 {

void lower_module(const ssa::Module &module, Streamer<PepInstruction> &streamer, std::size_t max_assignments) {
  define_symbols(streamer.context(), module);
  for (const auto &fn : module.functions) lower_function(*fn, module, streamer, max_assignments);
  place_data(module, streamer);
}

} // namespace pepp::tc::backend::pep10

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
#include <algorithm>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/lower_function.hpp"
#include "core/compile/backend/pep10/static_data.hpp"
#include "core/compile/backend/pep10/symbols.hpp"
#include "core/langs/asmb/context.hpp"
#include "core/langs/asmb_pep/text_format.hpp"

namespace pepp::tc::backend::pep10 {

namespace {
constexpr const auto &CALL = *pep::row_of(pep::pep10::instructions, "CALL");
constexpr const auto &RET = *pep::row_of(pep::pep10::instructions, "RET");
constexpr const auto &STWA = *pep::row_of(pep::pep10::instructions, "STWA");

void place_startup(Streamer<PepInstruction> &streamer) {
  const SymbolReference main = symbol_reference(streamer.context(), "main", 0);
  streamer.append_instruction(PepInstruction{.row = &CALL, .mode = pep::AddrMode::I, .operand = main});
  // The OS reserves the return-value slot above the return address.
  const Immediate slot{.value = return_address_bytes, .size = word_bytes};
  streamer.append_instruction(PepInstruction{.row = &STWA, .mode = pep::AddrMode::S, .operand = slot});
  streamer.append_instruction(PepInstruction{.row = &RET, .mode = pep::AddrMode::Unary});
}
} // namespace

void lower_module(const ssa::Module &module, Streamer<PepInstruction> &streamer, std::size_t max_assignments) {
  define_symbols(streamer.context(), module);
  const auto is_main = [&](const auto &fn) { return module.names.text(fn->name) == "main"; };
  if (std::ranges::any_of(module.functions, is_main)) place_startup(streamer);
  for (const auto &fn : module.functions) lower_function(*fn, module, streamer, max_assignments);
  place_data(module, streamer);
}

std::string lower_to_assembly(const ssa::Module &module, std::size_t max_assignments) {
  AsmbContext ctx;
  Streamer<PepInstruction> streamer{ctx};
  lower_module(module, streamer, max_assignments);
  return fmt::format("{}\n", fmt::join(format_source(pep::pep10::dialect(), ctx.lines()), "\n"));
}

} // namespace pepp::tc::backend::pep10

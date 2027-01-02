/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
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
#include "core/sim/cores/cpu/pep/pep_instruction_histogram.hpp"
#include <stdexcept>
#include <utility>
#include "core/sim/cores/cpu/pep/pep_isa.hpp"

namespace {
// Returns the ISA tables of an initialized processor.
const pep::ISADescription &isa_description(const PepISA3CPU &cpu) {
  const auto *isa = cpu.isa_description();
  if (!isa) throw std::logic_error("PepInstructionHistogram: ISA description requested before initialize()");
  return *isa;
}
} // namespace

PepInstructionHistogram::PepInstructionHistogram(const PepISA3CPU &cpu, tvm::TraceBuffer &tb,
                                                 std::shared_ptr<pepp::bts::BufferManager> mgr, u32 max_length)
    : _isa(isa_description(cpu)), _replay(cpu, tb, std::move(mgr)), _window(max_length) {}

void PepInstructionHistogram::add(const tvm::TraceBuffer::CursorRange &range) {
  for (const auto location : range) {
    _replay.run(location);
    const u8 is = _replay.read_is();
    _window.push(is);
    _histogram.add(_window.newest_first());
    if (pep::is_control_transfer((*_isa.opcodes)[is].behavior)) _window.clear();
  }
}

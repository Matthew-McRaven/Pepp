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
#include "core/sim/cores/cpu/pep/pep_control.hpp"
#include "core/sim/cores/cpu/pep/pep_hidden.hpp"

const pep::uarch::ControlWord *pep::uarch::ControlSection::current(const Dense &hidden) const {
  const u16 micro_pc = read_micro_pc(hidden, _op);
  return micro_pc < _store.size() ? &_store[micro_pc] : nullptr;
}

void pep::uarch::IncrementingControl::advance(Dense &hidden) {
  write_micro_pc(hidden, read_micro_pc(hidden, _op) + 1, _op);
}

void pep::uarch::FullControl::advance(Dense &) {}

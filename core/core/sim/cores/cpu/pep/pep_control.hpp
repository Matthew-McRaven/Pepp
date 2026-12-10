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
#include <span>
#include <utility>
#include <vector>
#include "core/arch/pepx/uarch/pep_uarch.hpp"
#include "core/integers.h"
#include "core/sim/memory/ram/dense.hpp"

namespace pep::uarch {
// The control store, and the logic that picks each cycle's control word from it. The micro-PC is stored in the hidden
// bank.
class ControlSection {
public:
  // Micro-PC accesses use op, so that the trace records them for the CPU.
  explicit ControlSection(const Operation &op) : _op(op) {}
  virtual ~ControlSection() = default;
  void set_control_store(std::vector<ControlWord> words) { _store = std::move(words); }
  std::span<const ControlWord> control_store() const { return _store; }
  // Returns the control word for this cycle, or nullptr once the micro-PC leaves the control store.
  const ControlWord *current(const Dense &hidden) const;
  // Moves the micro-PC to the next cycle's control word.
  virtual void advance(Dense &hidden) = 0;

protected:
  std::vector<ControlWord> _store;
  Operation _op;
};

// Steps through the control store from index 0, one word per cycle.
class IncrementingControl final : public ControlSection {
public:
  using ControlSection::ControlSection;
  void advance(Dense &hidden) override;
};

// TODO: implement the branch functions in FullControl.
class FullControl final : public ControlSection {
public:
  using ControlSection::ControlSection;
  void advance(Dense &hidden) override;
};
} // namespace pep::uarch

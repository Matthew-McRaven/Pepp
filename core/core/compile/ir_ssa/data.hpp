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
#include <variant>
#include "core/compile/ir_ssa/constant.hpp"
#include "core/compile/ir_ssa/data_type.hpp"
#include "core/compile/ir_ssa/linkage.hpp"

namespace pepp::tc::ssa {

// The storage duration of a defined object (C23 6.2.4p1). A data definition cannot give an object automatic or
// allocated duration.
enum class StorageDuration : u8 { Static, Thread };

struct DataValue {
  DataType type;
  Con value;
};

// A run of zero bytes.
struct DataZeros {
  u64 count;
};

// A run of bytes interned in the Module.
struct DataString {
  bts::StringID bytes;
};

using DataItem = std::variant<DataValue, DataZeros, DataString>;

// The definition of an object. Serialize its items in the target's byte order.
struct DataDefinition {
  bts::StringID name;
  Linkage linkage = Linkage::External;
  Section section;
  StorageDuration duration = StorageDuration::Static;
  // True if the program never modifies the object.
  bool constant = false;
  // In bytes, a power of two.
  u32 alignment = 1;
  // The items lie in order with no padding between them. Allocate them from the Module's arena.
  std::span<DataItem> items;
};

} // namespace pepp::tc::ssa

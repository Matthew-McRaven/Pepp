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
#include <expected>
#include <functional>
#include <optional>
#include <string_view>
#include "core/integers.h"
#include "core/langs/expr/error.hpp"
#include "core/langs/expr/tree.hpp"
#include "core/langs/ldscript/ir.hpp"

namespace pepp::link {
using tc::ldscript::OutputSectionID;

// The value of a linker script expression. ld treats numbers, absolute addresses, and addresses relative to an output
// section differently (see "The Section of an Expression" in the ld manual). We imitate those semantics here.
// We do not support SANE_EXPR, which I guess means these are technically insane expressions?
struct ScriptValue {
  enum class Kind : u8 { Number, Absolute, Relative } kind = Kind::Number;
  u64 value = 0;
  OutputSectionID section;
  bool operator==(const ScriptValue &) const = default;
};

// Memory placement information for an output section. If placed==false, address and size are meaningless.
struct OutputMemory {
  bool placed = false;
  u64 address = 0, size = 0;
};

// State needed to evaluate linker script expressions.
struct ScriptContext {
  // The address of the location counter.
  u64 dot = 0;
  // The output section being laid out, if any. Inside it, the location counter is relative to its address.
  OutputSectionID current;
  // Returns a falsey ID if the script has no such output section.
  std::function<OutputSectionID(std::string_view)> find_section;
  std::function<OutputMemory(OutputSectionID)> memory_of;
  // Returns the value of a symbol which is known before layout (e.g., an SHN_ABS symbol), or nullopt.
  std::function<std::optional<u64>(std::string_view)> absolute_symbol;
  // The value of CONSTANT(MAXPAGESIZE).
  u64 max_page_size = 1;
  // The value of SIZEOF_HEADERS.
  u64 sizeof_headers = 0;
};

// Returns the location counter, which is relative to the current output section.
ScriptValue location_counter(const ScriptContext &context);
// Returns the absolute address of a value, with numbers treated as addresses.
u64 absolute(const ScriptValue &value, const ScriptContext &context);
// Apply a binary operator and choose the kind of the result.
std::expected<ScriptValue, tc::expr::NullaryError> combine(tc::expr::BinaryOp op, ScriptValue lhs, ScriptValue rhs,
                                                           const ScriptContext &context);
// Evaluate a linker script expression. A symbol is Symbol_NoValue unless context.absolute_symbol gives its value.
std::expected<ScriptValue, tc::expr::EvaluationError> evaluate(const tc::expr::Tree &tree,
                                                               const ScriptContext &context);

} // namespace pepp::link

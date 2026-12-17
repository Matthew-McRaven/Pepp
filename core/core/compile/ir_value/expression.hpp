/*
 * Copyright (c) 2026. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#pragma once
#include <expected>
#include <memory>
#include "core/compile/ir_value/base.hpp"
#include "core/langs/expr/error.hpp"
#include "core/langs/expr/evaluator.hpp"
#include "core/langs/expr/ir.hpp"

namespace pepp::core::symbol {
class Entry;
class LeafTable;
}

namespace pepp::ast {

// Presents each symbol in the table to expressions. An .EQUATE is a constant of its own width, and any other symbol is
// an address of the default width. All symbols report their definition state but only constants return their value.
// The returned function reads the table without owning it, so the table must outlive the function.
tc::expr::ValueOf constants_of(const core::symbol::LeafTable &symtab, tc::expr::Type default_type);
// Same as above, except returns values for all defined symbols.
tc::expr::ValueOf values_of(const core::symbol::LeafTable &symtab, tc::expr::Type default_type);
// Returns an equate's value at its own width if that is 1, 2, 4 or 8 bytes, else at the default type's width.
tc::expr::Value symbol_value(const core::symbol::Entry &entry, tc::expr::Type default_type);
// Types of every symbol as reported by values_of.
tc::expr::TypeOf types_of(const core::symbol::LeafTable &symtab, tc::expr::Type default_type);

// An expression parsed by tc::expr.
class Expression : public IRValue {
public:
  // Looks up identifiers in the symbol table, which must not be null.
  // `size` parameter is the default size of the expression in bytes for when evaluation fails.
  Expression(tc::expr::Tree tree, std::shared_ptr<const core::symbol::LeafTable> symtab, tc::expr::Type default_type,
             u8 size);

  const tc::expr::Tree &tree() const noexcept { return _tree; }
  tc::expr::Type default_type() const noexcept { return _default_type; }
  const std::shared_ptr<const core::symbol::LeafTable> &symbol_table() const noexcept { return _symtab; }
  bool contains_symbols() const noexcept;

  // constants_of, values_of, and types_of over this expression's symbol table and default type.
  tc::expr::ValueOf resolve_constants_of() const;
  tc::expr::ValueOf resolve_values_of() const;
  tc::expr::TypeOf resolve_types_of() const;

  // Evaluate with resolve_values_of().
  std::expected<tc::expr::Value, tc::expr::EvaluationError> evaluate() const;

  u64 serialized_size() const noexcept override { return _size; }
  // The fewest bytes which hold the value as either signed or unsigned. If evaluate() fails, returns serialized_size().
  u64 minimum_size() const noexcept override;
  // Writes 0 if the expression cannot be evaluate()'ed.
  [[nodiscard]] u32 serialize(bits::span<u8> dest, bits::Order destEndian = bits::Order::BigEndian,
                              u32 max_size = (u32)-1) const noexcept override;
  std::string string() const override;
  std::string raw_string() const override;

private:
  tc::expr::Tree _tree;
  std::shared_ptr<const core::symbol::LeafTable> _symtab;
  tc::expr::Type _default_type;
  u8 _size = 0;
};

// True if value is a Symbolic, or an Expression which names a symbol.
bool contains_symbol(const IRValue &value) noexcept;
} // namespace pepp::ast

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
#include "core/langs/asmb_riscv/expression_options.hpp"
#include <algorithm>
#include <array>
#include <expected>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include "core/compile/symbol/entry.hpp"
#include "core/langs/expr/error.hpp"
#include "core/langs/expr/ir.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace {
namespace expr = pepp::tc::expr;
using Category = expr::Function::Category;
constexpr std::array value_parameter{expr::Function::Parameter::Value};
constexpr std::array symbol_parameter{expr::Function::Parameter::Symbol};
constexpr std::array value_if_constant_parameter{expr::Function::Parameter::ValueIfConstant};

// The upper 20 bits shifted into the lower 20 bits. Must add +0x800.
// e.g., 0x12345FFF. Without addition, lo=0xFFF, hi=x012345000
// lo is sign extend to 0xFFFF'FFFF, so a lui/addi pair would compute 12344FFF
// So we need to round hi up when lo is negative (bit 11 / 0x800)is set.
std::expected<expr::Value, expr::NullaryError> hi20(std::span<const expr::Argument> arguments, expr::Type) {
  const auto x = std::get<expr::Value>(arguments[0]);
  return expr::Value{(((x.bits & 0xFFFF'FFFF) + 0x800) >> 12) & 0xF'FFFF, {32, expr::Signedness::Unsigned}};
}
expr::Type hi_type(std::span<const expr::Type>, expr::Type) { return {32, expr::Signedness::Unsigned}; }

// Sign-extended lower 12 bits.
std::expected<expr::Value, expr::NullaryError> lo12(std::span<const expr::Argument> arguments, expr::Type) {
  const auto x = std::get<expr::Value>(arguments[0]);
  // branch-free sign extension of 12-bit quantity to 32-bits.
  const auto sign_extended = (((x.bits & 0xFFF) ^ 0x800) - 0x800);
  return expr::Value{sign_extended & 0xFFFF'FFFF, {32, expr::Signedness::Signed}};
}
expr::Type lo_type(std::span<const expr::Type>, expr::Type) { return {32, expr::Signedness::Signed}; }

// 1 if the symbol has been defined before this point, else 0.
std::expected<expr::Value, expr::NullaryError> defined(std::span<const expr::Argument> arguments,
                                                       expr::Type default_type) {
  const auto &symbol = std::get<expr::EvaluatedSymbol>(arguments[0]);
  const bool is_defined = symbol.state != pepp::core::symbol::DefinitionState::Undefined;
  return expr::Value{is_defined, {default_type.bits, expr::Signedness::Signed}};
}

// 1 if the expression is constant right now, else 0.
std::expected<expr::Value, expr::NullaryError> constant(std::span<const expr::Argument> arguments,
                                                        expr::Type default_type) {
  const bool is_constant = std::get<std::optional<expr::Value>>(arguments[0]).has_value();
  return expr::Value{is_constant, {default_type.bits, expr::Signedness::Signed}};
}

// Bits needed to hold the value, counting a sign bit only if it is negative. e.g., 0xFFFFFFFF and -0x80000000 need 32.
std::expected<expr::Value, expr::NullaryError> bitwidth(std::span<const expr::Argument> arguments,
                                                        expr::Type default_type) {
  const auto x = std::get<expr::Value>(arguments[0]);
  const bool negative = x.type.sign == expr::Signedness::Signed && x.as_signed() < 0;
  const u64 width = negative ? bits::signed_bitcount(x.as_signed()) : bits::unsigned_bitcount(x.bits);
  return expr::Value{width, {default_type.bits, expr::Signedness::Signed}};
}
expr::Type bitwidth_type(std::span<const expr::Type>, expr::Type default_type) {
  return {default_type.bits, expr::Signedness::Signed};
}

const std::array<expr::Function, 8> functions{{
    // Relocation modifiers
    {"%hi", Category::ConstExpr, value_parameter, hi20, hi_type},
    {"%lo", Category::ConstExpr, value_parameter, lo12, lo_type},
    {"%pcrel_hi", Category::NonConstExpr, value_parameter, nullptr, hi_type},
    {"%pcrel_lo", Category::NonConstExpr, value_parameter, nullptr, lo_type},
    {"%call_plt", Category::NonConstExpr, value_parameter, nullptr, hi_type},
    // Constant-evaluated functions needed to implement pseudo-instructions as macros.
    {"%defined", Category::ConstEval, symbol_parameter, defined, nullptr},
    {"%constant", Category::ConstEval, value_if_constant_parameter, constant, nullptr},
    {"%bitwidth", Category::ConstExpr, value_parameter, bitwidth, bitwidth_type},
}};

// `.` is the location counter, .L<name> a local label, and %name a relocation modifier.
const expr::Options options{.default_type = {32, expr::Signedness::Signed},
                            .identifiers = expr::Options::Identifiers::Gas,
                            .percent_identifiers = true,
                            .functions = functions};

} // namespace

const pepp::tc::expr::Options &pepp::tc::asmb_riscv::expression_options() { return options; }

pepp::tc::asmb::Operand pepp::tc::asmb_riscv::modified_symbol(asmb::Context &ctx, std::string_view modifier,
                                                              const core::symbol::Entry &symbol, i64 offset) {
  const auto function = std::ranges::find(functions, modifier, &expr::Function::name);
  if (function == functions.end()) throw std::logic_error("modified_symbol: the modifier is unknown");
  expr::Tree tree;
  auto argument = tree.add(expr::Identifier{std::string(symbol.name)});
  if (offset != 0) {
    const auto op = offset < 0 ? expr::BinaryOp::Subtract : expr::BinaryOp::Add;
    const u64 magnitude = offset < 0 ? -static_cast<u64>(offset) : static_cast<u64>(offset);
    argument = tree.add(expr::Binary{op, argument, tree.add(expr::Integer{magnitude})});
  }
  tree.add(expr::Call{&*function, {argument}});
  return asmb::Expression{
      .tree = ctx.arena().make<expr::Tree>(std::move(tree)), .default_type = options.default_type, .size = 4};
}

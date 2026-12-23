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

#include "core/langs/c/lower/expression.hpp"
#include <algorithm>
#include <array>
#include <optional>
#include <variant>
#include "core/compile/ir_ssa/constant.hpp"
#include "core/langs/c/lower/call.hpp"
#include "core/langs/c/lower/condition.hpp"
#include "core/langs/c/lower/data.hpp"
#include "core/langs/c/lower/declaration.hpp"
#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/integer_value.hpp"
#include "core/langs/c/types/layout.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::c {

namespace {
std::unexpected<Unimplemented> unimplemented(const Expression &expression) {
  return std::unexpected(Unimplemented{expression.site, "this expression"});
}

// Returns the Ref of the value extended by the signedness of the expression's type. The class of the instruction using
// the Ref sets its width.
ssa::Ref lower_integer_constant(FunctionState &state, const Expression &expression, u64 value) {
  return state.builder.get_con({as_signed({value, expression.type.type})});
}

// The IL operations for a C binary operator, chosen by the signedness of the left operand. A Cmp also has a predicate
// for each signedness.
struct BinaryOperation {
  expr::BinaryOp op;
  ssa::Op signed_op;
  ssa::Op unsigned_op;
  ssa::Predicate signed_predicate = ssa::Predicate::None;
  ssa::Predicate unsigned_predicate = ssa::Predicate::None;
};

// The operators of C23 6.5.5 to 6.5.12. Signed '>>' of a negative value is implementation-defined (C23 6.5.7p5), so we
// select Sar, which keeps the sign.
constexpr std::array binary_operations{
    BinaryOperation{expr::BinaryOp::Multiply, ssa::Op::Mul, ssa::Op::Mul},
    BinaryOperation{expr::BinaryOp::Divide, ssa::Op::Div, ssa::Op::Udiv},
    BinaryOperation{expr::BinaryOp::Modulo, ssa::Op::Rem, ssa::Op::Urem},
    BinaryOperation{expr::BinaryOp::Add, ssa::Op::Add, ssa::Op::Add},
    BinaryOperation{expr::BinaryOp::Subtract, ssa::Op::Sub, ssa::Op::Sub},
    BinaryOperation{expr::BinaryOp::ShiftLeft, ssa::Op::Shl, ssa::Op::Shl},
    BinaryOperation{expr::BinaryOp::ShiftRight, ssa::Op::Sar, ssa::Op::Shr},
    BinaryOperation{expr::BinaryOp::Less, ssa::Op::Cmp, ssa::Op::Cmp, ssa::Predicate::Slt, ssa::Predicate::Ult},
    BinaryOperation{expr::BinaryOp::LessEqual, ssa::Op::Cmp, ssa::Op::Cmp, ssa::Predicate::Sle, ssa::Predicate::Ule},
    BinaryOperation{expr::BinaryOp::Greater, ssa::Op::Cmp, ssa::Op::Cmp, ssa::Predicate::Sgt, ssa::Predicate::Ugt},
    BinaryOperation{
        expr::BinaryOp::GreaterEqual, ssa::Op::Cmp, ssa::Op::Cmp, ssa::Predicate::Sge, ssa::Predicate::Uge},
    BinaryOperation{expr::BinaryOp::Equal, ssa::Op::Cmp, ssa::Op::Cmp, ssa::Predicate::Eq, ssa::Predicate::Eq},
    BinaryOperation{expr::BinaryOp::NotEqual, ssa::Op::Cmp, ssa::Op::Cmp, ssa::Predicate::Ne, ssa::Predicate::Ne},
    BinaryOperation{expr::BinaryOp::BitAnd, ssa::Op::And, ssa::Op::And},
    BinaryOperation{expr::BinaryOp::BitXor, ssa::Op::Xor, ssa::Op::Xor},
    BinaryOperation{expr::BinaryOp::BitOr, ssa::Op::Or, ssa::Op::Or},
};

// Returns the Ref of a value truncated to a narrower class.
ssa::Ref place_truncation(FunctionState &state, ssa::Ref value, ssa::ValueClass from, ssa::ValueClass to) {
  return state.builder.place(ssa::Operation{ssa::Op::Trunc, ssa::data_type_of(from)}, to, {value});
}

// Returns the Ref of a value extended from the width of a data type to a wider class.
ssa::Ref place_extension(FunctionState &state, ssa::Ref value, ssa::DataType type, ssa::ValueClass to) {
  return state.builder.place(ssa::Operation{ssa::Op::Ext, type}, to, {value});
}

// Returns the Ref of the 0 or 1 produced by comparing a value with zero under a predicate, in the result class.
ssa::Ref compare_with_zero(FunctionState &state, ssa::Predicate predicate, ssa::Ref value, ssa::ValueClass from,
                           ssa::ValueClass to) {
  const ssa::Operation compare{ssa::Op::Cmp, predicate, ssa::data_type_of(from)};
  return state.builder.place(compare, to, {value, ssa::zero_con});
}

// Returns the Ref of a shift's right operand, truncated to the class of int that Shl, Sar and Shr take. A constant
// keeps its Ref, since it has no class. A negative amount, or one at least the width of the promoted left operand, is
// undefined (C23 6.5.7p3), so truncation changes only undefined shifts.
std::expected<ssa::Ref, Unimplemented> lower_shift_amount(FunctionState &state, const Expression &amount_expression) {
  const auto cls = value_class_of(amount_expression.type.type, state.layout());
  if (!cls) return unimplemented(amount_expression);
  const auto amount = lower_expression(state, amount_expression);
  const ssa::ValueClass int_class = ssa::integer_class(state.layout(), IntKind::Int).value();
  if (!amount || amount->kind == ssa::RefKind::Con || *cls == int_class) return amount;
  return place_truncation(state, *amount, *cls, int_class);
}

// Returns the Ref of the right operand of a binary operator, narrowed to the class of int for a shift.
std::expected<ssa::Ref, Unimplemented> lower_right_operand(FunctionState &state, expr::BinaryOp op,
                                                           const Expression &operand) {
  const bool is_shift = op == expr::BinaryOp::ShiftLeft || op == expr::BinaryOp::ShiftRight;
  return is_shift ? lower_shift_amount(state, operand) : lower_expression(state, operand);
}

// Returns the Ref of a value converted to another class. Extends by the source signedness when the class widens,
// truncates when it narrows, and returns the value unchanged at equal size.
ssa::Ref change_class(FunctionState &state, ssa::Ref value, ssa::ValueClass from, ssa::ValueClass to,
                      bool is_signed) {
  if (ssa::size_of(to) > ssa::size_of(from))
    return place_extension(state, value, integer_data_type(is_signed, static_cast<u8>(8 * ssa::size_of(from))), to);
  else if (ssa::size_of(to) < ssa::size_of(from)) return place_truncation(state, value, from, to);
  else return value;
}

// A binary operation whose operands are already lowered.
struct BinOpInfo {
  expr::BinaryOp op;
  ssa::Ref lhs;
  ssa::Ref rhs;
  // Selects the signedness of the operation and the data type of a comparison. For 'I + P', it also selects the
  // signedness of the index.
  TypeRef lhs_type;
  // Selects the signedness of the index of 'P + I' or 'P - I'. Empty for the constant 1 of an increment.
  TypeRef rhs_type;
  TypeRef result_type;
};

// Returns the size of the pointee of a pointer type, or Unimplemented if the pointee has no size (e.g., void).
std::expected<u64, Unimplemented> pointee_size(const FunctionState &state, const Expression &expression,
                                               TypeRef pointer_type) {
  const auto size = pointee_size(pointer_type, state.layout());
  if (!size) return unimplemented(expression);
  return *size;
}

// Returns the Ref of an index converted to the class of the pointer it offsets. The conversion extends by the
// signedness of the index. A constant has no class, so it stays a constant, zero-extended if its type is unsigned.
std::expected<ssa::Ref, Unimplemented> convert_index(FunctionState &state, const Expression &expression,
                                                     ssa::Ref index, TypeRef index_type,
                                                     ssa::ValueClass pointer_class) {
  const auto traits = integer_traits(index_type);
  if (index.kind == ssa::RefKind::Con) {
    const auto *value = std::get_if<i64>(&state.builder.con_of(index).value);
    if (!value || !traits || traits->is_signed) return index;
    return state.builder.get_con({static_cast<i64>(static_cast<u64>(*value) & bits::mask_bits(traits->width))});
  }
  const auto from = value_class_of(index_type, state.layout());
  if (!from || !traits) return unimplemented(expression);
  return change_class(state, index, *from, pointer_class, traits->is_signed);
}

// Returns the Ref of an index multiplied by the element size, in the class of the pointer it offsets (C23 6.5.6p9,
// footnote 118). The product of a constant index folds.
ssa::Ref place_scaled_index(FunctionState &state, ssa::Ref index, u64 element_size, ssa::ValueClass pointer_class) {
  if (index.kind == ssa::RefKind::Con) {
    if (const auto *value = std::get_if<i64>(&state.builder.con_of(index).value))
      return state.builder.get_con({static_cast<i64>(static_cast<u64>(*value) * element_size)});
  }
  if (element_size == 1) return index;
  const ssa::Ref size = state.builder.get_con({static_cast<i64>(element_size)});
  return state.builder.place(ssa::Op::Mul, pointer_class, {index, size});
}

// Returns the Ref of 'P + I', 'I + P' or 'P - I' (C23 6.5.6p9).
std::expected<ssa::Ref, Unimplemented> place_pointer_offset(FunctionState &state, const Expression &expression,
                                                            const BinOpInfo &info) {
  const bool is_pointer_first = is_pointer(info.lhs_type);
  const ssa::Ref pointer = is_pointer_first ? info.lhs : info.rhs;
  const ssa::Ref index = is_pointer_first ? info.rhs : info.lhs;
  const TypeRef index_type = is_pointer_first ? info.rhs_type : info.lhs_type;
  const auto cls = value_class_of(info.result_type, state.layout());
  const auto element_size = pointee_size(state, expression, info.result_type);
  if (!cls) return unimplemented(expression);
  else if (!element_size) return std::unexpected(element_size.error());
  const auto converted = convert_index(state, expression, index, index_type, *cls);
  if (!converted) return converted;
  const ssa::Ref offset = place_scaled_index(state, *converted, *element_size, *cls);
  const ssa::Op op = info.op == expr::BinaryOp::Add ? ssa::Op::Add : ssa::Op::Sub;
  return state.builder.place(op, *cls, {pointer, offset});
}

// Returns the Ref of 'P - Q', the number of elements between two pointers, in the class of ptrdiff_t (C23 6.5.6p10).
std::expected<ssa::Ref, Unimplemented> place_pointer_difference(FunctionState &state, const Expression &expression,
                                                                const BinOpInfo &info) {
  const auto cls = value_class_of(info.result_type, state.layout());
  const auto pointer_class = value_class_of(info.lhs_type, state.layout());
  const auto element_size = pointee_size(state, expression, info.lhs_type);
  if (!cls || !pointer_class) return unimplemented(expression);
  else if (!element_size) return std::unexpected(element_size.error());
  // A pointer extends as an unsigned value.
  const ssa::Ref lhs = change_class(state, info.lhs, *pointer_class, *cls, false);
  const ssa::Ref rhs = change_class(state, info.rhs, *pointer_class, *cls, false);
  const ssa::Ref bytes = state.builder.place(ssa::Op::Sub, *cls, {lhs, rhs});
  if (*element_size == 1) return bytes;
  const ssa::Ref size = state.builder.get_con({static_cast<i64>(*element_size)});
  return state.builder.place(ssa::Op::Div, *cls, {bytes, size});
}

// Returns the Ref of '+' or '-' with a pointer operand (C23 6.5.6p2, p3).
std::expected<ssa::Ref, Unimplemented> place_pointer_arithmetic(FunctionState &state, const Expression &expression,
                                                                const BinOpInfo &info) {
  if (is_pointer(info.lhs_type) && is_pointer(info.rhs_type)) return place_pointer_difference(state, expression, info);
  else return place_pointer_offset(state, expression, info);
}

// Returns the Ref of a binary operator applied to two integer or pointer operands.
std::expected<ssa::Ref, Unimplemented> place_binary_operation(FunctionState &state, const Expression &expression,
                                                              const BinOpInfo &info) {
  const auto row = std::ranges::find(binary_operations, info.op, &BinaryOperation::op);
  const auto cls = value_class_of(info.result_type, state.layout());
  const auto operand_class = value_class_of(info.lhs_type, state.layout());
  const auto traits = integer_or_pointer_traits(info.lhs_type, state.layout());
  const bool is_additive = info.op == expr::BinaryOp::Add || info.op == expr::BinaryOp::Subtract;
  if (row == binary_operations.end() || !cls || !operand_class || !traits) return unimplemented(expression);
  else if (is_additive && (is_pointer(info.lhs_type) || is_pointer(info.rhs_type)))
    return place_pointer_arithmetic(state, expression, info);
  // Besides '+' and '-', only a comparison accepts a pointer.
  else if (row->signed_op != ssa::Op::Cmp && (is_pointer(info.lhs_type) || is_pointer(info.result_type)))
    return unimplemented(expression);
  const ssa::Op op = traits->is_signed ? row->signed_op : row->unsigned_op;
  const ssa::Predicate predicate = traits->is_signed ? row->signed_predicate : row->unsigned_predicate;
  const ssa::DataType data_type = op == ssa::Op::Cmp ? ssa::data_type_of(*operand_class) : ssa::DataType{};
  return state.builder.place(ssa::Operation{op, predicate, data_type}, *cls, {info.lhs, info.rhs});
}

// Returns the Ref of applying a binary operator to integers, or of comparing pointers. An arithmetic or bitwise
// operator converts both operands to the usual arithmetic type, which is also its result type (C23 6.5.5p4, 6.5.6p5,
// 6.5.10p3 to 6.5.12p3). A shift promotes each operand separately, and its result has the promoted type of the left
// operand (C23 6.5.7p3). A comparison converts integer operands like an arithmetic operator and yields an int (C23
// 6.5.8p4, 6.5.8p7, 6.5.9p4, 6.5.9p5). '&&' and '||' go to lower_logical_operator.
std::expected<ssa::Ref, Unimplemented> lower_binary(FunctionState &state, const Expression &expression,
                                                    const BinaryExpression &binary) {
  if (binary.op == expr::BinaryOp::LogicalAnd || binary.op == expr::BinaryOp::LogicalOr)
    return lower_logical_operator(state, expression);
  else if (!value_class_of(binary.rhs->type.type, state.layout())) return unimplemented(expression);
  const auto lhs = lower_expression(state, *binary.lhs);
  if (!lhs) return lhs;
  const auto rhs = lower_right_operand(state, binary.op, *binary.rhs);
  if (!rhs) return rhs;
  const BinOpInfo info{binary.op, *lhs, *rhs, binary.lhs->type.type, binary.rhs->type.type, expression.type.type};
  return place_binary_operation(state, expression, info);
}

// Returns the Ref of '!' applied to an integer or pointer, as 0 == E with type int (C23 6.5.3.3p5). The operand keeps
// its class.
std::expected<ssa::Ref, Unimplemented> lower_logical_not(FunctionState &state, const Expression &expression,
                                                         const UnaryExpression &unary) {
  const auto cls = value_class_of(expression.type.type, state.layout());
  const auto operand_class = value_class_of(unary.operand->type.type, state.layout());
  if (!cls || !operand_class) return unimplemented(expression);
  const auto operand = lower_expression(state, *unary.operand);
  if (!operand) return operand;
  return compare_with_zero(state, ssa::Predicate::Eq, *operand, *operand_class, *cls);
}

// Returns the Ref of a unary '+', '-' or '~' applied to an integer. The result has the promoted type of the
// operand (C23 6.5.3.3p2 to p4). Lower '~' as an exclusive or with -1, since the IL has no complement operation.
std::expected<ssa::Ref, Unimplemented> lower_unary(FunctionState &state, const Expression &expression,
                                                   const UnaryExpression &unary) {
  if (unary.op == expr::UnaryOp::LogicalNot) return lower_logical_not(state, expression, unary);
  const auto cls = value_class_of(expression.type.type, state.layout());
  if (!cls || !is_integer(expression.type.type)) return unimplemented(expression);
  const auto operand = lower_expression(state, *unary.operand);
  if (!operand || unary.op == expr::UnaryOp::Plus) return operand;
  if (unary.op == expr::UnaryOp::Minus) return state.builder.place(ssa::Op::Neg, *cls, {*operand});
  else return state.builder.place(ssa::Op::Xor, *cls, {*operand, state.builder.get_con({i64{-1}})});
}

// Returns true if the destination type represents every value of the source type, so a conversion leaves each one
// unchanged (C23 6.3.1.3p1).
bool represents_all_values(IntegerTraits from, IntegerTraits to) noexcept {
  if (from.is_signed == to.is_signed) return from.width <= to.width;
  else return !from.is_signed && from.width < to.width;
}

// Returns the Ref of the address of a symbol.
ssa::Ref symbol_address(FunctionState &state, bts::StringID symbol) {
  return state.builder.get_con({ssa::SymbolAddress{symbol}});
}

// Returns the address of an lvalue of any object type, or Unimplemented unless the lvalue is an identifier with a slot
// or static storage duration, the result of '*' (C23 6.5.3.2p4), a string literal (C23 6.5.1p4), a compound literal
// (C23 6.5.2.5p6), or a member of such an lvalue that is not a bit-field (C23 6.5.2.3p3).
std::expected<ssa::Ref, Unimplemented> lower_lvalue_address(FunctionState &state, const Expression &lvalue) {
  const Expression &inner = ignore_parens(lvalue);
  if (const auto *reference = std::get_if<IdentifierReference>(&inner.node)) {
    // A static-duration identifier without a slot designates a static local, a file-scope object, or the object a
    // block-scope 'extern' declaration names.
    const auto slot = state.slots.find(reference->entity);
    if (slot != state.slots.end()) return slot->second;
    else if (reference->duration == StorageDuration::Static)
      return symbol_address(state, state.module_state.get_or_create_object_symbol(reference->entity, reference->name));
    else return unimplemented(inner);
  } else if (const auto *indirection = std::get_if<IndirectionExpression>(&inner.node))
    return lower_operand(state, *indirection->operand);
  else if (const auto *literal = std::get_if<StringLiteral>(&inner.node))
    return symbol_address(state, get_or_create_string_symbol(state.module_state, *literal));
  else if (const auto *access = std::get_if<MemberAccessExpression>(&inner.node)) {
    if (access->member->width) return std::unexpected(Unimplemented{inner.site, "a bit-field member"});
    const auto record = lower_lvalue_address(state, *access->operand);
    return record ? place_offset_address(state, *record, access->member->offset) : record;
  } else if (std::holds_alternative<CompoundLiteral>(inner.node)) return lower_compound_literal(state, inner);
  else return unimplemented(inner);
}

// Returns the address, access and flags of a scalar lvalue, or Unimplemented if the lvalue is not scalar or
// lower_lvalue_address rejects it.
std::expected<LValue, Unimplemented> lower_lvalue(FunctionState &state, const Expression &lvalue) {
  const Expression &inner = ignore_parens(lvalue);
  const auto access = object_access(inner.type.type, state.layout());
  if (!access) return unimplemented(inner);
  const auto address = lower_lvalue_address(state, inner);
  if (!address) return std::unexpected(address.error());
  return LValue{*address, *access, memory_flags(inner.type.qualifiers)};
}

// Returns the address of the function that an identifier designates, or nullopt if the expression is not such an
// identifier.
std::optional<ssa::Ref> function_address(FunctionState &state, const Expression &expression) {
  const Expression &inner = ignore_parens(expression);
  const auto *reference = std::get_if<IdentifierReference>(&inner.node);
  const auto *type = std::get_if<const FunctionType *>(&inner.type.type);
  if (!reference || !type) return std::nullopt;
  const auto symbol = state.module_state.get_or_create_function_symbol(reference->entity, reference->name, **type);
  return symbol_address(state, symbol);
}

// Returns the Ref of the address that '&' yields (C23 6.5.3.2p3). For '&*E', neither operator is evaluated, so the
// result is the value of E even if E is null.
std::expected<ssa::Ref, Unimplemented> lower_address_of(FunctionState &state, const AddressOfExpression &address_of) {
  if (const auto address = function_address(state, *address_of.operand)) return *address;
  else return lower_lvalue_address(state, *address_of.operand);
}

// Returns the Ref of a load from the object designated by an lvalue.
ssa::Ref place_load(FunctionState &state, const LValue &lvalue) {
  const auto load = ssa::Operation::memory(ssa::Op::Load, sub_word_type(lvalue.access).value_or(ssa::DataType{}),
                                           lvalue.flags);
  return state.builder.place(load, lvalue.access.cls, {lvalue.address});
}

// Returns the Ref of a value converted between integer and pointer types. If a sub-word destination cannot hold every
// source value, extend again from its width, which wraps an unsigned value modulo 2^N (C23 6.3.1.3p2). C23 6.3.1.3p3
// leaves the signed result implementation-defined, and GCC wraps it the same way. A pointer converts to or from
// an integer as an unsigned integer of the pointer's width, which C23 6.3.2.3p5 and 6.3.2.3p6 leave
// implementation-defined. A conversion to bool compares with zero (C23 6.3.1.2p1).
std::expected<ssa::Ref, Unimplemented> lower_scalar_conversion(FunctionState &state, const Expression &expression,
                                                               ssa::Ref value, TypeRef from_type, TypeRef to_type) {
  const auto from = value_class_of(from_type, state.layout());
  const auto to = object_access(to_type, state.layout());
  const auto from_traits = integer_or_pointer_traits(from_type, state.layout());
  const auto to_traits = integer_or_pointer_traits(to_type, state.layout());
  if (!from || !to || !from_traits || !to_traits) return unimplemented(expression);
  else if (is_bool(to_type)) return compare_with_zero(state, ssa::Predicate::Ne, value, *from, to->cls);
  const ssa::Ref converted = change_class(state, value, *from, to->cls, from_traits->is_signed);
  const auto sub_word = sub_word_type(*to);
  if (!sub_word || represents_all_values(*from_traits, *to_traits)) return converted;
  else return place_extension(state, converted, *sub_word, to->cls);
}

// Returns the Ref of the operand converted to the type of the expression. Load an lvalue operand first (C23 6.3.2.1p2).
// A function designator decays to its address (C23 6.3.2.1p4). An array decays to the address of its first element,
// which equals the address of the array (C23 6.3.2.1p3). For a conversion to void, lower the operand only for its side
// effects, and return the null Ref (C23 6.3.2.2p1).
std::expected<ssa::Ref, Unimplemented> lower_conversion(FunctionState &state, const Expression &expression,
                                                        const Conversion &conversion) {
  const Expression &operand = *conversion.operand;
  if (is_void(expression.type.type)) {
    const auto discarded = lower_any_expression(state, operand);
    if (!discarded) return discarded;
    else return ssa::Ref{};
  } else if (conversion.kind == ConversionKind::Decay) {
    if (const auto address = function_address(state, operand)) return *address;
    else if (is_array(operand.type.type)) return lower_lvalue_address(state, operand);
  }
  const auto value = lower_operand(state, operand);
  if (!value) return value;
  return lower_scalar_conversion(state, expression, *value, operand.type.type, expression.type.type);
}

// The result of one update of an object.
struct Update {
  // The value before the update.
  ssa::Ref loaded;
  // The value after the update, in the type of the object.
  ssa::Ref stored;
};

// Updates an object as 'E1 op= E2' does (C23 6.5.16.2p4), and returns the values it loaded and stored. The operator
// applies in the computation types, and the result converts to the type of E1 (C23 6.5.16.1p2). E1's address is
// computed once.
std::expected<Update, Unimplemented> lower_update(FunctionState &state, const Expression &expression,
                                                  const Expression &target, expr::BinaryOp op, ssa::Ref rhs,
                                                  TypeRef rhs_type, TypeRef computation_lhs,
                                                  TypeRef computation_result) {
  const auto lvalue = lower_lvalue(state, target);
  if (!lvalue) return std::unexpected(lvalue.error());
  const ssa::Ref loaded = place_load(state, *lvalue);
  const auto lhs = lower_scalar_conversion(state, expression, loaded, target.type.type, computation_lhs);
  if (!lhs) return std::unexpected(lhs.error());
  const BinOpInfo info{op, *lhs, rhs, computation_lhs, rhs_type, computation_result};
  const auto result = place_binary_operation(state, expression, info);
  if (!result) return std::unexpected(result.error());
  const auto stored = lower_scalar_conversion(state, expression, *result, computation_result, target.type.type);
  if (!stored) return std::unexpected(stored.error());
  place_store(state, *stored, *lvalue);
  return Update{loaded, *stored};
}

// Returns the Ref stored by a compound assignment (C23 6.5.16.2p4). Lower the right operand before loading the target,
// since C23 6.5.16p3 leaves the operand evaluations unsequenced.
std::expected<ssa::Ref, Unimplemented> lower_compound_assignment(FunctionState &state, const Expression &expression,
                                                                 const AssignmentExpression &assignment) {
  const auto value = lower_right_operand(state, *assignment.op, *assignment.value);
  if (!value) return value;
  const auto update = lower_update(state, expression, *assignment.target, *assignment.op, *value,
                                   assignment.value->type.type, assignment.computation_lhs,
                                   assignment.computation_result);
  if (!update) return std::unexpected(update.error());
  return update->stored;
}

// Places a load of a scalar member of a record rvalue (e.g., f().m), after EmitLValueForField on a materialized base in
// Clang. Returns Unimplemented for a bit-field and for a member of record or array type.
std::expected<ssa::Ref, Unimplemented> lower_rvalue_member(FunctionState &state, const Expression &expression,
                                                           const MemberAccessExpression &access) {
  const auto object = object_access(expression.type.type, state.layout());
  if (access.member->width) return std::unexpected(Unimplemented{expression.site, "a bit-field member"});
  else if (!object) return unimplemented(expression);
  const auto record = lower_record_value(state, *access.operand);
  if (!record) return record;
  const LValue member{place_offset_address(state, *record, access.member->offset), *object, {}};
  return place_load(state, member);
}

// Returns the address of the assigned record, since a record has no scalar value. Lowers the right operand before the
// left, as lower_assignment does for a scalar.
std::expected<ssa::Ref, Unimplemented> lower_record_assignment(FunctionState &state,
                                                               const AssignmentExpression &assignment) {
  const auto source = lower_record_value(state, *assignment.value);
  if (!source) return source;
  const auto destination = lower_lvalue_address(state, *assignment.target);
  if (!destination) return destination;
  const Expression &target = *assignment.target;
  const auto copied = place_aggregate_copy(state, *source, *destination, target.type, target.site);
  if (!copied) return std::unexpected(copied.error());
  return *destination;
}

// Returns the Ref stored by an assignment, which is the value of the expression (C23 6.5.16p3).
std::expected<ssa::Ref, Unimplemented> lower_assignment(FunctionState &state, const Expression &expression,
                                                        const AssignmentExpression &assignment) {
  if (assignment.op) return lower_compound_assignment(state, expression, assignment);
  else if (is_record(expression.type.type)) return lower_record_assignment(state, assignment);
  const auto value = lower_expression(state, *assignment.value);
  if (!value) return value;
  const auto target = lower_lvalue(state, *assignment.target);
  if (!target) return std::unexpected(target.error());
  place_store(state, *value, *target);
  return value;
}

// Returns the Ref loaded by a postfix '++' or '--' and the Ref stored by a prefix '++' or '--' (C23 6.5.2.4p2,
// 6.5.3.1p2).
std::expected<ssa::Ref, Unimplemented> lower_increment(FunctionState &state, const Expression &expression,
                                                       const IncrementExpression &increment) {
  const ssa::Ref one = state.builder.get_con({i64{1}});
  // The constant 1 has no type to convert, so the right operand type is empty.
  const auto update = lower_update(state, expression, *increment.operand, binary_op(increment.op), one, {},
                                   increment.computation_lhs, increment.computation_result);
  if (!update) return std::unexpected(update.error());
  const auto op = increment.op;
  const bool is_postfix = op == IncrementOp::PostfixIncrement || op == IncrementOp::PostfixDecrement;
  return is_postfix ? update->loaded : update->stored;
}

// Lowers the left operand of a comma operation before the right (C23 6.5.17p2), after VisitBinComma in Clang. Returns
// the Ref of the right operand's value, or of its address for a record.
std::expected<ssa::Ref, Unimplemented> lower_comma(FunctionState &state, const CommaExpression &comma) {
  const auto discarded = lower_any_expression(state, *comma.lhs);
  if (!discarded) return discarded;
  else return lower_any_expression(state, *comma.rhs);
}
} // namespace

ssa::Ref place_offset_address(FunctionState &state, ssa::Ref base, u64 offset) {
  if (offset == 0) return base;
  const ssa::Ref constant = state.builder.get_con({static_cast<i64>(offset)});
  return state.builder.place(ssa::Op::Add, ssa::pointer_class(state.layout()).value(), {base, constant});
}

std::expected<void, Unimplemented> place_aggregate_copy(FunctionState &state, ssa::Ref source, ssa::Ref destination,
                                                        QualifiedType type, SourceSite site) {
  if (type.qualifiers.is_volatile) return std::unexpected(Unimplemented{site, "a volatile aggregate"});
  const auto layout = object_layout(type.type, state.layout());
  if (!layout || layout->size > ssa::Operation::max_size)
    return std::unexpected(Unimplemented{site, "a type with no layout or a size of 2^24 bytes or more"});
  // A blit has no result, so its class is I16, the only class its OpInfo allows.
  state.builder.place({ssa::Operation::blit(static_cast<u32>(layout->size)), ssa::ValueClass::I16, {},
                       {source, destination}});
  return {};
}

std::expected<ssa::Ref, Unimplemented> lower_expression(FunctionState &state, const Expression &expression) {
  if (const auto *constant = std::get_if<IntegerConstant>(&expression.node))
    return lower_integer_constant(state, expression, constant->value);
  else if (const auto *enumeration_constant = std::get_if<EnumerationConstant>(&expression.node))
    return lower_integer_constant(state, expression, enumeration_constant->value);
  // Array bounds are constant, so sizeof and alignof yield a constant and skip the operand (C23 6.5.3.4p2, p3).
  else if (const auto *query = std::get_if<SizeQueryExpression>(&expression.node))
    return lower_integer_constant(state, expression, query->value);
  else if (const Expression &inner = ignore_parens(expression); &inner != &expression)
    return lower_expression(state, inner);
  else if (const auto *binary = std::get_if<BinaryExpression>(&expression.node))
    return lower_binary(state, expression, *binary);
  else if (const auto *unary = std::get_if<UnaryExpression>(&expression.node))
    return lower_unary(state, expression, *unary);
  else if (const auto *conversion = std::get_if<Conversion>(&expression.node))
    return lower_conversion(state, expression, *conversion);
  else if (const auto *assignment = std::get_if<AssignmentExpression>(&expression.node))
    return lower_assignment(state, expression, *assignment);
  else if (const auto *increment = std::get_if<IncrementExpression>(&expression.node))
    return lower_increment(state, expression, *increment);
  else if (const auto *comma = std::get_if<CommaExpression>(&expression.node)) return lower_comma(state, *comma);
  else if (const auto *conditional = std::get_if<ConditionalExpression>(&expression.node))
    return lower_conditional_operator(state, expression, *conditional);
  else if (const auto *address_of = std::get_if<AddressOfExpression>(&expression.node))
    return lower_address_of(state, *address_of);
  else if (const auto *call = std::get_if<CallExpression>(&expression.node))
    return lower_call(state, expression, *call);
  else if (const auto *access = std::get_if<MemberAccessExpression>(&expression.node))
    return lower_rvalue_member(state, expression, *access);
  // nullptr has the object representation of a null void * (C23 7.21.2p3). That is all bits zero on our targets.
  else if (std::holds_alternative<NullptrConstant>(expression.node)) return ssa::zero_con;
  else return unimplemented(expression);
}

std::expected<ssa::Ref, Unimplemented> lower_record_value(FunctionState &state, const Expression &expression) {
  const Expression *value = &ignore_parens(expression);
  const auto *conversion = std::get_if<Conversion>(&value->node);
  if (conversion && conversion->kind == ConversionKind::Implicit) value = &ignore_parens(*conversion->operand);
  if (value->category == ValueCategory::LValue) {
    if (value->type.qualifiers.is_volatile) return std::unexpected(Unimplemented{value->site, "a volatile record"});
    return lower_lvalue_address(state, *value);
  } else if (std::holds_alternative<AssignmentExpression>(value->node) ||
             std::holds_alternative<CallExpression>(value->node) ||
             std::holds_alternative<CommaExpression>(value->node))
    return lower_expression(state, *value);
  else if (const auto *access = std::get_if<MemberAccessExpression>(&value->node)) {
    const auto record = lower_record_value(state, *access->operand);
    return record ? place_offset_address(state, *record, access->member->offset) : record;
  } else return unimplemented(*value);
}

std::expected<void, Unimplemented> lower_record_initializer(FunctionState &state, const Expression &initializer,
                                                            ssa::Ref destination, QualifiedType type) {
  const auto source = lower_record_value(state, initializer);
  if (!source) return std::unexpected(source.error());
  return place_aggregate_copy(state, *source, destination, type, initializer.site);
}

std::expected<ssa::Ref, Unimplemented> lower_operand(FunctionState &state, const Expression &operand) {
  const Expression &inner = ignore_parens(operand);
  if (inner.category == ValueCategory::RValue) return lower_expression(state, inner);
  const auto lvalue = lower_lvalue(state, inner);
  if (!lvalue) return std::unexpected(lvalue.error());
  return place_load(state, *lvalue);
}

std::expected<ssa::Ref, Unimplemented> lower_any_expression(FunctionState &state, const Expression &expression) {
  if (is_record(expression.type.type)) return lower_record_value(state, expression);
  else if (is_array(expression.type.type) && expression.category == ValueCategory::LValue)
    return lower_lvalue_address(state, expression);
  else return lower_operand(state, expression);
}

void place_store(FunctionState &state, ssa::Ref value, const LValue &target) {
  const ssa::DataType type{ssa::Encoding::Bits, target.access.load.bits};
  // A Store has no result, so it carries I16, the only class its row allows.
  state.builder.place({ssa::Operation::memory(ssa::Op::Store, type, target.flags), ssa::ValueClass::I16, {},
                       {value, target.address}});
}

} // namespace pepp::tc::c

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
#include "core/compile/ir_tac/constant.hpp"
#include "core/langs/c/lower/call.hpp"
#include "core/langs/c/lower/condition.hpp"
#include "core/langs/c/lower/data.hpp"
#include "core/langs/c/lower/debug_location.hpp"
#include "core/langs/c/lower/declaration.hpp"
#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/lower/variably_modified_type.hpp"
#include "core/langs/c/lower/variadic.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/integer_value.hpp"
#include "core/langs/c/types/layout.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::c {

namespace {
// Returns the Ref of the value extended by the signedness of the expression's type. The class of the instruction using
// the Ref sets its width.
tac::Ref lower_integer_constant(FunctionState &state, const Expression &expression, u64 value) {
  return state.fn.get_con({as_signed({value, expression.type.type})});
}

// The IL operations for a C binary operator, chosen by the signedness of the left operand. A Cmp also has a predicate
// for each signedness.
struct BinaryOperation {
  expr::BinaryOp op;
  tac::Opcode signed_opcode;
  tac::Opcode unsigned_opcode;
  tac::Predicate signed_predicate = tac::Predicate::None;
  tac::Predicate unsigned_predicate = tac::Predicate::None;
};

// The operators of C23 6.5.5 to 6.5.12. Signed '>>' of a negative value is implementation-defined (C23 6.5.7p5), so we
// select Sar, which keeps the sign.
constexpr std::array binary_operations{
    BinaryOperation{expr::BinaryOp::Multiply, tac::Opcode::Mul, tac::Opcode::Mul},
    BinaryOperation{expr::BinaryOp::Divide, tac::Opcode::Div, tac::Opcode::Udiv},
    BinaryOperation{expr::BinaryOp::Modulo, tac::Opcode::Rem, tac::Opcode::Urem},
    BinaryOperation{expr::BinaryOp::Add, tac::Opcode::Add, tac::Opcode::Add},
    BinaryOperation{expr::BinaryOp::Subtract, tac::Opcode::Sub, tac::Opcode::Sub},
    BinaryOperation{expr::BinaryOp::ShiftLeft, tac::Opcode::Shl, tac::Opcode::Shl},
    BinaryOperation{expr::BinaryOp::ShiftRight, tac::Opcode::Sar, tac::Opcode::Shr},
    BinaryOperation{expr::BinaryOp::Less, tac::Opcode::Cmp, tac::Opcode::Cmp, tac::Predicate::Slt, tac::Predicate::Ult},
    BinaryOperation{expr::BinaryOp::LessEqual, tac::Opcode::Cmp, tac::Opcode::Cmp, tac::Predicate::Sle,
                    tac::Predicate::Ule},
    BinaryOperation{expr::BinaryOp::Greater, tac::Opcode::Cmp, tac::Opcode::Cmp, tac::Predicate::Sgt,
                    tac::Predicate::Ugt},
    BinaryOperation{expr::BinaryOp::GreaterEqual, tac::Opcode::Cmp, tac::Opcode::Cmp, tac::Predicate::Sge,
                    tac::Predicate::Uge},
    BinaryOperation{expr::BinaryOp::Equal, tac::Opcode::Cmp, tac::Opcode::Cmp, tac::Predicate::Eq, tac::Predicate::Eq},
    BinaryOperation{expr::BinaryOp::NotEqual, tac::Opcode::Cmp, tac::Opcode::Cmp, tac::Predicate::Ne,
                    tac::Predicate::Ne},
    BinaryOperation{expr::BinaryOp::BitAnd, tac::Opcode::And, tac::Opcode::And},
    BinaryOperation{expr::BinaryOp::BitXor, tac::Opcode::Xor, tac::Opcode::Xor},
    BinaryOperation{expr::BinaryOp::BitOr, tac::Opcode::Or, tac::Opcode::Or},
};

// Returns the Ref of a value truncated to a narrower class.
tac::Ref append_truncation(FunctionState &state, tac::Ref value, tac::ValueClass from, tac::ValueClass to) {
  return state.builder.append_instruction(tac::Operation{tac::Opcode::Trunc, tac::data_type_of(from)}, to, {value});
}

// Returns the Ref of a value extended from the width of a data type to a wider class.
tac::Ref append_extension(FunctionState &state, tac::Ref value, tac::DataType type, tac::ValueClass to) {
  return state.builder.append_instruction(tac::Operation{tac::Opcode::Ext, type}, to, {value});
}

// Returns the Ref of a value shifted by a constant.
tac::Ref append_constant_shift(FunctionState &state, tac::Opcode opcode, tac::Ref value, u16 amount,
                               tac::ValueClass cls) {
  if (amount == 0) return value;
  return state.builder.append_instruction(opcode, cls, {value, state.fn.get_con({i64{amount}})});
}

// Returns the Ref of a value's low bits, sign- or zero-extended to fill a class.
tac::Ref append_low_bits(FunctionState &state, tac::Ref value, u16 width, bool is_signed, tac::ValueClass cls) {
  const auto unused = static_cast<u16>(tac::width_of(cls) - width);
  const tac::DataType type = integer_data_type(is_signed, static_cast<u8>(width));
  if (unused == 0) return value;
  // An Ext reads its operand in the promoted class of its data type.
  else if (tac::is_valid(type) && tac::promoted_class(type, state.layout()) == cls)
    return append_extension(state, value, type, cls);
  else if (is_signed) {
    const tac::Ref shifted = append_constant_shift(state, tac::Opcode::Shl, value, unused, cls);
    return append_constant_shift(state, tac::Opcode::Sar, shifted, unused, cls);
  }
  const tac::Ref mask = state.fn.get_con({static_cast<i64>(bits::mask_bits(static_cast<u8>(width)))});
  return state.builder.append_instruction(tac::Opcode::And, cls, {value, mask});
}

// Returns the Ref of the 0 or 1 produced by comparing a value with zero under a predicate, in the result class.
tac::Ref compare_with_zero(FunctionState &state, tac::Predicate predicate, tac::Ref value, tac::ValueClass from,
                           tac::ValueClass to) {
  const tac::Operation compare{tac::Opcode::Cmp, predicate, tac::data_type_of(from)};
  return state.builder.append_instruction(compare, to, {value, tac::zero_con});
}

// Returns the Ref of a shift's right operand, truncated to the class of int that Shl, Sar and Shr take. A constant
// keeps its Ref, since it has no class. A negative amount, or one at least the width of the promoted left operand, is
// undefined (C23 6.5.7p3), so truncation changes only undefined shifts.
tac::Ref lower_shift_amount(FunctionState &state, const Expression &amount_expression) {
  const auto cls = value_class_of(amount_expression.type.type, state.layout());
  if (!cls) throw unimplemented(amount_expression);
  const auto amount = lower_expression(state, amount_expression);
  const tac::ValueClass int_class = tac::integer_class(state.layout(), IntKind::Int).value();
  if (amount.kind == tac::RefKind::Con || *cls == int_class) return amount;
  return append_truncation(state, amount, *cls, int_class);
}

// Returns the Ref of the right operand of a binary operator, narrowed to the class of int for a shift.
tac::Ref lower_right_operand(FunctionState &state, expr::BinaryOp op, const Expression &operand) {
  const bool is_shift = op == expr::BinaryOp::ShiftLeft || op == expr::BinaryOp::ShiftRight;
  return is_shift ? lower_shift_amount(state, operand) : lower_expression(state, operand);
}

// Returns the Ref of a value converted to another class. Extends by the source signedness when the class widens,
// truncates when it narrows, and returns the value unchanged at equal size.
tac::Ref append_integer_cast(FunctionState &state, tac::Ref value, tac::ValueClass from, tac::ValueClass to,
                             bool is_signed) {
  if (tac::size_of(to) > tac::size_of(from))
    return append_extension(state, value, integer_data_type(is_signed, static_cast<u8>(8 * tac::size_of(from))), to);
  else if (tac::size_of(to) < tac::size_of(from)) return append_truncation(state, value, from, to);
  else return value;
}

// A binary operation whose operands are already lowered.
struct BinOpInfo {
  expr::BinaryOp op;
  tac::Ref lhs;
  tac::Ref rhs;
  // Selects the signedness of the operation and the data type of a comparison. For 'I + P', it also selects the
  // signedness of the index.
  TypeRef lhs_type;
  // Selects the signedness of the index of 'P + I' or 'P - I'. Empty for the constant 1 of an increment.
  TypeRef rhs_type;
  TypeRef result_type;
};

// Returns the Ref of the pointee's size in bytes, in the given class.
tac::Ref lower_pointee_size(FunctionState &state, const Expression &expression, TypeRef pointer_type,
                            tac::ValueClass cls) {
  if (const auto size = pointee_size(pointer_type, state.layout())) return state.fn.get_con({static_cast<i64>(*size)});
  const auto *pointee = pointee_of(pointer_type);
  if (!pointee || !is_variable_length_array(pointee->type)) throw unimplemented(expression);
  const auto size_class = tac::integer_class(state.layout(), state.layout().size_type).value();
  return append_integer_cast(state, lower_type_size(state, pointee->type), size_class, cls, false);
}

// Returns the Ref of an index converted to the class of the pointer it offsets. The conversion extends by the
// signedness of the index. A constant has no class, so it stays a constant, zero-extended if its type is unsigned.
tac::Ref convert_index(FunctionState &state, const Expression &expression, tac::Ref index, TypeRef index_type,
                       tac::ValueClass pointer_class) {
  const auto traits = integer_traits(index_type);
  if (index.kind == tac::RefKind::Con) {
    const auto value = tac::integer_constant(state.fn, index);
    if (!value || !traits || traits->is_signed) return index;
    return state.fn.get_con({static_cast<i64>(static_cast<u64>(*value) & bits::mask_bits(traits->width))});
  }
  const auto from = value_class_of(index_type, state.layout());
  if (!from || !traits) throw unimplemented(expression);
  return append_integer_cast(state, index, *from, pointer_class, traits->is_signed);
}

// Returns the Ref of an index times the size of the pointee, in the pointer's class (C23 6.5.6p10, footnote 118).
tac::Ref append_scaled_index(FunctionState &state, const Expression &expression, tac::Ref index, TypeRef pointer_type,
                             tac::ValueClass pointer_class) {
  const auto constant_index = tac::integer_constant(state.fn, index);
  const auto constant_size = pointee_size(pointer_type, state.layout());
  if (constant_index && constant_size)
    return state.fn.get_con({static_cast<i64>(static_cast<u64>(*constant_index) * *constant_size)});
  else if (constant_size == 1) return index;
  const tac::Ref size = lower_pointee_size(state, expression, pointer_type, pointer_class);
  return state.builder.append_instruction(tac::Opcode::Mul, pointer_class, {index, size});
}

// Returns the Ref of 'P + I', 'I + P' or 'P - I' (C23 6.5.6p9).
tac::Ref append_pointer_offset(FunctionState &state, const Expression &expression, const BinOpInfo &info) {
  const bool is_pointer_first = is_pointer(info.lhs_type);
  const tac::Ref pointer = is_pointer_first ? info.lhs : info.rhs;
  const tac::Ref index = is_pointer_first ? info.rhs : info.lhs;
  const TypeRef index_type = is_pointer_first ? info.rhs_type : info.lhs_type;
  const auto cls = value_class_of(info.result_type, state.layout());
  if (!cls) throw unimplemented(expression);
  const auto converted = convert_index(state, expression, index, index_type, *cls);
  const tac::Ref offset = append_scaled_index(state, expression, converted, info.result_type, *cls);
  const tac::Opcode opcode = info.op == expr::BinaryOp::Add ? tac::Opcode::Add : tac::Opcode::Sub;
  return state.builder.append_instruction(opcode, *cls, {pointer, offset});
}

// Returns the Ref of 'P - Q', the number of elements between two pointers, in the class of ptrdiff_t (C23 6.5.6p10).
tac::Ref append_pointer_difference(FunctionState &state, const Expression &expression, const BinOpInfo &info) {
  const auto cls = value_class_of(info.result_type, state.layout());
  const auto pointer_class = value_class_of(info.lhs_type, state.layout());
  if (!cls || !pointer_class) throw unimplemented(expression);
  // A pointer extends as an unsigned value.
  const tac::Ref lhs = append_integer_cast(state, info.lhs, *pointer_class, *cls, false);
  const tac::Ref rhs = append_integer_cast(state, info.rhs, *pointer_class, *cls, false);
  const tac::Ref bytes = state.builder.append_instruction(tac::Opcode::Sub, *cls, {lhs, rhs});
  if (pointee_size(info.lhs_type, state.layout()) == 1) return bytes;
  const tac::Ref size = lower_pointee_size(state, expression, info.lhs_type, *cls);
  return state.builder.append_instruction(tac::Opcode::Div, *cls, {bytes, size});
}

// Returns the Ref of '+' or '-' with a pointer operand (C23 6.5.6p2, p3).
tac::Ref append_pointer_arithmetic(FunctionState &state, const Expression &expression, const BinOpInfo &info) {
  if (is_pointer(info.lhs_type) && is_pointer(info.rhs_type)) return append_pointer_difference(state, expression, info);
  else return append_pointer_offset(state, expression, info);
}

// Returns true if a result may not fit in the width of the operands (e.g., the least signed value divided by -1).
bool can_exceed_width(expr::BinaryOp op, bool is_signed) noexcept {
  using enum expr::BinaryOp;
  return op == Add || op == Subtract || op == Multiply || op == ShiftLeft || (op == Divide && is_signed);
}

// Returns the Ref of a binary operator applied to two integer or pointer operands.
tac::Ref append_binary_operation(FunctionState &state, const Expression &expression, const BinOpInfo &info) {
  const auto row = std::ranges::find(binary_operations, info.op, &BinaryOperation::op);
  const auto cls = value_class_of(info.result_type, state.layout());
  const auto operand_class = value_class_of(info.lhs_type, state.layout());
  const auto traits = integer_or_pointer_traits(info.lhs_type, state.layout());
  const bool is_additive = info.op == expr::BinaryOp::Add || info.op == expr::BinaryOp::Subtract;
  if (row == binary_operations.end() || !cls || !operand_class || !traits) throw unimplemented(expression);
  else if (is_additive && (is_pointer(info.lhs_type) || is_pointer(info.rhs_type)))
    return append_pointer_arithmetic(state, expression, info);
  // Besides '+' and '-', only a comparison accepts a pointer.
  else if (row->signed_opcode != tac::Opcode::Cmp && (is_pointer(info.lhs_type) || is_pointer(info.result_type)))
    throw unimplemented(expression);
  const tac::Opcode opcode = traits->is_signed ? row->signed_opcode : row->unsigned_opcode;
  const tac::Predicate predicate = traits->is_signed ? row->signed_predicate : row->unsigned_predicate;
  const tac::DataType data_type = opcode == tac::Opcode::Cmp ? tac::data_type_of(*operand_class) : tac::DataType{};
  const tac::Ref result =
      state.builder.append_instruction(tac::Operation{opcode, predicate, data_type}, *cls, {info.lhs, info.rhs});
  // The integer promotions leave a _BitInt narrower than its class (C23 6.3.1.1p2), so extend the result again.
  if (!can_exceed_width(info.op, traits->is_signed)) return result;
  else return append_low_bits(state, result, traits->width, traits->is_signed, *cls);
}

// Returns the Ref of applying a binary operator to integers, or of comparing pointers. An arithmetic or bitwise
// operator converts both operands to the common real type, which is also its result type (C23 6.5.5p4, 6.5.6p5,
// 6.5.10p3 to 6.5.12p3). A shift promotes each operand separately, and its result has the promoted type of the left
// operand (C23 6.5.7p3). A comparison converts integer operands like an arithmetic operator and yields an int (C23
// 6.5.8p4, 6.5.8p7, 6.5.9p4, 6.5.9p5). '&&' and '||' go to lower_logical_operator.
tac::Ref lower_binary(FunctionState &state, const Expression &expression, const BinaryExpression &binary) {
  if (binary.op == expr::BinaryOp::LogicalAnd || binary.op == expr::BinaryOp::LogicalOr)
    return lower_logical_operator(state, expression);
  else if (!value_class_of(binary.rhs->type.type, state.layout())) throw unimplemented(expression);
  // C23 6.5p3 leaves the operands unsequenced. We evaluate the left operand first.
  const auto lhs = lower_expression(state, *binary.lhs);
  const auto rhs = lower_right_operand(state, binary.op, *binary.rhs);
  const BinOpInfo info{binary.op, lhs, rhs, binary.lhs->type.type, binary.rhs->type.type, expression.type.type};
  return append_binary_operation(state, expression, info);
}

// Returns the Ref of '!' applied to an integer or pointer, as 0 == E with type int (C23 6.5.3.3p5). The operand keeps
// its class.
tac::Ref lower_logical_not(FunctionState &state, const Expression &expression, const UnaryExpression &unary) {
  const auto cls = value_class_of(expression.type.type, state.layout());
  const auto operand_class = value_class_of(unary.operand->type.type, state.layout());
  if (!cls || !operand_class) throw unimplemented(expression);
  const auto operand = lower_expression(state, *unary.operand);
  return compare_with_zero(state, tac::Predicate::Eq, operand, *operand_class, *cls);
}

// Returns the Ref of a unary '+', '-' or '~' applied to an integer. The result has the promoted type of the
// operand (C23 6.5.3.3p2 to p4). Lower '~' as an exclusive or with -1, since the IL has no complement operation.
tac::Ref lower_unary(FunctionState &state, const Expression &expression, const UnaryExpression &unary) {
  if (unary.op == expr::UnaryOp::LogicalNot) return lower_logical_not(state, expression, unary);
  const auto cls = value_class_of(expression.type.type, state.layout());
  const auto traits = integer_traits(expression.type.type);
  if (!cls || !traits) throw unimplemented(expression);
  const auto operand = lower_expression(state, *unary.operand);
  if (unary.op == expr::UnaryOp::Plus) return operand;
  const tac::Ref result =
      unary.op == expr::UnaryOp::Minus
          ? state.builder.append_instruction(tac::Opcode::Neg, *cls, {operand})
          : state.builder.append_instruction(tac::Opcode::Xor, *cls, {operand, state.fn.get_con({i64{-1}})});
  return append_low_bits(state, result, traits->width, traits->is_signed, *cls);
}

// Returns true if the destination type represents every value of the source type, so a conversion leaves each one
// unchanged (C23 6.3.1.3p1).
bool represents_all_values(IntegerTraits from, IntegerTraits to) noexcept {
  if (from.is_signed == to.is_signed) return from.width <= to.width;
  else return !from.is_signed && from.width < to.width;
}

// Returns the address of an lvalue, of a member of a record rvalue, or of the function designated by '*'.
tac::Ref lower_lvalue_address(FunctionState &state, const Expression &lvalue) {
  const Expression &inner = ignore_parens(lvalue);
  if (const auto *reference = std::get_if<IdentifierReference>(&inner.node)) {
    // A static-duration identifier without a slot designates a static local, a file-scope object, or the object a
    // block-scope 'extern' declaration names.
    const auto slot = state.object_slots.find(reference->entity);
    if (slot != state.object_slots.end()) return slot->second.address;
    else if (reference->duration == StorageDuration::Static)
      return symbol_address(state, state.module_state.get_or_create_object_symbol(reference->entity, reference->name));
    else throw unimplemented(inner);
  } else if (const auto *indirection = std::get_if<IndirectionExpression>(&inner.node))
    return lower_lvalue_conversion(state, *indirection->operand);
  else if (const auto *literal = std::get_if<StringLiteral>(&inner.node))
    return symbol_address(state, get_or_create_string_symbol(state.module_state, *literal));
  else if (const auto *access = std::get_if<MemberAccessExpression>(&inner.node)) {
    const Expression &operand = *access->operand;
    if (operand.category == ValueCategory::LValue)
      return append_offset_address(state, lower_lvalue_address(state, operand), access->member->offset);
    // Only an array member exposes the address of a record rvalue (C23 6.2.4p8), so align the record here.
    const bts::StringID name = state.module_state.module.names.intern("tmp");
    const auto object = align_record(state, name, lower_record_value(state, operand), operand.type.type, operand.site);
    return append_offset_address(state, object.address, access->member->offset);
  } else if (std::holds_alternative<CompoundLiteral>(inner.node)) return lower_compound_literal(state, inner);
  else throw unimplemented(inner);
}

// Returns the lvalue of a bit-field member, given the address of its record.
LValue lower_bit_field_lvalue(FunctionState &state, const Expression &expression, const MemberAccessExpression &access,
                              tac::Ref record) {
  const auto object = object_access(expression.type.type, state.layout());
  if (!object) throw unimplemented(expression);
  const auto accesses = bit_field_accesses(*access.member, state.layout());
  return LValue{.address = append_offset_address(state, record, accesses.front().storage_offset),
                .access = *object,
                .flags = memory_flags(expression.type.qualifiers),
                .bit_field_accesses = accesses};
}

// Returns the address of the function that an identifier designates, or nullopt if the expression is not such an
// identifier.
std::optional<tac::Ref> function_address(FunctionState &state, const Expression &expression) {
  const Expression &inner = ignore_parens(expression);
  const auto *reference = std::get_if<IdentifierReference>(&inner.node);
  const auto *type = get_as<FunctionType>(inner.type.type);
  if (!reference || !type) return std::nullopt;
  const auto symbol = state.module_state.get_or_create_function_symbol(reference->entity, reference->name, *type);
  if (reference->is_noreturn) state.module_state.noreturn_functions.insert(symbol);
  return symbol_address(state, symbol);
}

// Returns the address yielded by '&' (C23 6.5.3.2p3) or decay (C23 6.3.2.1p3, p4) for an operand. For '&*E', neither
// operator is evaluated, so the result is the value of E even if E is null.
tac::Ref lower_address_of(FunctionState &state, const Expression &operand) {
  if (const auto address = function_address(state, operand)) return *address;
  else return lower_lvalue_address(state, operand);
}

// Returns the Ref of the bit-field part in a loaded integer, sign- or zero-extended.
tac::Ref append_bit_field_extraction(FunctionState &state, const BitFieldAccess &field, tac::Ref loaded) {
  const tac::ValueClass cls = field.storage.cls;
  // The load extends to the class, so a part ending at the load's top bit needs no other extension.
  const bool is_extended = field.bit_position + field.width == field.storage.load.bits;
  if (field.storage.load.encoding == tac::Encoding::Signed) {
    const auto left = static_cast<u16>(is_extended ? 0 : tac::width_of(cls) - field.bit_position - field.width);
    const tac::Ref shifted = append_constant_shift(state, tac::Opcode::Shl, loaded, left, cls);
    return append_constant_shift(state, tac::Opcode::Sar, shifted, left + field.bit_position, cls);
  }
  const tac::Ref shifted = append_constant_shift(state, tac::Opcode::Shr, loaded, field.bit_position, cls);
  return is_extended ? shifted : append_low_bits(state, shifted, field.width, false, cls);
}

// Returns the Ref of the loaded integer with its bit-field part replaced by the low bits of a value.
tac::Ref append_bit_field_insertion(FunctionState &state, const BitFieldAccess &field, tac::Ref loaded,
                                    tac::Ref value) {
  const tac::ValueClass cls = field.storage.cls;
  const u64 field_mask = bits::mask_bits(static_cast<u8>(field.width)) << field.bit_position;
  const u64 other_bits = bits::mask_bits(field.storage.load.bits) & ~field_mask;
  const tac::Ref cleared = state.builder.append_instruction(tac::Opcode::And, cls,
                                                            {loaded, state.fn.get_con({static_cast<i64>(other_bits)})});
  const tac::Ref masked = append_low_bits(state, value, field.width, false, cls);
  const tac::Ref shifted = append_constant_shift(state, tac::Opcode::Shl, masked, field.bit_position, cls);
  return state.builder.append_instruction(tac::Opcode::Or, cls, {cleared, shifted});
}

// Returns the storage loaded and stored by one access of a bit-field.
LValue storage_lvalue(FunctionState &state, const LValue &lvalue, const BitFieldAccess &access) {
  const u64 distance = access.storage_offset - lvalue.bit_field_accesses.front().storage_offset;
  return {append_offset_address(state, lvalue.address, distance), access.storage, lvalue.flags};
}

// Returns the Ref of a bit-field's value, joining the parts loaded by its accesses.
tac::Ref append_bit_field_load(FunctionState &state, const LValue &lvalue) {
  const tac::ValueClass cls = lvalue.access.cls;
  std::optional<tac::Ref> value;
  for (const BitFieldAccess &access : lvalue.bit_field_accesses) {
    const tac::Ref loaded = append_load(state, storage_lvalue(state, lvalue, access));
    const tac::Ref extracted = append_bit_field_extraction(state, access, loaded);
    const tac::Ref part = append_integer_cast(state, extracted, access.storage.cls, cls,
                                              access.storage.load.encoding == tac::Encoding::Signed);
    const tac::Ref shifted = append_constant_shift(state, tac::Opcode::Shl, part, access.value_position, cls);
    value = value ? state.builder.append_instruction(tac::Opcode::Or, cls, {*value, shifted}) : shifted;
  }
  return value.value();
}

// Appends a store for each access of a bit-field. Returns the value that the bit-field then has.
tac::Ref append_bit_field_store(FunctionState &state, tac::Ref value, const LValue &target) {
  const tac::ValueClass cls = target.access.cls;
  const bool is_signed = target.access.load.encoding == tac::Encoding::Signed;
  u16 width = 0;
  for (const BitFieldAccess &access : target.bit_field_accesses) {
    LValue storage = storage_lvalue(state, target, access);
    // Load the storage unsigned, since the insertion clears the bits above the part.
    storage.access.load.encoding = tac::Encoding::Unsigned;
    const tac::Ref shifted = append_constant_shift(state, tac::Opcode::Shr, value, access.value_position, cls);
    const tac::Ref converted = append_integer_cast(state, shifted, cls, storage.access.cls, is_signed);
    const bool fills_storage = access.width == storage.access.load.bits;
    const tac::Ref stored =
        fills_storage ? converted : append_bit_field_insertion(state, access, append_load(state, storage), converted);
    append_store(state, stored, storage);
    width += access.width;
  }
  return append_low_bits(state, value, width, is_signed, cls);
}

// Returns the Ref of a value converted between integer and pointer types.
tac::Ref lower_scalar_conversion(FunctionState &state, const Expression &expression, tac::Ref value, TypeRef from_type,
                                 TypeRef to_type) {
  const auto from = value_class_of(from_type, state.layout());
  const auto to = object_access(to_type, state.layout());
  // A pointer converts as an unsigned integer of its width. C23 6.3.2.3p5 and p6 leave the result to us.
  const auto from_traits = integer_or_pointer_traits(from_type, state.layout());
  const auto to_traits = integer_or_pointer_traits(to_type, state.layout());
  if (!from || !to || !from_traits || !to_traits) throw unimplemented(expression);
  // C23 6.3.1.2p1.
  else if (is_bool(to_type)) return compare_with_zero(state, tac::Predicate::Ne, value, *from, to->cls);
  const tac::Ref converted = append_integer_cast(state, value, *from, to->cls, from_traits->is_signed);
  // Wrap a value outside the range of the destination (C23 6.3.1.3p2). C23 6.3.1.3p3 lets us wrap to a signed type too.
  if (represents_all_values(*from_traits, *to_traits)) return converted;
  else return append_low_bits(state, converted, to_traits->width, to_traits->is_signed, to->cls);
}

// Returns the Ref of the operand converted to the type of the expression. Load an lvalue operand first (C23 6.3.2.1p2).
// A function designator decays to its address (C23 6.3.2.1p4). An array decays to the address of its first element,
// which equals the address of the array (C23 6.3.2.1p3). For a conversion to void, lower the operand only for its side
// effects, and return the null Ref (C23 6.3.2.2p1).
tac::Ref lower_conversion(FunctionState &state, const Expression &expression, const Conversion &conversion) {
  const Expression &operand = *conversion.operand;
  if (conversion.kind == ConversionKind::Explicit)
    lower_variably_modified_type(state, expression.type.type, conversion.typeof_operand);
  if (is_void(expression.type.type)) {
    lower_any_expression(state, operand);
    return {};
  } else if (conversion.kind == ConversionKind::Decay) return lower_address_of(state, operand);
  const auto value = lower_lvalue_conversion(state, operand);
  return lower_scalar_conversion(state, expression, value, operand.type.type, expression.type.type);
}

// The result of one update of an object.
struct CompoundAssignmentResult {
  // The value before the update.
  tac::Ref loaded;
  // The value after the update, in the type of the object.
  tac::Ref stored;
};

// Updates an object as 'E1 op= E2' does (C23 6.5.16.2p4), and returns the values it loaded and stored. The operator
// applies in the computation types, and the result converts to the type of E1 (C23 6.5.16.1p2). E1's address is
// computed once.
CompoundAssignmentResult append_compound_assignment(FunctionState &state, const Expression &expression,
                                                    const Expression &target, expr::BinaryOp op, tac::Ref rhs,
                                                    TypeRef rhs_type, TypeRef computation_lhs,
                                                    TypeRef computation_result) {
  const auto lvalue = lower_lvalue(state, target);
  const tac::Ref loaded = append_load(state, lvalue);
  const auto lhs = lower_scalar_conversion(state, expression, loaded, target.type.type, computation_lhs);
  const BinOpInfo info{op, lhs, rhs, computation_lhs, rhs_type, computation_result};
  const auto result = append_binary_operation(state, expression, info);
  const auto converted = lower_scalar_conversion(state, expression, result, computation_result, target.type.type);
  return CompoundAssignmentResult{loaded, append_store(state, converted, lvalue)};
}

// Lower the right operand before loading the target, since C23 6.5.16p3 leaves the evaluations unsequenced.
tac::Ref lower_compound_assignment(FunctionState &state, const Expression &expression,
                                   const AssignmentExpression &assignment) {
  const auto value = lower_right_operand(state, *assignment.op, *assignment.value);
  return append_compound_assignment(state, expression, *assignment.target, *assignment.op, value,
                                    assignment.value->type.type, assignment.computation_lhs,
                                    assignment.computation_result)
      .stored;
}

// Appends a load of a scalar member of a record rvalue (e.g., f().m).
tac::Ref lower_rvalue_member(FunctionState &state, const Expression &expression, const MemberAccessExpression &access) {
  const auto object = object_access(expression.type.type, state.layout());
  if (!object) throw unimplemented(expression);
  const auto record = lower_record_value(state, *access.operand);
  if (access.member->width) return append_load(state, lower_bit_field_lvalue(state, expression, access, record));
  const LValue member{append_offset_address(state, record, access.member->offset), *object, {}};
  return append_load(state, member);
}

// Returns the address of the assigned record, or of the source if reading the record again would be a volatile access.
// Lowers the right operand before the left, as lower_assignment does for a scalar.
tac::Ref lower_record_assignment(FunctionState &state, const AssignmentExpression &assignment) {
  const auto source = lower_record_value(state, *assignment.value);
  const auto destination = lower_lvalue_address(state, *assignment.target);
  const Expression &target = *assignment.target;
  append_aggregate_copy(state, source, destination, target.type, target.site);
  return target.type.qualifiers.is_volatile ? source : destination;
}

// Returns the target's value after an assignment (C23 6.5.16p3).
tac::Ref lower_assignment(FunctionState &state, const Expression &expression, const AssignmentExpression &assignment) {
  if (assignment.op) return lower_compound_assignment(state, expression, assignment);
  else if (is_record(expression.type.type)) return lower_record_assignment(state, assignment);
  const auto value = lower_expression(state, *assignment.value);
  const auto target = lower_lvalue(state, *assignment.target);
  return append_store(state, value, target);
}

// Returns the Ref loaded by a postfix '++' or '--' and the Ref stored by a prefix '++' or '--' (C23 6.5.2.4p2,
// p3, 6.5.3.1p2, p3).
tac::Ref lower_increment(FunctionState &state, const Expression &expression, const IncrementExpression &increment) {
  const tac::Ref one = state.fn.get_con({i64{1}});
  // The constant 1 has no type to convert, so the right operand type is empty.
  const auto update = append_compound_assignment(state, expression, *increment.operand, binary_op(increment.op), one,
                                                 {}, increment.computation_lhs, increment.computation_result);
  const auto op = increment.op;
  const bool is_postfix = op == IncrementOp::PostfixIncrement || op == IncrementOp::PostfixDecrement;
  return is_postfix ? update.loaded : update.stored;
}

// Lowers the left operand of a comma operation before the right (C23 6.5.17p2). Returns the Ref of the right operand's
// value, or of its address for a record.
tac::Ref lower_comma(FunctionState &state, const CommaExpression &comma) {
  lower_any_expression(state, *comma.lhs);
  return lower_any_expression(state, *comma.rhs);
}

// Returns the layout of a record or array to copy. Throws LowerError if it has none or is too large.
ObjectLayout copied_layout(const FunctionState &state, TypeRef type, SourceSite site) {
  const auto layout = object_layout(type, state.layout());
  if (!layout || layout->size > tac::Operation::max_size) throw LowerError{LowerErrorCode::AggregateCopySize, site};
  return *layout;
}

// Copies a volatile object in units of its alignment but at most the size of int, padding included, since a union does
// not record which member is in use. C23 6.7.3p8 lets us choose these accesses.
void append_volatile_copy(FunctionState &state, tac::Ref source, tac::MemFlags source_flags, tac::Ref destination,
                          tac::MemFlags destination_flags, const ObjectLayout &object) {
  const auto unit = static_cast<u8>(std::min<u32>(object.align, state.layout().int_t.size));
  const tac::DataType type = integer_data_type(false, static_cast<u8>(8 * unit));
  const ObjectAccess access{tac::promoted_class(type, state.layout()).value(), {unit, unit}, type};
  for (u64 offset = 0; offset < object.size; offset += unit) {
    const LValue from{append_offset_address(state, source, offset), access, source_flags};
    const LValue to{append_offset_address(state, destination, offset), access, destination_flags};
    append_store(state, append_load(state, from), to);
  }
}
} // namespace

LowerError unimplemented(const Expression &expression) { return {LowerErrorCode::Expression, expression.site}; }

tac::Ref append_offset_address(FunctionState &state, tac::Ref base, u64 offset) {
  const tac::ValueClass pointer = tac::pointer_class(state.layout()).value();
  return state.builder.append_offset_address(pointer, base, static_cast<i64>(offset));
}

std::array<tac::Ins, 2> create_align_up(FunctionState &state, tac::Ref address, u32 alignment) {
  const tac::ValueClass pointer = tac::pointer_class(state.layout()).value();
  const tac::Ref biased = state.fn.new_tmp(pointer), rounded = state.fn.new_tmp(pointer);
  const tac::Ref bias = state.fn.get_con({i64{alignment} - 1}), mask = state.fn.get_con({-i64{alignment}});
  return {tac::Ins{tac::Opcode::Add, pointer, biased, {address, bias}},
          tac::Ins{tac::Opcode::And, pointer, rounded, {biased, mask}}};
}

void append_aggregate_copy(FunctionState &state, tac::Ref source, tac::Ref destination, QualifiedType type,
                           SourceSite site) {
  const ObjectLayout layout = copied_layout(state, type.type, site);
  if (is_volatile_object(type)) append_volatile_copy(state, source, {}, destination, tac::MemFlags::Volatile, layout);
  else state.builder.append_blit(layout, source, destination);
}

tac::Ref lower_expression(FunctionState &state, const Expression &expression) {
  const ApplyDebugLocation location(state, expression.site);
  if (const auto *constant = std::get_if<IntegerConstant>(&expression.node))
    return lower_integer_constant(state, expression, constant->value);
  else if (const auto *enumeration_constant = std::get_if<EnumerationConstant>(&expression.node))
    return lower_integer_constant(state, expression, enumeration_constant->value);
  // Only the size of a variable length array evaluates the operand (C23 6.5.3.4p2, p3).
  else if (const auto *sizeof_alignof = std::get_if<SizeofAlignofExpression>(&expression.node))
    return sizeof_alignof->value ? lower_integer_constant(state, expression, *sizeof_alignof->value)
                                 : lower_variable_sizeof(state, *sizeof_alignof);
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
    return lower_address_of(state, *address_of->operand);
  else if (const auto *call = std::get_if<CallExpression>(&expression.node))
    return lower_call(state, expression, *call);
  else if (const auto *access = std::get_if<MemberAccessExpression>(&expression.node))
    return lower_rvalue_member(state, expression, *access);
  else if (const auto *start = std::get_if<VaStartExpression>(&expression.node)) return lower_va_start(state, *start);
  else if (const auto *fetch = std::get_if<VaArgExpression>(&expression.node))
    return lower_va_arg(state, expression, *fetch);
  else if (const auto *end = std::get_if<VaEndExpression>(&expression.node)) return lower_va_end(state, *end);
  else if (const auto *copy = std::get_if<VaCopyExpression>(&expression.node)) return lower_va_copy(state, *copy);
  // A void expression has no value to load (C23 6.3.2.2p1).
  else if (const auto *indirection = std::get_if<IndirectionExpression>(&expression.node);
           indirection && is_void(expression.type.type)) {
    lower_any_expression(state, *indirection->operand);
    return {};
  }
  // nullptr has the object representation of a null void * (C23 7.21.2p3). That is all bits zero on our targets.
  else if (std::holds_alternative<NullptrConstant>(expression.node))
    return tac::zero_con;
  else throw unimplemented(expression);
}

tac::Ref lower_record_value(FunctionState &state, const Expression &expression) {
  const Expression *value = &ignore_parens(expression);
  const auto *conversion = std::get_if<Conversion>(&value->node);
  if (conversion && conversion->kind == ConversionKind::Implicit) value = &ignore_parens(*conversion->operand);
  if (value->category == ValueCategory::LValue) {
    const tac::Ref address = lower_lvalue_address(state, *value);
    if (!value->type.qualifiers.is_volatile) return address;
    // Read a volatile record once, even if its value is used several times or not at all.
    const ObjectLayout layout = copied_layout(state, value->type.type, value->site);
    const tac::Ref temporary = create_temporary(state, value->type.type);
    append_volatile_copy(state, address, tac::MemFlags::Volatile, temporary, {}, layout);
    return temporary;
  } else if (std::holds_alternative<AssignmentExpression>(value->node) ||
             std::holds_alternative<CommaExpression>(value->node) ||
             std::holds_alternative<ConditionalExpression>(value->node) ||
             std::holds_alternative<CallExpression>(value->node) ||
             std::holds_alternative<VaArgExpression>(value->node))
    return lower_expression(state, *value);
  else if (const auto *access = std::get_if<MemberAccessExpression>(&value->node))
    return append_offset_address(state, lower_record_value(state, *access->operand), access->member->offset);
  else throw unimplemented(*value);
}

tac::Ref symbol_address(FunctionState &state, bts::StringID symbol) {
  return state.fn.get_con({tac::SymbolAddress{symbol}});
}

void lower_record_initializer(FunctionState &state, const Expression &initializer, tac::Ref destination,
                              QualifiedType type) {
  append_aggregate_copy(state, lower_record_value(state, initializer), destination, type, initializer.site);
}

tac::Ref lower_lvalue_conversion(FunctionState &state, const Expression &operand) {
  const Expression &inner = ignore_parens(operand);
  if (inner.category == ValueCategory::RValue) return lower_expression(state, inner);
  return append_load(state, lower_lvalue(state, inner));
}

tac::Ref lower_any_expression(FunctionState &state, const Expression &expression) {
  if (is_record(expression.type.type)) return lower_record_value(state, expression);
  else if (expression.category == ValueCategory::FunctionDesignator) return lower_address_of(state, expression);
  else if (is_array(expression.type.type) && expression.category == ValueCategory::LValue)
    return lower_lvalue_address(state, expression);
  else return lower_lvalue_conversion(state, expression);
}

LValue lower_lvalue(FunctionState &state, const Expression &lvalue) {
  const Expression &inner = ignore_parens(lvalue);
  if (const auto *member = std::get_if<MemberAccessExpression>(&inner.node); member && member->member->width)
    return lower_bit_field_lvalue(state, inner, *member, lower_lvalue_address(state, *member->operand));
  const auto access = object_access(inner.type.type, state.layout());
  if (!access) throw unimplemented(inner);
  return LValue{lower_lvalue_address(state, inner), *access, memory_flags(inner.type.qualifiers)};
}

tac::Ref append_load(FunctionState &state, const LValue &lvalue) {
  if (!lvalue.bit_field_accesses.empty()) return append_bit_field_load(state, lvalue);
  const auto load =
      tac::Operation::memory(tac::Opcode::Load, sub_word_type(lvalue.access).value_or(tac::DataType{}), lvalue.flags);
  return state.builder.append_instruction(load, lvalue.access.cls, {lvalue.address});
}

tac::Ref append_store(FunctionState &state, tac::Ref value, const LValue &target) {
  if (!target.bit_field_accesses.empty()) return append_bit_field_store(state, value, target);
  const tac::DataType type{tac::Encoding::Bits, target.access.load.bits};
  state.builder.append_store(type, value, target.address, target.flags);
  return value;
}

} // namespace pepp::tc::c

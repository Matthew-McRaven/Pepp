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
#include "core/langs/c/parse/expression_call.hpp"
#include <vector>
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_assignment.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// Returns the function type pointed to by an rvalue callee, or null if the callee is not a pointer to function.
const FunctionType *called_function(const Expression &callee) {
  const auto *pointee = pointee_of(callee.type.type);
  const auto *function = pointee ? std::get_if<const FunctionType *>(&pointee->type) : nullptr;
  return function ? *function : nullptr;
}

// Read the comma-separated arguments, stopping at the ')'.
std::expected<std::vector<Expression>, ParseError> read_arguments(ParserTokens &tokens, CompileContext &ctx,
                                                                  ScopedSymbolTable &symbols) {
  std::vector<Expression> arguments;
  if (next_is(tokens, Punct::RParen)) return arguments;
  do {
    const auto argument = read_assignment_expression(tokens, ctx, symbols);
    if (!argument) return std::unexpected(argument.error());
    arguments.push_back(*argument);
  } while (match(tokens, Punct::Comma));
  return arguments;
}

// Checks the argument count against the prototype (C23 6.5.2.2p2). Returns TooFewArguments at the ')' or
// TooManyArguments at the first extra argument. A function without a prototype accepts any count, and a variadic one
// accepts extra arguments.
std::expected<void, ParseError> check_count(const FunctionType &function, std::span<const Expression> arguments,
                                            const Token &close) {
  const auto required = function.parameters.size();
  if (function.prototype == Prototype::None) return {};
  else if (arguments.size() < required) return std::unexpected(ParseError{ParseErrorCode::TooFewArguments, close});
  else if (function.prototype == Prototype::Fixed && arguments.size() > required)
    return std::unexpected(ParseError{ParseErrorCode::TooManyArguments, arguments[required].site});
  else return {};
}

// Returns the argument converted, as simple assignment does, to its parameter type, or by the default argument
// promotions if it has no parameter (C23 6.5.2.2p6). Returns nullopt if the argument has no complete object type
// (C23 6.5.2.2p4) or assignment forbids the conversion.
std::optional<Expression> convert_argument(const Expression &argument, std::optional<TypeRef> parameter,
                                           CompileContext &ctx) {
  const auto decayed = decay(argument, ctx);
  if (!is_complete_object(decayed.type.type)) return std::nullopt;
  else if (parameter) return convert_for_assignment(decayed, {*parameter, {}}, ctx);
  else {
    const auto type = default_argument_promotion(bit_field_promoted_type(decayed, ctx), ctx.builtin_types());
    return convert_implicitly(decayed, type, ctx);
  }
}

// Returns the call with each argument converted, or InvalidArgument at the first argument with no valid conversion.
std::expected<Expression, ParseError> apply_call(const Token &open, const Expression &callee,
                                                 const FunctionType &function,
                                                 std::span<const Expression> arguments, CompileContext &ctx) {
  auto &arena = ctx.long_arena();
  std::vector<const Expression *> converted;
  for (std::size_t index = 0; index < arguments.size(); ++index) {
    const auto parameter =
        index < function.parameters.size() ? std::optional(function.parameters[index]) : std::nullopt;
    const auto converted_argument = convert_argument(arguments[index], parameter, ctx);
    if (!converted_argument) return std::unexpected(ParseError{ParseErrorCode::InvalidArgument, arguments[index].site});
    converted.push_back(arena.make<Expression>(*converted_argument));
  }
  const CallExpression node{arena.make<Expression>(callee),
                            arena.copy_array(std::span<const Expression *const>(converted))};
  return Expression{{function.result, {}}, ValueCategory::RValue, open, node};
}

} // namespace

std::expected<Expression, ParseError> read_call(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                const Expression &callee) {
  const Token &open = tokens.advance();
  const auto function_pointer = convert_to_rvalue(callee, ctx);
  const auto *function = called_function(function_pointer);
  // The callee must be a pointer to a function after decay (C23 6.5.2.2p1, 6.3.2.1p4).
  if (!function) return std::unexpected(ParseError{ParseErrorCode::NotCallable, open});
  // The called function must return void or a complete object type (C23 6.5.2.2p1).
  else if (!is_void(function->result) && !is_complete_object(function->result))
    return std::unexpected(ParseError{ParseErrorCode::IncompleteReturn, open});
  const auto arguments = read_arguments(tokens, ctx, symbols);
  if (!arguments) return std::unexpected(arguments.error());
  else if (const auto closed = read_punct(tokens, Punct::RParen); !closed) return std::unexpected(closed.error());
  else if (const auto checked = check_count(*function, *arguments, *tokens.matched().back()); !checked)
    return std::unexpected(checked.error());
  else return apply_call(open, function_pointer, *function, *arguments, ctx);
}

} // namespace pepp::tc::c

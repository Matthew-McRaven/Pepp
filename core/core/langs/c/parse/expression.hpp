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
#include <optional>
#include <variant>
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/parser_state.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/type_name.hpp"

// The expression parsers, in the order of C23 6.5. Errors for missing syntax point just past the last consumed token,
// so callers must consume a token before a parser whose comment does not state its next token.
namespace pepp::tc::c {

// <primary-expression> ::=
//     <identifier> | <constant> | <string-literal> | '(' <expression> ')' | <generic-selection>
//     | <variadic-builtin> | <builtin-offsetof> (C23 6.5.1)
// Returns the expression.
Expression parse_primary_expression(ParserState &parser);

// <generic-selection> ::=
//     '_Generic' '(' <assignment-expression> ',' <generic-association> (',' <generic-association>)* ')' (C23 6.5.1.1)
// <generic-association> ::= (<type-name> | 'default') ':' <assignment-expression> (C23 6.5.1.1)
// Returns a generic selection, sited at the keyword. The next token must be the keyword.
Expression parse_generic_selection(ParserState &parser);

// <variadic-builtin> ::= '__builtin_va_start' '(' <va-list> [',' <assignment-expression>] ')'
//     | '__builtin_va_arg' '(' <va-list> ',' <type-name> ')'
//     | '__builtin_va_end' '(' <va-list> ')'
//     | '__builtin_va_copy' '(' <va-list> ',' <assignment-expression> ')' (C23 7.16.1)
// <va-list> ::= <assignment-expression>
// Returns an rvalue sited at the keyword. The next token must be a keyword accepted by is_variadic_builtin.
Expression parse_variadic_builtin(ParserState &parser);

// <builtin-offsetof> ::= '__builtin_offsetof' '(' <type-name> ',' <member-designator> ')' (C23 7.21p4)
// Returns the offset as an integer constant of type size_t, sited at the keyword. The next token must be the keyword.
Expression parse_builtin_offsetof(ParserState &parser);

// <postfix-expression> ::= (<primary-expression> | <compound-literal>) <postfix-suffix>* (C23 6.5.2)
// <postfix-suffix> ::= '[' <expression> ']' | '(' [<argument-expression-list>] ')' | ('.' | '->') <identifier>
//                    | '++' | '--'
// Returns the primary expression or compound literal with its suffixes applied from the left.
Expression parse_postfix_expression(ParserState &parser);

// <postfix-suffix>* (C23 6.5.2)
// Returns the operand with each following suffix applied in turn.
Expression parse_postfix_suffixes(ParserState &parser, Expression operand);

// <postfix-expression> ::= <postfix-expression> '[' <expression> ']' (C23 6.5.2.1)
// Returns the element at the index, sited at the '['. The next token must be the '['.
Expression parse_subscript(ParserState &parser, const Expression &operand);

// <postfix-expression> ::= <postfix-expression> '(' [<argument-expression-list>] ')' (C23 6.5.2)
// Returns a call, sited at the '('. The next token must be the '('.
Expression parse_call(ParserState &parser, const Expression &callee);

// Returns the member of the operand, sited at the operator. If that is '->', the operand is a pointer.
Expression apply_member_access(ParserState &parser, const Token &op, const Expression &operand, const Token &name);

// <postfix-expression> ::= <postfix-expression> ('.' | '->') <identifier> (C23 6.5.2.3)
// Returns the access to the named member, sited at the operator, through each anonymous member that contains it. The
// next token must be the '.' or '->'.
Expression parse_member_access(ParserState &parser, const Expression &operand);

// <postfix-expression> ::= <postfix-expression> ('++' | '--') (C23 6.5.2.4)
// Returns an rvalue postfix increment or decrement of the operand's unqualified type, sited at the operator. The next
// token must be the '++' or '--'.
Expression parse_postfix_increment(Tokens &tokens, CompileContext &ctx, const Expression &operand);

// '(' [<storage-class-specifiers>] <type-name> ')' [<braced-initializer> <postfix-suffix>*] (C23 6.5.2.5p1)
// Returns the type name if no '{' follows it, otherwise the postfix expression starting with the compound literal. The
// next token must be the '(' accepted by starts_parenthesized_type_name.
std::variant<TypeName, Expression> parse_type_name_or_compound_literal(ParserState &parser);

// <unary-expression> ::= <postfix-expression> | ('++' | '--') <unary-expression> | <unary-operator> <cast-expression>
//     | 'sizeof' <unary-expression> | ('sizeof' | 'alignof') '(' <type-name> ')' (C23 6.5.3)
// Returns the unary or postfix expression.
Expression parse_unary_expression(ParserState &parser);

// <unary-expression> ::= ('++' | '--') <unary-expression> (C23 6.5.3.1)
// Returns an rvalue prefix increment or decrement of the operand's unqualified type, sited at the operator. The next
// token must be the '++' or '--'.
Expression parse_prefix_increment(ParserState &parser);

// Returns a pointer to the unconverted operand (C23 6.3.2.1p2 to p4). Rejects a 'register' object or its member, and
// any operand other than a function designator, the result of '*' or a non-bit-field lvalue (C23 6.5.3.2p1).
Expression address_of(const Token &op, const Expression &operand, CompileContext &ctx,
                      const ScopedSymbolTable &symbols);

// Return the object or function pointed to by the operand (C23 6.5.3.2p4), sited at the operator. Return nullopt
// unless the operand has pointer type after decay (C23 6.5.3.2p2).
std::optional<Expression> apply_indirection(const Token &op, const Expression &operand, CompileContext &ctx);

// <unary-expression> ::= ('&' | '*') <cast-expression> (C23 6.5.3.2)
// Returns an address-of or indirection expression, sited at the operator. The next token must be the '&' or '*'.
Expression parse_address_expression(ParserState &parser);

bool is_sizeof_alignof(const Token &token, const CompileContext &ctx);

// <unary-expression> ::= 'sizeof' <unary-expression> | ('sizeof' | 'alignof') '(' <type-name> ')' (C23 6.5.3.4)
// Returns an rvalue of type size_t, sited at the keyword. The next token must be the keyword.
Expression parse_sizeof_alignof_expression(ParserState &parser);

// <cast-expression> ::= <unary-expression> | '(' <type-name> ')' <cast-expression> (C23 6.5.4)
// Returns a cast, or only the unary expression if no type name comes first. A '{' after the type name starts a compound
// literal instead (C23 6.5.2.5p1).
Expression parse_cast_expression(ParserState &parser);

// Return the rvalue of a binary operator applied to two operands, sited at the operator token. Decay each operand, then
// convert each to the operand types chosen for the operator. If '==' or '!=' compares a nullptr_t operand with a null
// pointer constant (C23 6.5.9p2), keep each operand's type. Return nullopt if the operator rejects the operands.
std::optional<Expression> apply_binary_operator(expr::BinaryOp op, const Token &token, const Expression &lhs,
                                                const Expression &rhs, CompileContext &ctx);

// <logical-OR-expression> ::= <cast-expression> (<binary-operator> <cast-expression>)* (C23 6.5.5 to 6.5.14)
// <binary-operator> ::= '*' | '/' | '%' | '+' | '-' | '<<' | '>>' | '<' | '>' | '<=' | '>=' | '==' | '!=' | '&' | '^'
//     | '|' | '&&' | '||'
// Returns the expression, grouping operators by precedence.
Expression parse_binary_expression(ParserState &parser);

// <conditional-expression> ::= <logical-OR-expression> ['?' <expression> ':' <conditional-expression>] (C23 6.5.15)
// Returns a conditional operation, or only the logical-OR expression if no '?' follows.
Expression parse_conditional_expression(ParserState &parser);

// <assignment-expression> ::=
//     <conditional-expression> | <unary-expression> <assignment-operator> <assignment-expression> (C23 6.5.16)
// Returns an assignment, or only the conditional expression if no assignment operator follows.
Expression parse_assignment_expression(ParserState &parser);

// <expression> ::= <assignment-expression> (',' <assignment-expression>)* (C23 6.5.17)
// Returns a comma expression, or the lone assignment expression if no ',' follows.
Expression parse_expression(ParserState &parser);

} // namespace pepp::tc::c

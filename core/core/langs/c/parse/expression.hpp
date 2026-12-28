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
#include <variant>
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_state.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"

// The expression parsers, in the order of C23 6.5. Errors for missing syntax point just past the last consumed token,
// so callers must consume a token before a parser whose comment does not state its next token.
namespace pepp::tc::c {

// <primary-expression> ::=
//     <identifier> | <constant> | <string-literal> | '(' <expression> ')' | <generic-selection> (C23 6.5.1)
// Returns the expression.
std::expected<Expression, ParseError> parse_primary_expression(ParserState &parser);

// <generic-selection> ::=
//     '_Generic' '(' <assignment-expression> ',' <generic-association> (',' <generic-association>)* ')' (C23 6.5.1.1)
// <generic-association> ::= (<type-name> | 'default') ':' <assignment-expression> (C23 6.5.1.1)
// Returns a generic selection, sited at the keyword. The next token must be the keyword.
std::expected<Expression, ParseError> parse_generic_selection(ParserState &parser);

// <postfix-expression> ::= (<primary-expression> | <compound-literal>) <postfix-suffix>* (C23 6.5.2)
// <postfix-suffix> ::= '[' <expression> ']' | '(' [<argument-expression-list>] ')' | ('.' | '->') <identifier>
//                    | '++' | '--'
// Returns the primary expression or compound literal with its suffixes applied from the left.
std::expected<Expression, ParseError> parse_postfix_expression(ParserState &parser);

// <postfix-suffix>* (C23 6.5.2)
// Returns the operand with each following suffix applied in turn.
std::expected<Expression, ParseError> parse_postfix_suffixes(ParserState &parser, Expression operand);

// <postfix-expression> ::= <postfix-expression> '(' [<argument-expression-list>] ')' (C23 6.5.2)
// Returns a call, sited at the '('. The next token must be the '('.
std::expected<Expression, ParseError> parse_call(ParserState &parser, const Expression &callee);

// <postfix-expression> ::= <postfix-expression> ('.' | '->') <identifier> (C23 6.5.2.3)
// Returns the access to the named member, sited at the operator, through each anonymous member that contains it. The
// next token must be the '.' or '->'.
std::expected<Expression, ParseError> parse_member_access(Cursor &tokens, CompileContext &ctx,
                                                          const Expression &operand);

// <postfix-expression> ::= <postfix-expression> ('++' | '--') (C23 6.5.2.4)
// Returns an rvalue postfix increment or decrement of the operand's unqualified type, sited at the operator. The next
// token must be the '++' or '--'.
std::expected<Expression, ParseError> parse_postfix_increment(Cursor &tokens, CompileContext &ctx,
                                                              const Expression &operand);

// '(' [<storage-class-specifiers>] <type-name> ')' [<braced-initializer> <postfix-suffix>*] (C23 6.5.2.5p1)
// Returns the type name if no '{' follows it, otherwise the postfix expression starting with the compound literal. The
// next token must be the '(' accepted by starts_parenthesized_type_name.
std::expected<std::variant<QualifiedType, Expression>, ParseError>
parse_type_name_or_compound_literal(ParserState &parser);

// <unary-expression> ::= <postfix-expression> | ('++' | '--') <unary-expression> | <unary-operator> <cast-expression>
//     | 'sizeof' <unary-expression> | ('sizeof' | 'alignof') '(' <type-name> ')' (C23 6.5.3)
// Returns the unary or postfix expression.
std::expected<Expression, ParseError> parse_unary_expression(ParserState &parser);

// <unary-expression> ::= ('++' | '--') <unary-expression> (C23 6.5.3.1)
// Returns an rvalue prefix increment or decrement of the operand's unqualified type, sited at the operator. The next
// token must be the '++' or '--'.
std::expected<Expression, ParseError> parse_prefix_increment(ParserState &parser);

// Return the object or function pointed to by the operand (C23 6.5.3.2p4), sited at the operator. Return InvalidOperand
// at the operator unless the operand has pointer type after decay (C23 6.5.3.2p2).
std::expected<Expression, ParseError> apply_indirection(const Token &op, const Expression &operand,
                                                        CompileContext &ctx);

// <unary-expression> ::= ('&' | '*') <cast-expression> (C23 6.5.3.2)
// Returns an address-of or indirection expression, sited at the operator. The next token must be the '&' or '*'.
std::expected<Expression, ParseError> parse_address_expression(ParserState &parser);

bool is_sizeof_alignof(const Token &token, const CompileContext &ctx);

// <unary-expression> ::= 'sizeof' <unary-expression> | ('sizeof' | 'alignof') '(' <type-name> ')' (C23 6.5.3.4)
// Returns an rvalue of type size_t, sited at the keyword. The next token must be the keyword.
std::expected<Expression, ParseError> parse_sizeof_alignof_expression(ParserState &parser);

// <cast-expression> ::= <unary-expression> | '(' <type-name> ')' <cast-expression> (C23 6.5.4)
// Returns a cast, or only the unary expression if no type name comes first. A '{' after the type name starts a compound
// literal instead (C23 6.5.2.5p1). Return InvalidCast at the '(' if the cast
// rules reject the conversion.
std::expected<Expression, ParseError> parse_cast_expression(ParserState &parser);

// Return the rvalue of a binary operator applied to two operands, sited at the operator token. Decay each operand, then
// convert each to the operand types chosen for the operator. If '==' or '!=' compares a nullptr_t operand with a null
// pointer constant (C23 6.5.9p2), keep each operand's type. Return InvalidOperands at the token if the operator rejects
// the operands.
std::expected<Expression, ParseError> apply_binary_operator(expr::BinaryOp op, const Token &token,
                                                            const Expression &lhs, const Expression &rhs,
                                                            CompileContext &ctx);

// <logical-OR-expression> ::= <cast-expression> (<binary-operator> <cast-expression>)* (C23 6.5.5 to 6.5.14)
// <binary-operator> ::= '*' | '/' | '%' | '+' | '-' | '<<' | '>>' | '<' | '>' | '<=' | '>=' | '==' | '!=' | '&' | '^'
//     | '|' | '&&' | '||'
// Returns the expression, grouping operators by precedence.
std::expected<Expression, ParseError> parse_binary_expression(ParserState &parser);

// <conditional-expression> ::= <logical-OR-expression> ['?' <expression> ':' <conditional-expression>] (C23 6.5.15)
// Returns a conditional operation, or only the logical-OR expression if no '?' follows.
std::expected<Expression, ParseError> parse_conditional_expression(ParserState &parser);

// <assignment-expression> ::=
//     <conditional-expression> | <unary-expression> <assignment-operator> <assignment-expression> (C23 6.5.16)
// Returns an assignment, or only the conditional expression if no assignment operator follows.
std::expected<Expression, ParseError> parse_assignment_expression(ParserState &parser);

// <expression> ::= <assignment-expression> (',' <assignment-expression>)* (C23 6.5.17)
// Returns a comma expression, or the lone assignment expression if no ',' follows.
std::expected<Expression, ParseError> parse_expression(ParserState &parser);

} // namespace pepp::tc::c

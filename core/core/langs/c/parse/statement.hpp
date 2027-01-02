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
#include "core/langs/c/ast/statement.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/attribute_specifier.hpp"
#include "core/langs/c/parse/parser_state.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"

// The statement parsers, in the order of C23 6.8. Errors for missing syntax point just past the last consumed token, so
// callers must consume a token before a parser whose comment does not state its next token.
namespace pepp::tc::c {

// Warn about each attribute that may not precede the label, statement or ';' at the next token.
void report_misplaced_statement_attributes(ParserState &parser, const FunctionScopeInfo &function,
                                           const AttributeSpecifiers &attributes);

// Warn about each pending fallthrough declaration of the innermost switch, and clear the list. Callers must have ruled
// out a case or default label as the next block item (C23 6.7.12.5p1).
void report_pending_fallthroughs(const FunctionScopeInfo &function, CompileContext &ctx);

// <attribute-declaration> ::= <attribute-specifier-sequence> ';' (C23 6.7p1)
// Returns a null statement, and makes a fallthrough declaration pending. Callers must consume the standard or GNU
// attributes first. The next token must be the ';'.
Statement parse_attribute_declaration(ParserState &parser, const FunctionScopeInfo &function,
                                      const AttributeSpecifiers &attributes);

// <statement> ::= [<attribute-specifier-sequence>] (<labeled-statement> | <unlabeled-statement>) (C23 6.8p1)
// Returns the statement. Rejects a declaration.
Statement parse_statement(ParserState &parser, const FunctionScopeInfo &function);

// <secondary-block> ::= <statement> (C23 6.8p1)
// Reads the statement in its own scope (C23 6.8p3) and returns it, stored in the long arena.
const Statement *parse_secondary_block(ParserState &parser, const FunctionScopeInfo &function);

// <expression> (C23 6.5.17)
// Returns the controlling expression as an rvalue. Throws ParseError for a non-scalar type (C23 6.8.4.1p1, 6.8.5p2).
Expression parse_controlling_expression(ParserState &parser);

// Returns true if the next tokens start a <label> (C23 6.8.1p1). Consumes nothing.
bool starts_label(Tokens &tokens, const CompileContext &ctx);

// <labeled-statement> ::= <label> <gnu-attributes> <statement> (C23 6.8.1)
// Returns the label with its statement. The next tokens must start a label.
Statement parse_labeled_statement(ParserState &parser, const FunctionScopeInfo &function);

// <compound-statement> ::= '{' [<block-item-list>] '}' (C23 6.8.2)
// Returns the statements between the braces, reporting and omitting each failed item. Rethrows an error raised at EOF.
// The next token must be the '{', and callers open the block's scope.
CompoundStatement parse_compound_statement(ParserState &parser, const FunctionScopeInfo &function);

// <block-item> ::= <label> <gnu-attributes> (C23 6.8.2)
// Returns the label with the statement after it, or with no statement when an attribute, a declaration or '}' follows.
// In C23, leaves GNU attributes after a case or default label unconsumed. Before C23, a declaration or '}' after a
// label is an error. The next tokens must start a label.
Statement parse_block_item_label(ParserState &parser, const FunctionScopeInfo &function);

// Returns true if the token starts a <declaration>, including a static assertion (C23 6.7p1).
bool starts_declaration(const Token &token, const CompileContext &ctx, const ScopedSymbolTable &symbols);

// <declaration> (C23 6.7)
// Returns a declaration statement, and adds its names to the innermost scope. Callers must consume any leading
// attributes.
Statement parse_declaration_statement(ParserState &parser, const AttributeSpecifiers &attributes);

// <expression-statement> ::= [<expression>] ';' (C23 6.8.3)
// Returns the statement, with no expression for a null statement.
Statement parse_expression_statement(ParserState &parser);

// 'if' '(' <expression> ')' <secondary-block> ['else' <secondary-block>] (C23 6.8.4)
// Returns the statement. The next token must be the 'if'.
Statement parse_if_statement(ParserState &parser, const FunctionScopeInfo &function);

// 'switch' '(' <expression> ')' <secondary-block> (C23 6.8.4)
// Returns the statement. The next token must be the 'switch'.
Statement parse_switch_statement(ParserState &parser, const FunctionScopeInfo &function);

// 'while' '(' <expression> ')' <secondary-block> (C23 6.8.5)
// Returns the statement. The next token must be the 'while'.
Statement parse_while_statement(ParserState &parser, const FunctionScopeInfo &function);

// 'do' <secondary-block> 'while' '(' <expression> ')' ';' (C23 6.8.5)
// Returns the statement. The next token must be the 'do'.
Statement parse_do_statement(ParserState &parser, const FunctionScopeInfo &function);

// 'for' '(' [<expression>] ';' [<expression>] ';' [<expression>] ')' <secondary-block> (C23 6.8.5)
// 'for' '(' <declaration> [<expression>] ';' [<expression>] ')' <secondary-block> (C23 6.8.5)
// Returns the statement. The next token must be the 'for'.
Statement parse_for_statement(ParserState &parser, const FunctionScopeInfo &function);

// 'goto' <identifier> ';' (C23 6.8.6)
// Returns the statement, and records the target label in the function. The next token must be the 'goto'.
Statement parse_goto_statement(Tokens &tokens, const CompileContext &ctx, const ScopedSymbolTable &symbols,
                               const FunctionScopeInfo &function);

// 'continue' ';' (C23 6.8.6)
// Returns the statement. The next token must be the 'continue'.
Statement parse_continue_statement(Tokens &tokens, const FunctionScopeInfo &function);

// 'break' ';' (C23 6.8.6)
// Returns the statement. The next token must be the 'break'.
Statement parse_break_statement(Tokens &tokens, const FunctionScopeInfo &function);

// 'return' [<expression>] ';' (C23 6.8.6)
// Returns the statement. The next token must be the 'return'.
Statement parse_return_statement(ParserState &parser);

} // namespace pepp::tc::c

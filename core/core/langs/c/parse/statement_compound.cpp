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
#include <algorithm>
#include <span>
#include <vector>
#include "core/langs/c/parse/attribute_specifier.hpp"
#include "core/langs/c/parse/declaration.hpp"
#include "core/langs/c/parse/gnu_attribute.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/recovery.hpp"
#include "core/langs/c/parse/specifier_declaration.hpp"
#include "core/langs/c/parse/statement.hpp"

namespace pepp::tc::c {

bool starts_declaration(const Token &token, const CompileContext &ctx, const ScopedSymbolTable &symbols) {
  return keyword_at(token, ctx) == Keyword::StaticAssert || starts_specifier(token, ctx, symbols);
}

namespace {

// Returns the types of the variably modified typedefs declared after the given name, in declaration order.
std::vector<TypeRef> variably_modified_typedefs(const ScopedSymbolTable &symbols,
                                                const VariablyModifiedName *innermost_before) {
  std::vector<TypeRef> types;
  for (const auto *name = symbols.innermost_variably_modified(); name != innermost_before; name = name->previous)
    if (const auto *typedef_name = std::get_if<TypedefName>(symbols.lookup_innermost(name->name)))
      types.push_back(typedef_name->type.type);
  std::ranges::reverse(types);
  return types;
}

} // namespace

Statement parse_declaration_statement(ParserState &parser, const AttributeSpecifiers &attributes) {
  const SourceSite start = parser.tokens.peek();
  const auto *innermost_before = parser.symbols.innermost_variably_modified();
  std::vector<Declaration> declarations;
  const auto *typeof_operand = parse_declaration(parser, declarations, attributes);
  const auto typedef_types = variably_modified_typedefs(parser.symbols, innermost_before);
  auto &arena = parser.ctx.long_arena();
  return Statement{start,
                   DeclarationStatement{arena.copy_array(std::span<const Declaration>(declarations)),
                                        arena.copy_array(std::span<const TypeRef>(typedef_types)), typeof_operand}};
}

namespace {

// Record each definition of a modifiable object with static or thread storage duration (C23 6.7.4p3) for
// report_inline_statics. Callers must pass the block-scope declarations of an 'inline' function with external linkage.
void record_inline_statics(ScopedSymbolTable &symbols, IdentID function, std::span<const Declaration> declarations) {
  for (const auto &declaration : declarations)
    // 'thread_local' needs 'static' or 'extern' at block scope (C23 6.7.1p3), so testing 'static' finds every
    // definition. 'extern' defines nothing.
    if (declaration.storage == StorageClass::Static && !has_const_element_or_member(declaration.type))
      symbols.record_inline_static({function, declaration.name_site});
}

// Warn if no label follows a fallthrough declaration (C23 6.7.12.5p1). Also accept a '}' or an attribute specifier,
// since only the control flow graph shows which item control reaches next.
void check_fallthrough(ParserState &parser, const AttributeSpecifiers &attributes) {
  if (!next_is(parser.tokens, Punct::RBrace) && !starts_attribute_specifier(parser.tokens) &&
      !starts_label(parser.tokens, parser.ctx))
    report_diagnostic(parser.ctx, attributes.site, Severity::Warning,
                      "attribute 'fallthrough' not preceding a case label or default label");
}

// <block-item> ::= [<attribute-specifier-sequence>] (<declaration> | <unlabeled-statement> | <label>) (C23 6.8.2)
// Returns the block item as a statement.
Statement parse_block_item(ParserState &parser, const FunctionScopeInfo &function) {
  auto attributes = parse_attribute_specifier_sequence(parser.tokens, parser.ctx);
  // starts_declaration accepts a typedef name even before ':', so test for a label first.
  if (starts_label(parser.tokens, parser.ctx)) {
    report_misplaced_statement_attributes(parser, function, attributes);
    return parse_block_item_label(parser, function);
  }
  // Attributes start a null statement before a ';', and a declaration elsewhere.
  const auto gnu_attributes = parse_gnu_attributes(parser.tokens, parser.ctx);
  attributes.entity.merge(gnu_attributes.entity);
  if (gnu_attributes.site ? next_is(parser.tokens, Punct::Semi)
                          : !starts_declaration(parser.tokens.peek(), parser.ctx, parser.symbols)) {
    report_misplaced_statement_attributes(parser, function, attributes);
    const bool is_fallthrough = attributes.contains(StandardAttribute::Fallthrough) && function.innermost_switch &&
                                next_is(parser.tokens, Punct::Semi);
    const auto statement = parse_statement(parser, function);
    if (is_fallthrough) check_fallthrough(parser, attributes);
    return statement;
  }
  const auto statement = parse_declaration_statement(parser, attributes);
  if (function.inline_function)
    record_inline_statics(parser.symbols, function.inline_function,
                          std::get<DeclarationStatement>(statement.node).declarations);
  return statement;
}

} // namespace

CompoundStatement parse_compound_statement(ParserState &parser, const FunctionScopeInfo &function) {
  parser.tokens.advance();
  const BracketScope bracket(parser);
  std::vector<Statement> statements;
  while (!parser.tokens.peek().is_eof() && !next_is(parser.tokens, Punct::RBrace)) {
    Cursor::Checkpoint checkpoint(parser.tokens);
    try {
      statements.push_back(parse_block_item(parser, function));
    } catch (const ParseError &error) {
      // At EOF recovery has nothing to skip, so rethrow for the top level to report once.
      if (parser.tokens.peek().is_eof()) throw;
      report_error(parser.ctx, error, parser.tokens.peek());
      // The loop advances, since parse_declaration reads a leading specifier and recovery skips any other token.
      synchronize(parser.tokens, parser.tokens.matched_after(checkpoint.token_index()), parser.ctx, parser.symbols,
                  error.code);
    }
  }
  const SourceSite rbrace_site = parser.tokens.peek();
  expect_punct(parser.tokens, Punct::RBrace);
  return CompoundStatement{parser.ctx.long_arena().copy_array(std::span<const Statement>(statements)), rbrace_site};
}

} // namespace pepp::tc::c

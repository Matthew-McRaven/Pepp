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

#include "core/langs/c/entity_attribute.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/pragma_pack.hpp"
#include "core/langs/c/parse/scope.hpp"

namespace pepp::tc::c {

class CompileContext;

struct ParserState {
  Tokens &tokens;
  CompileContext &ctx;
  ScopedSymbolTable &symbols;
  const AlignPackStack &pack;
  // The type of the enclosing function definition, or null at file scope. The result is void or a complete object type.
  const FunctionType *function_type = nullptr;
  // The name of the enclosing function definition, or falsey at file scope.
  IdentID function_name{};
  // The name of the enclosing 'inline' function with external linkage, else falsey.
  IdentID inline_function{};
  // The array designated by '__func__', or null before its first use. Owned by the long arena.
  const Expression *function_name_array = nullptr;
  // True within a deprecated entity, where deprecated names give no warning (C23 6.7.12.4p6).
  bool in_deprecated_entity = false;
  bool in_parameter_list = false;
  // Counts open '(', '[' and '{' together.
  u32 bracket_depth = 0;
};

// Clang's default, above the minimums of C23 5.2.4.1p1 (e.g., 127 nested blocks).
inline constexpr u32 max_bracket_depth = 256;

// Counts one open bracket. Callers must consume it first. Throws at the last consumed token if the depth would exceed
// max_bracket_depth.
struct BracketScope {
  explicit BracketScope(ParserState &parser) : parser(parser) {
    if (parser.bracket_depth == max_bracket_depth)
      throw ParseError{ParseErrorCode::BracketDepthExceeded, *parser.tokens.matched().back()};
    ++parser.bracket_depth;
  }
  ~BracketScope() { --parser.bracket_depth; }
  BracketScope(const BracketScope &) = delete;
  BracketScope &operator=(const BracketScope &) = delete;

  ParserState &parser;
};

// '(' <item> ')'
// Returns the parsed <item>, counting the parentheses as one bracket level.
template <class Parse> auto parse_parenthesized(ParserState &parser, Parse parse) {
  return parse_parenthesized(parser.tokens, [&] {
    const BracketScope bracket(parser);
    return parse();
  });
}

// Sets in_deprecated_entity for the guard's lifetime if the entity is deprecated.
struct DeprecatedEntityScope {
  DeprecatedEntityScope(ParserState &parser, const EntityAttribute &deprecated)
      : parser(parser), was_in_deprecated_entity(parser.in_deprecated_entity) {
    parser.in_deprecated_entity = was_in_deprecated_entity || deprecated;
  }
  ~DeprecatedEntityScope() { parser.in_deprecated_entity = was_in_deprecated_entity; }
  DeprecatedEntityScope(const DeprecatedEntityScope &) = delete;
  DeprecatedEntityScope &operator=(const DeprecatedEntityScope &) = delete;

  ParserState &parser;
  bool was_in_deprecated_entity;
};

struct ParameterListScope {
  explicit ParameterListScope(ParserState &parser) : parser(parser), was_in_parameter_list(parser.in_parameter_list) {
    parser.in_parameter_list = true;
  }
  ~ParameterListScope() { parser.in_parameter_list = was_in_parameter_list; }
  ParameterListScope(const ParameterListScope &) = delete;
  ParameterListScope &operator=(const ParameterListScope &) = delete;

  ParserState &parser;
  bool was_in_parameter_list;
};

} // namespace pepp::tc::c

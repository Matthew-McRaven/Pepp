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
#include "core/compile/ssa/parser.hpp"
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "core/compile/diagnostic/severity.hpp"
#include "core/compile/ssa/parser_detail.hpp"
#include "core/langs/c/data_layout.hpp"

namespace pepp::tc::ssa {

namespace detail {

Parser::Parser(DiagnosticTable &diag, Module &module, support::SourceFileTable &sources, std::string_view text,
               support::SourceFileID file)
    : _diag(diag), _module(module), _sources(sources), _lexer(support::SeekableData(text), file), _cursor(_lexer) {
  for (const Declaration &declaration : module.declarations) _symbols.insert(declaration.name);
  for (const auto &fn : module.functions) _symbols.insert(fn->name);
}

void Parser::read_module() {
  for (bool first = true; !_cursor.peek().is_eof(); first = false) {
    try {
      if (match_keyword("define")) {
        if (auto fn = function()) {
          _symbols.insert(fn->name);
          _module.functions.push_back(std::move(fn));
        }
      } else if (match_keyword("declare")) declare();
      else if (const auto keyword = match_keyword("target")) {
        if (!first) throw ParserError(NullaryError::Target_Misplaced, keyword->location);
        target();
      } else throw ParserError(UnaryError::Token_Invalid, token_repr(_cursor.peek()), _cursor.peek().location);
    } catch (const ParserError &e) {
      _diag.add_message(e.loc, e.what(), Severity::Fatal);
      synchronize();
    }
    _cursor.release();
  }
}

void Parser::target() {
  const Token name = expect(TokenCategory::Ident, NullaryError::Name_Expected);
  const auto layout = c::find_data_layout(name.text);
  if (!layout) throw ParserError(UnaryError::Target_Unknown, name.text, name.location);
  _module.layout = *layout;
}

void Parser::declare() {
  const bts::StringID name = new_symbol();
  std::vector<AbiParam> params;
  const bool variadic = param_list([&] { params.push_back({data_type().first}); });
  const AbiParam result = signature_result();
  _module.declarations.push_back({name, {_module.arena.copy_array<AbiParam>(params), result, variadic}});
  _symbols.insert(name);
}

bts::StringID Parser::new_symbol() {
  const Token token = expect(Category::SymbolRefId, NullaryError::Symbol_Expected);
  const std::string symbol = token.string_value();
  const bts::StringID ret = _module.names.intern(symbol);
  if (_symbols.contains(ret)) throw ParserError(UnaryError::Symbol_Redefined, symbol, token.location);
  return ret;
}

AbiParam Parser::signature_result() {
  AbiParam ret;
  if (match_punct(Punct::Arrow)) ret = {data_type().first};
  return ret;
}

std::pair<DataType, ValueClass> Parser::data_type() {
  const Token &next = _cursor.peek();
  const auto type = parse_data_type(next.text);
  const auto cls = type ? promoted_class(*type) : std::nullopt;
  if (next.category != TokenCategory::Ident || !cls) throw missing(NullaryError::Type_Expected);
  _cursor.advance();
  return {*type, *cls};
}

ValueClass Parser::value_class_name() {
  const Token &next = _cursor.peek();
  const auto type = parse_data_type(next.text);
  const auto cls = type ? value_class(*type) : std::nullopt;
  // s16 and u16 also have a class, but only an i or f type spells one.
  if (next.category != TokenCategory::Ident || !cls || to_string(*cls) != next.text)
    throw missing(NullaryError::Class_Expected);
  _cursor.advance();
  return *cls;
}

std::optional<Token> Parser::match_punct(Punct p) {
  if (_cursor.peek().is_punct(p)) return _cursor.advance();
  return std::nullopt;
}

std::optional<Token> Parser::match_keyword(std::string_view keyword) {
  const Token &next = _cursor.peek();
  if (is_keyword(next, keyword)) return _cursor.advance();
  return std::nullopt;
}

void Parser::expect_punct(Punct p) {
  if (!match_punct(p)) throw ParserError(UnaryError::Token_Expected, to_string(p), _cursor.peek().location);
}

Token Parser::expect(TokenCategory category, NullaryError error) {
  if (_cursor.peek().category != category) throw missing(error);
  return _cursor.advance();
}

ParserError Parser::missing(NullaryError error) { return ParserError(error, _cursor.peek().location); }

void Parser::synchronize() {
  while (!_cursor.peek().is_eof() && !starts_function(_cursor.peek())) _cursor.advance();
}

} // namespace detail

void parse(DiagnosticTable &diag, Module &module, support::SourceFileTable &sources, std::string_view text,
           support::SourceFileID file) {
  detail::Parser(diag, module, sources, text, file).read_module();
}

} // namespace pepp::tc::ssa

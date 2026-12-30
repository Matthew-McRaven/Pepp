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
#include "core/langs/tac/parser.hpp"
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "core/compile/diagnostic/severity.hpp"
#include "core/compile/ir_tac/tac_form.hpp"
#include "core/compile/ir_tac/verifier.hpp"
#include "core/compile/target/data_layout.hpp"
#include "core/langs/tac/parser_detail.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::tac {

namespace detail {

namespace {
constexpr AttributeInfo attributes[] = {
    {"align", AttributeKey::Align},
    {"byval", AttributeKey::Byval},
    {"loc", AttributeKey::Loc},
    {.name = "noinline", .key = AttributeKey::NoInline, .takes_value = false},
    {"section", AttributeKey::Section},
    {"section_flags", AttributeKey::SectionFlags},
    {"size", AttributeKey::Size},
    {"stack", AttributeKey::Stack},
    {.name = "thread_local", .key = AttributeKey::ThreadLocal, .takes_value = false},
    {.name = "volatile", .key = AttributeKey::Volatile, .takes_value = false},
};
} // namespace

std::optional<AttributeInfo> find_attribute(std::string_view name) noexcept {
  for (const AttributeInfo &attribute : attributes)
    if (attribute.name == name) return attribute;
  return std::nullopt;
}

Parser::Parser(DiagnosticTable &diag, Module &module, support::SourceFileTable &sources, std::string_view text,
               support::SourceFileID file)
    : _diag(diag), _module(module), _sources(sources), _lexer(support::SeekableData(text), file), _cursor(_lexer) {
  for (const Declaration &declaration : module.declarations) _symbols.insert(declaration.name);
  for (const auto &fn : module.functions) _symbols.insert(fn->name);
  for (const DataDefinition &data : module.data) _symbols.insert(data.name);
  for (u32 i = 1; i < module.types.size(); ++i) _types.emplace(module.types[i].name, TypeID{i});
}

void Parser::parse_module() {
  for (bool first = true, form_may_follow = true; !_cursor.peek().is_eof(); first = false) {
    try {
      const bool form_allowed = std::exchange(form_may_follow, false);
      if (match_keyword(Keyword::Define)) {
        if (auto fn = parse_function()) {
          _symbols.insert(fn->name);
          _module.functions.push_back(std::move(fn));
        }
      } else if (match_keyword(Keyword::Declare)) parse_declare();
      else if (_cursor.peek().is_category(Category::SymbolRefId)) parse_data_def();
      else if (_cursor.peek().is_category(Category::TypeAlias)) parse_type_def();
      else if (const auto keyword = match_keyword(Keyword::Target)) {
        if (!first) throw ParserError(NullaryError::Target_Misplaced, keyword->location);
        form_may_follow = true;
        parse_target();
      } else if (const auto form_keyword = match_keyword(Keyword::Form)) {
        if (!form_allowed) throw ParserError(NullaryError::Form_Misplaced, form_keyword->location);
        parse_form();
      } else throw ParserError(UnaryError::Token_Invalid, _cursor.peek().location, token_repr(_cursor.peek()));
    } catch (const ParserError &e) {
      _diag.add_message(e.location, e.what(), Severity::Error);
      synchronize();
    }
    _cursor.release();
  }
}

void Parser::parse_target() {
  const Token name = expect_bare_id();
  const auto layout = find_data_layout(name.text);
  if (!layout) throw ParserError(UnaryError::Target_Unknown, name.location, name.text);
  _module.subtarget.layout = *layout;
}

void Parser::parse_form() {
  const Token name = expect_bare_id();
  const auto tac_form = find_tac_form(name.text);
  // Only an omitted form line selects non-SSA IL.
  if (!tac_form || *tac_form == TACForm::NonSSA) throw ParserError(UnaryError::Form_Unknown, name.location, name.text);
  _module.form = *tac_form;
}

void Parser::parse_declare() {
  const bts::StringID name = parse_new_symbol();
  std::vector<AbiParam> params;
  const bool variadic = parse_param_list([&] { params.push_back(parse_abi_param()); });
  const AbiParam result = parse_signature_result();
  _module.declarations.push_back({name, {_module.arena.copy_array<AbiParam>(params), result, variadic}});
  _symbols.insert(name);
}

void Parser::parse_type_def() {
  const Token name = _cursor.advance();
  AggregateType type;
  type.name = _module.names.intern(name.text);
  if (find_type(type.name)) throw ParserError(UnaryError::Type_Redefined, name.location, name.text);
  expect_punct(Punct::Eq);
  std::vector<Field> fields;
  expect_punct(Punct::LBrace);
  parse_comma_list([&] { fields.push_back(parse_field()); });
  expect_punct(Punct::RBrace);
  if (_cursor.peek().is_punct(Punct::LBrace)) {
    parse_dictionary_attribute([&](AttributeKey key) {
      if (key != AttributeKey::Align) return false;
      type.declared_alignment = parse_alignment();
      return true;
    });
  }
  type.fields = _module.arena.copy_array<Field>(fields);
  const auto layout = object_layout(type, _module.types, _module.subtarget.layout);
  if (!layout) throw ParserError(NullaryError::Type_TooLarge, name.location);
  type.layout = *layout;
  _types.emplace(type.name, TypeID{static_cast<u32>(_module.types.size())});
  _module.types.push_back(type);
}

Field Parser::parse_field() {
  if (!match_punct(Punct::LBrack)) return {parse_element_type()};
  const Token length = parse_array_length();
  if (length.value > std::numeric_limits<u32>::max())
    throw ParserError(UnaryError::Literal_OutOfRange, length.location, length.text);
  const Field ret{parse_element_type(), static_cast<u32>(length.value)};
  expect_punct(Punct::RBrack);
  return ret;
}

std::variant<DataType, TypeID> Parser::parse_element_type() {
  if (_cursor.peek().is_category(Category::TypeAlias)) return parse_type_alias();
  const auto location = _cursor.peek().location;
  const DataType ret = parse_data_type().first;
  // A sign does not affect a layout.
  if (ret.encoding != Encoding::Bits && ret.encoding != Encoding::Float)
    throw ParserError(NullaryError::FieldType_Expected, location);
  return ret;
}

TypeID Parser::parse_type_alias() {
  const Token name = expect(Category::TypeAlias, NullaryError::Aggregate_Expected);
  const TypeID ret = find_type(_module.names.find(name.text));
  if (!ret) throw ParserError(UnaryError::Type_Unknown, name.location, name.text);
  return ret;
}

Token Parser::parse_array_length() {
  const Token &next = _cursor.peek();
  if (next.category != TokenCategory::IntegerConstant || next.text.starts_with('-'))
    throw missing(NullaryError::Length_Expected);
  const Token ret = _cursor.advance();
  expect_keyword(Keyword::X);
  return ret;
}

TypeID Parser::find_type(bts::StringID name) const {
  const auto found = _types.find(name);
  return found == _types.end() ? TypeID{} : found->second;
}

void Parser::parse_data_def() {
  DataDefinition data;
  data.name = parse_new_symbol();
  expect_punct(Punct::Eq);
  data.linkage = parse_linkage();
  data.constant = match_keyword(Keyword::Constant) != nullptr;
  if (!data.constant && !match_keyword(Keyword::Global)) throw missing(NullaryError::Global_Expected);
  std::vector<DataItem> items;
  std::vector<support::SourceLocation> locations;
  expect_punct(Punct::LAngleBrace);
  parse_comma_list([&] {
    locations.push_back(_cursor.peek().location);
    items.push_back(parse_data_item());
  });
  expect_punct(Punct::RAngleBrace);
  if (_cursor.peek().is_punct(Punct::LBrace)) {
    const auto location = _cursor.peek().location;
    parse_dictionary_attribute([&](AttributeKey key) {
      if (key == AttributeKey::Align) data.alignment = parse_alignment();
      else if (key == AttributeKey::ThreadLocal) data.duration = StorageDuration::Thread;
      else return parse_section_attribute(key, data.section);
      return true;
    });
    check_section(data.section, location);
  }
  data.items = _module.arena.copy_array<DataItem>(items);
  const auto errors = verify(data, _module);
  for (const VerifierError &error : errors)
    _diag.add_message(locations[std::get<DataItemSite>(error.subject).index], to_string(error.code, error.argument),
                      Severity::Error);
  if (!errors.empty()) return;
  _module.data.push_back(data);
  _symbols.insert(data.name);
}

DataItem Parser::parse_data_item() {
  if (!match_punct(Punct::LBrack)) {
    const auto [type, cls] = parse_data_type();
    return DataValue{type, parse_constant(type, cls)};
  }
  const Token length = parse_array_length();
  // i8 is a data type, not a keyword.
  const Token &element = _cursor.peek();
  if (element.category != TokenCategory::Identifier || element.text != "i8")
    throw ParserError(UnaryError::Token_Expected, element.location, "i8");
  _cursor.advance();
  expect_punct(Punct::RBrack);
  if (match_keyword(Keyword::Zeroinitializer)) return DataZeros{length.value};
  expect_keyword(Keyword::C);
  const std::string bytes = expect(TokenCategory::StringLiteral, NullaryError::String_Expected).string_value();
  if (bytes.size() != length.value) throw ParserError(UnaryError::Length_Mismatch, length.location, length.text);
  return DataString{_module.names.intern(bytes)};
}

Con Parser::parse_constant(DataType type, ValueClass cls) {
  if (!at_operand() || at_value()) throw missing(NullaryError::Constant_Expected);
  const Operand operand = parse_operand();
  const Token &tok = operand.token;
  if (tok.category == TokenCategory::IntegerConstant && is_integer(cls) &&
      !bits::fits_signed_or_unsigned(tok.value, tok.text.starts_with('-'), type.bits))
    throw ParserError(UnaryError::Literal_OutOfRange, tok.location, tok.text);
  return operand_con(operand, cls);
}

bool Parser::parse_section_attribute(AttributeKey key, Section &section) {
  if (key != AttributeKey::Section && key != AttributeKey::SectionFlags) return false;
  const Token value = expect(TokenCategory::StringLiteral, NullaryError::String_Expected);
  auto &field = key == AttributeKey::Section ? section.name : section.flags;
  field = _module.names.intern(value.string_value());
  return true;
}

void Parser::check_section(const Section &section, const support::SourceLocation &location) const {
  if (!is_valid(section, _module.names))
    throw ParserError(VerifierErrorCode::Section_Invalid, location, _module.names.text(section.flags));
}

bts::StringID Parser::parse_new_symbol() {
  const Token token = expect(Category::SymbolRefId, NullaryError::Symbol_Expected);
  const std::string symbol = token.string_value();
  const bts::StringID ret = _module.names.intern(symbol);
  if (_symbols.contains(ret)) throw ParserError(VerifierErrorCode::Symbol_Redefined, token.location, symbol);
  return ret;
}

AbiParam Parser::parse_signature_result() {
  AbiParam ret;
  if (match_punct(Punct::Arrow)) ret = parse_result_type();
  return ret;
}

AbiParam Parser::parse_abi_param() {
  const auto location = _cursor.peek().location;
  AbiParam ret{parse_data_type().first};
  if (!_cursor.peek().is_punct(Punct::LBrace)) return ret;
  parse_dictionary_attribute([&](AttributeKey key) {
    if (key != AttributeKey::Byval) return false;
    ret.purpose = ArgumentPurpose::StructArgument;
    ret.aggregate = parse_type_alias();
    return true;
  });
  if (ret.type != pointer_type(_module.subtarget.layout))
    throw ParserError(VerifierErrorCode::Aggregate_Mismatch, location, to_string(ret.type));
  return ret;
}

AbiParam Parser::parse_result_type() {
  if (!_cursor.peek().is_category(Category::TypeAlias)) return {parse_data_type().first};
  const TypeID aggregate = parse_type_alias();
  return {pointer_type(_module.subtarget.layout), ArgumentPurpose::Normal, aggregate};
}

std::pair<DataType, ValueClass> Parser::parse_data_type() {
  const Token &next = _cursor.peek();
  const auto type = find_data_type(next.text);
  if (next.category != TokenCategory::Identifier || !type) throw missing(NullaryError::Type_Expected);
  _cursor.advance();
  return {*type, promoted_class(*type, _module.subtarget.layout).value()};
}

ValueClass Parser::parse_value_class() {
  const Token &next = _cursor.peek();
  const auto cls = find_value_class(next.text);
  if (next.category != TokenCategory::Identifier || !cls) throw missing(NullaryError::Class_Expected);
  _cursor.advance();
  return *cls;
}

const Token *Parser::match_punct(Punct p) { return lex::match_punct(_cursor, p); }

const Token *Parser::match_keyword(Keyword keyword) {
  return _cursor.peek().is_keyword(keyword) ? &_cursor.advance() : nullptr;
}

void Parser::expect_punct(Punct p) {
  if (!match_punct(p)) throw ParserError(UnaryError::Token_Expected, _cursor.peek().location, to_string(p));
}

Token Parser::expect(TokenCategory category, NullaryError error) {
  if (_cursor.peek().category != category) throw missing(error);
  return _cursor.advance();
}

void Parser::expect_keyword(Keyword keyword) {
  if (!match_keyword(keyword))
    throw ParserError(UnaryError::Token_Expected, _cursor.peek().location, to_string(keyword));
}

Token Parser::expect_bare_id() {
  if (!is_bare_id(_cursor.peek())) throw missing(NullaryError::Name_Expected);
  return _cursor.advance();
}

ParserError Parser::missing(NullaryError error) { return ParserError(error, _cursor.peek().location); }

void Parser::synchronize() {
  while (!_cursor.peek().is_eof() && !starts_function(_cursor.peek()) && !at_definition()) _cursor.advance();
}

bool Parser::at_definition() {
  const Token &next = _cursor.peek();
  if (!next.is_category(Category::SymbolRefId) && !next.is_category(Category::TypeAlias)) return false;
  Cursor::Checkpoint checkpoint(_cursor);
  _cursor.advance();
  const bool ret = _cursor.peek().is_punct(Punct::Eq);
  checkpoint.rollback();
  return ret;
}

} // namespace detail

void parse(DiagnosticTable &diag, Module &module, support::SourceFileTable &sources, std::string_view text,
           support::SourceFileID file) {
  detail::Parser(diag, module, sources, text, file).parse_module();
}

} // namespace pepp::tc::tac

/*
 * Copyright (c) 2026. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "core/langs/ldscript/parser.hpp"
#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/diagnostic/severity.hpp"
#include "core/compile/lex/token_buffer.hpp"
#include "core/langs/expr/parser.hpp"
#include "core/langs/ldscript/expression.hpp"
#include "core/langs/ldscript/lexer.hpp"
#include "core/langs/ldscript/parser_error.hpp"

namespace {
using namespace pepp::tc::ldscript;
namespace expr = pepp::tc::expr;
using pepp::tc::lex::Punct;
using pepp::tc::lex::TokenCategory;
using pepp::tc::support::LocationInterval;

// Returns true if text is PROVIDE, PROVIDE_HIDDEN, or HIDDEN.
bool is_provide(std::string_view text) { return assignment_kind(text).has_value(); }
bool is_keep(std::string_view text) { return text == "KEEP"; }

// Lexer that discards comments, since the IR cannot hold them yet.
// TODO: Keep comments in the IR so that formatted output does not drop them.
class Uncommented : public Lexer {
public:
  using Lexer::Lexer;
  Token *next_token() {
    Token *ret = Lexer::next_token();
    while (ret->category == TokenCategory::Comment) ret = Lexer::next_token();
    return ret;
  }
  // Move the cursor past comments without lexing the token after them, so that an expression may start there.
  void skip_comments() {
    auto start = cursor();
    while (Lexer::next_token()->category == TokenCategory::Comment) start = cursor();
    resume_at(start);
  }
  // Returns nullptr without consuming anything if the next token is not an assignment operator.
  Token *lex_assignment_operator() {
    const auto start = cursor();
    auto *tok = next_token();
    if (tok->is_assignment()) return tok;
    resume_at(start);
    return nullptr;
  }
};

using Cursor = pepp::tc::lex::TokenBuffer<Token, Uncommented>;

/*
 * Recursive descent parser for the subset of GNU ld's script language that we accept:
 *
 *   <script>                     ::= (<command> | ;)*
 *   <command>                    ::= <entry> | <input-files> | <output-format> | <output-arch> | <sections>
 *                                  | <provide> | <assignment>
 *   <entry>                      ::= ENTRY ( <name> )
 *   <input-files>                ::= (INPUT | GROUP) <name-list>
 *   <output-format>              ::= OUTPUT_FORMAT ( <name> [, <name> , <name>] )
 *   <output-arch>                ::= OUTPUT_ARCH ( <name> )
 *   <sections>                   ::= SECTIONS { (<provide> | <assignment> | <output-section-description> | ;)* }
 *   <output-section-description> ::= <name> [<expression>] :
 *                                    { (<provide> | <keep> | <assignment> | <input-section-description> | ;)* }
 *   <input-section-description>  ::= <file-pattern> <name-list>
 *   <keep>                       ::= KEEP ( <input-section-description> )
 *   <assignment>                 ::= <name> (= | += | -= | *= | /= | <<= | >>= | &= | |=) <expression> ;
 *   <provide>                    ::= (PROVIDE | PROVIDE_HIDDEN | HIDDEN) ( <name> = <expression> )
 *   <file-pattern>               ::= <name> [: [<name>]] | : <name>
 *   <name-list>                  ::= ( (<name> [,])* )
 *
 * A <name> is an unquoted name or a quoted string, and an <expression> is parsed by the expr sub-parser. Comments are
 * discarded by the lexer.
 *
 * A rule that starts with a keyword is required to return a valid IR node or otherwise throw a parsing error. Other
 * rules return nullopt without consuming input if the input does not start with their construct.
 */
class Parser {
public:
  Parser(pepp::tc::DiagnosticTable &diag, pepp::tc::support::SeekableData text);

  // (<command> | ;)*
  Script parse_script();

private:
  // Adapt a rule to return a Script::Command, so that rules for different commands can share a table.
  template <auto rule> Script::Command as_command(const Token &keyword);

  // <entry> | <input-files> | <output-format> | <output-arch> | <sections> | <provide> | <assignment>
  std::optional<Script::Command> parse_command();

  // ENTRY ( <symbol> )
  Entry parse_entry(const Token &keyword);
  // INPUT|GROUP <name-list>
  InputFiles parse_input_files(const Token &keyword);
  // OUTPUT_FORMAT ( <format> [, <big> , <little>] )
  OutputFormat parse_output_format(const Token &keyword);
  OutputFormat::Format parse_format();
  // OUTPUT_ARCH ( <architecture> )
  OutputArch parse_output_arch(const Token &keyword);
  // SECTIONS { (<provide> | <assignment> | <output-section-description> | ;)* }
  Sections parse_sections(const Token &keyword);
  // KEEP ( <input-section-description> )
  InputSectionDescription parse_keep(const Token &keyword);
  // PROVIDE|PROVIDE_HIDDEN|HIDDEN ( <symbol> = <expression> )
  // GNU ld allows a ; after the close paren for PROVIDE. Since the main parser loop skips stray ; tokens, we do not
  // need to consume it here.
  Assignment parse_provide(const Token &keyword);

  // <symbol> <op> <expression> ;
  std::optional<Assignment> parse_assignment();

  // <name> [<expression>] : { (<provide> | <keep> | <assignment> | <input-section-description> | ;)* }
  std::optional<OutputSectionDescription> parse_output_section_description();

  // <file-pattern> <name-list>
  std::optional<InputSectionDescription> parse_input_section_description();

  // <name> [: [<name>]] | : <name>
  // Parse a file pattern, returning it with its first token. Returns nullopt if the following tokens are not a <name>.
  std::optional<std::pair<Token, FilePattern>> parse_file_pattern();

  // { (<item> | ;)* }, where item returns false if the next token does not start an item.
  template <typename Item> void parse_braced(Item &&item);

  // ( (<name> [,])* )
  std::vector<std::string> parse_name_list();

  // ( <name> )
  Token parse_parenthesized_name();

  // Parse an expression with the expr sub-parser. Returns nullopt if no expression starts at the cursor.
  std::optional<expr::Tree> parse_expression();

  // Parse a name, either quoted or not. Returns nullopt if the next token is not a name.
  std::optional<Token> parse_name();

  // Match an unquoted identifier whose text satisfies matches. Returns nullopt otherwise.
  template <typename Predicate> std::optional<Token> match_keyword(Predicate &&matches);

  // Interval spanning from first to the last matched token or expression.
  LocationInterval matched_since(const Token &first) const;
  void expect_punct(Punct p);
  ParserError missing(NullaryError error);
  ParserError invalid();

  // Skip to the end of the command that failed, so that parsing resumes at the next command. A command ends at a ; or
  // at the } that closes it.
  void synchronize(Cursor::TokenIndex start);

  pepp::tc::DiagnosticTable &_diag;
  Uncommented _lexer;
  Cursor _cursor;
  const expr::Options _options = expression_options();
};

template <auto rule> pepp::tc::ldscript::Script::Command Parser::as_command(const Token &keyword) {
  return (this->*rule)(keyword);
}

template <typename Item> void Parser::parse_braced(Item &&item) {
  expect_punct(Punct::LBrace);
  while (!_cursor.peek().is_punct(Punct::RBrace) && _cursor.peek().category != TokenCategory::Eof)
    if (!match_punct(_cursor, Punct::Semi) && !item()) throw invalid();
  expect_punct(Punct::RBrace);
}

template <typename Predicate> std::optional<Token> Parser::match_keyword(Predicate &&matches) {
  const Token &identifier = _cursor.peek();
  if (identifier.category != TokenCategory::Identifier || !matches(identifier.text)) return std::nullopt;
  return _cursor.advance();
}

} // namespace

Parser::Parser(pepp::tc::DiagnosticTable &diag, pepp::tc::support::SeekableData text)
    : _diag(diag), _lexer(std::move(text)), _cursor(_lexer) {}

Script Parser::parse_script() {
  Script ret;
  while (_cursor.peek().category != TokenCategory::Eof) {
    // Keep tokens in buffer until the entire command succeeds or synchronize() finishes.
    Cursor::Checkpoint cmd_cp(_cursor);
    try {
      if (match_punct(_cursor, Punct::Semi)) continue;
      else if (auto command = parse_command()) ret.commands.emplace_back(std::move(*command));
      else throw invalid();
    } catch (const ParserError &e) {
      _diag.add_message(e.location, e.what(), pepp::tc::Severity::Fatal);
      synchronize(cmd_cp.token_index());
    }
  }
  return ret;
}

std::optional<pepp::tc::ldscript::Script::Command> Parser::parse_command() {
  using Rule = Script::Command (Parser::*)(const Token &);
  // Rather than an if-else chain, dispatch directly to the handler for each keyword.
  static constexpr auto rules = std::to_array<std::pair<std::string_view, Rule>>({
      {"ENTRY", &Parser::as_command<&Parser::parse_entry>},
      {"INPUT", &Parser::as_command<&Parser::parse_input_files>},
      {"GROUP", &Parser::as_command<&Parser::parse_input_files>},
      {"OUTPUT_FORMAT", &Parser::as_command<&Parser::parse_output_format>},
      {"OUTPUT_ARCH", &Parser::as_command<&Parser::parse_output_arch>},
      {"SECTIONS", &Parser::as_command<&Parser::parse_sections>},
      {"PROVIDE", &Parser::as_command<&Parser::parse_provide>},
      {"PROVIDE_HIDDEN", &Parser::as_command<&Parser::parse_provide>},
      {"HIDDEN", &Parser::as_command<&Parser::parse_provide>},
  });
  const Token &keyword = _cursor.peek();
  if (keyword.category == TokenCategory::Identifier) {
    if (const auto rule = std::ranges::find(rules, keyword.text, &std::pair<std::string_view, Rule>::first);
        rule != rules.end()) {
      const Token command_keyword = _cursor.advance();
      return (this->*rule->second)(command_keyword);
    }
  }
  if (auto assigned = parse_assignment()) return std::move(*assigned);
  return std::nullopt;
}

pepp::tc::ldscript::Entry Parser::parse_entry(const Token &keyword) {
  return Entry{std::string(parse_parenthesized_name().text), matched_since(keyword)};
}

pepp::tc::ldscript::InputFiles Parser::parse_input_files(const Token &keyword) {
  const auto kind = keyword.text == "GROUP" ? InputFiles::Kind::Group : InputFiles::Kind::Input;
  return InputFiles{kind, parse_name_list(), matched_since(keyword)};
}

pepp::tc::ldscript::OutputFormat Parser::parse_output_format(const Token &keyword) {
  expect_punct(Punct::LParen);
  OutputFormat ret{parse_format()};
  if (match_punct(_cursor, Punct::Comma)) {
    ret.big = parse_format();
    expect_punct(Punct::Comma);
    ret.little = parse_format();
  }
  expect_punct(Punct::RParen);
  ret.source_interval = matched_since(keyword);
  return ret;
}

pepp::tc::ldscript::OutputFormat::Format Parser::parse_format() {
  const auto token = parse_name();
  if (!token) throw missing(NullaryError::Name_Expected);
  else if (const auto ret = pepp::tc::ldscript::output_format(token->text)) return *ret;
  throw ParserError(UnaryError::Format_Unknown, token->location, token->text);
}

pepp::tc::ldscript::OutputArch Parser::parse_output_arch(const Token &keyword) {
  const Token token = parse_parenthesized_name();
  const auto machine = architecture(token.text);
  if (!machine) throw ParserError(UnaryError::Architecture_Unknown, token.location, token.text);
  return OutputArch{*machine, matched_since(keyword)};
}

pepp::tc::ldscript::Sections Parser::parse_sections(const Token &keyword) {
  Sections ret;
  auto f = [&] {
    if (const auto provide_keyword = match_keyword(is_provide))
      ret.commands.emplace_back(parse_provide(*provide_keyword));
    else if (auto assigned = parse_assignment()) ret.commands.emplace_back(std::move(*assigned));
    else if (auto section = parse_output_section_description()) ret.commands.emplace_back(std::move(*section));
    else return false;
    return true;
  };
  parse_braced(f);
  ret.source_interval = matched_since(keyword);
  return ret;
}

std::optional<pepp::tc::ldscript::Assignment> Parser::parse_assignment() {
  Cursor::Checkpoint cp(_cursor);
  const auto symbol = parse_name();
  if (!symbol) return std::nullopt;
  if (!_cursor.lookahead().empty())
    throw std::logic_error("Assignment parsing requires empty lookahead after the symbol");
  auto *op = _lexer.lex_assignment_operator();
  if (!op) return cp.rollback(), std::nullopt;
  _cursor.push(op);
  _cursor.advance();
  auto value = parse_expression();
  if (!value) throw missing(NullaryError::Expression_Expected);
  expect_punct(Punct::Semi);
  const auto compound =
      op->punct() == Punct::Eq ? std::nullopt : expr::binary_op(op->text.substr(0, op->text.size() - 1));
  return Assignment{Assignment::Kind::Plain, std::string(symbol->text), compound, std::move(*value),
                    matched_since(*symbol)};
}

pepp::tc::ldscript::Assignment Parser::parse_provide(const Token &keyword) {
  expect_punct(Punct::LParen);
  const auto symbol = parse_name();
  if (!symbol) throw missing(NullaryError::Name_Expected);
  expect_punct(Punct::Eq);
  auto value = parse_expression();
  if (!value) throw missing(NullaryError::Expression_Expected);
  expect_punct(Punct::RParen);
  const auto kind = *assignment_kind(keyword.text);
  return Assignment{kind, std::string(symbol->text), std::nullopt, std::move(*value), matched_since(keyword)};
}

std::optional<pepp::tc::ldscript::OutputSectionDescription> Parser::parse_output_section_description() {
  const auto section_name = parse_name();
  if (!section_name) return std::nullopt;
  OutputSectionDescription ret{.name = std::string(section_name->text), .address = parse_expression()};
  expect_punct(Punct::Colon);
  auto f = [&] {
    if (const auto provide_keyword = match_keyword(is_provide))
      ret.commands.emplace_back(parse_provide(*provide_keyword));
    else if (const auto keep_keyword = match_keyword(is_keep)) ret.commands.emplace_back(parse_keep(*keep_keyword));
    else if (auto assigned = parse_assignment()) ret.commands.emplace_back(std::move(*assigned));
    else if (auto input = parse_input_section_description()) ret.commands.emplace_back(std::move(*input));
    else return false;
    return true;
  };
  parse_braced(f);
  ret.source_interval = matched_since(*section_name);
  return ret;
}

pepp::tc::ldscript::InputSectionDescription Parser::parse_keep(const Token &keyword) {
  expect_punct(Punct::LParen);
  auto file = parse_file_pattern();
  if (!file) throw missing(NullaryError::Name_Expected);
  auto sections = parse_name_list();
  expect_punct(Punct::RParen);
  return InputSectionDescription{std::move(file->second), std::move(sections), true, matched_since(keyword)};
}

std::optional<pepp::tc::ldscript::InputSectionDescription> Parser::parse_input_section_description() {
  auto file = parse_file_pattern();
  if (!file) return std::nullopt;
  return InputSectionDescription{std::move(file->second), parse_name_list(), false, matched_since(file->first)};
}

std::optional<std::pair<pepp::tc::ldscript::Token, pepp::tc::ldscript::FilePattern>> Parser::parse_file_pattern() {
  using enum FilePattern::Match;
  using Ret = std::pair<Token, FilePattern>;
  if (const auto colon = match_punct(_cursor, Punct::Colon)) {
    const auto file = parse_name();
    if (!file) throw missing(NullaryError::Name_Expected);
    return Ret{*colon, {NotInArchive, std::string(file->text)}};
  }
  const auto first = parse_name();
  if (!first) return std::nullopt;
  else if (!match_punct(_cursor, Punct::Colon)) return Ret{*first, {Name, std::string(first->text)}};
  else if (const auto member = parse_name())
    return Ret{*first, {Name, std::string(first->text) + ":" + std::string(member->text)}};
  return Ret{*first, {WholeArchive, std::string(first->text)}};
}

std::vector<std::string> Parser::parse_name_list() {
  expect_punct(Punct::LParen);
  std::vector<std::string> ret;
  while (!_cursor.peek().is_punct(Punct::RParen) && _cursor.peek().category != TokenCategory::Eof) {
    if (match_punct(_cursor, Punct::Comma)) continue;
    const auto item = parse_name();
    if (!item) throw missing(NullaryError::Name_Expected);
    ret.emplace_back(item->text);
  }
  expect_punct(Punct::RParen);
  return ret;
}

Token Parser::parse_parenthesized_name() {
  expect_punct(Punct::LParen);
  const auto ret = parse_name();
  if (!ret) throw missing(NullaryError::Name_Expected);
  expect_punct(Punct::RParen);
  return *ret;
}

std::optional<expr::Tree> Parser::parse_expression() {
  const expr::NameLocationCounter dot = [] { return std::string("."); };
  if (!_cursor.lookahead().empty()) throw std::logic_error("Expression parsing requires empty lookahead");
  _lexer.skip_comments();
  const auto start = _lexer.first_character();
  auto result = expr::parse(_lexer.cursor(), _options, dot);
  if (const auto *error = std::get_if<expr::Error>(&result))
    throw ParserError(UnaryError::Expression_Invalid, {_lexer.file(), error->location}, error->message());
  auto *parsed = std::get_if<expr::Parsed>(&result);
  if (!parsed) return std::nullopt;
  _cursor.push(_lexer.resume_after(parsed->after, start));
  _cursor.advance();
  return std::move(parsed->tree);
}

std::optional<Token> Parser::parse_name() {
  if (_cursor.peek().is_name()) return _cursor.advance();
  return std::nullopt;
}

LocationInterval Parser::matched_since(const Token &first) const {
  return LocationInterval(first.location.span.lower(), _cursor.end_location());
}

void Parser::expect_punct(Punct p) {
  if (!match_punct(_cursor, p)) throw ParserError(UnaryError::Token_Expected, _cursor.peek().location, to_string(p));
}

ParserError Parser::missing(NullaryError error) { return ParserError(error, _cursor.peek().location); }
pepp::tc::ldscript::ParserError Parser::invalid() {
  const Token &next = _cursor.peek();
  return ParserError(UnaryError::Token_Invalid, next.location, token_repr(next));
}

void Parser::synchronize(Cursor::TokenIndex start) {
  // +1 if {, -1 if }, else 0.
  const auto nesting = [](const Token &tok) {
    return (tok.is_punct(Punct::LBrace) ? 1 : 0) - (tok.is_punct(Punct::RBrace) ? 1 : 0);
  };
  int depth = 0;
  // Figure out what how much depth has changed since parsing this command started.
  for (const Token *tok : _cursor.matched_after(start)) depth += nesting(*tok);
  // ... then consume tokens until we reach our initial depth.
  while (_cursor.peek().category != TokenCategory::Eof) {
    const Token tok = _cursor.advance();
    depth += nesting(tok);
    if (depth <= 0 && (tok.is_punct(Punct::Semi) || tok.is_punct(Punct::RBrace))) return;
  }
}

pepp::tc::ldscript::Script pepp::tc::ldscript::parse(DiagnosticTable &diag, std::string_view text,
                                                     support::Location origin) {
  return Parser(diag, support::SeekableData(text, origin)).parse_script();
}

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
#include <cassert>
#include <memory>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/diagnostic/severity.hpp"
#include "core/compile/lex/token_buffer.hpp"
#include "core/langs/expr/parser.hpp"
#include "core/langs/ldscript/expression.hpp"
#include "core/langs/ldscript/lexer.hpp"
#include "core/langs/ldscript/parser_error.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace {
using namespace pepp::tc::ldscript;
namespace expr = pepp::tc::expr;
using pepp::tc::lex::TokenCategory;
using pepp::tc::support::LocationInterval;
using NullaryError = ParserError::NullaryError;
using UnaryError = ParserError::UnaryError;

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
  // Look ahead at the next non-comment token without advancing the cursor (needed before expr::parse).
  Token lookahead() {
    const auto start = cursor();
    Token ret = *next_token();
    resume_at(start);
    return ret;
  }
  bool at_assignment() { return lookahead().is_assignment(); }
};

using Cursor = pepp::tc::lex::TokenBuffer<Uncommented, Token>;

/*
 * Recursive descent parser for the subset of GNU ld's script language that we accept:
 *
 *   <script>         ::= (<command> | ;)*
 *   <command>        ::= <entry> | <input-files> | <output-format> | <output-arch> | <sections> | <provide>
 *                      | <assignment>
 *   <entry>          ::= ENTRY ( <name> )
 *   <input-files>    ::= (INPUT | GROUP) <name-list>
 *   <output-format>  ::= OUTPUT_FORMAT ( <name> [, <name> , <name>] )
 *   <output-arch>    ::= OUTPUT_ARCH ( <name> )
 *   <sections>       ::= SECTIONS { (<provide> | <assignment> | <output-section> | ;)* }
 *   <output-section> ::= <name> [<expression>] : { (<provide> | <keep> | <assignment> | <input-section> | ;)* }
 *   <input-section>  ::= <file> <name-list>
 *   <keep>           ::= KEEP ( <input-section> )
 *   <assignment>     ::= <name> (= | += | -= | *= | /= | <<= | >>= | &= | |=) <expression> ;
 *   <provide>        ::= (PROVIDE | PROVIDE_HIDDEN | HIDDEN) ( <name> = <expression> )
 *   <file>           ::= <name> [: [<name>]] | : <name>
 *   <name-list>      ::= ( (<name> [,])* )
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
  Script script();

private:
  std::optional<Token> match_punct(Punct p);
  std::optional<Token> match_ident();

  // Adapt a rule to return a Script::Command, so that rules for different commands can share a table.
  template <auto rule> Script::Command as_command(const Token &keyword);

  // <entry> | <input-files> | <output-format> | <output-arch> | <sections> | <provide> | <assignment>
  std::optional<Script::Command> command();

  // ENTRY ( <symbol> )
  Entry entry(const Token &keyword);
  // INPUT|GROUP <name-list>
  InputFiles input_files(const Token &keyword);
  // OUTPUT_FORMAT ( <format> [, <big> , <little>] )
  OutputFormat output_format(const Token &keyword);
  OutputFormat::Format format();
  // OUTPUT_ARCH ( <architecture> )
  OutputArch output_arch(const Token &keyword);
  // SECTIONS { (<provide> | <assignment> | <output-section> | ;)* }
  Sections sections(const Token &keyword);
  // KEEP ( <file> <name-list> )
  InputSectionDescription keep(const Token &keyword);
  // PROVIDE|PROVIDE_HIDDEN|HIDDEN ( <symbol> = <expression> )
  // GNU ld allows a ; after the close paren for PROVIDE. Since the main parser loop skips stray ; tokens, we do not
  // need to consume it here.
  Assignment provide(const Token &keyword);

  // <symbol> <op> <expression> ;
  std::optional<Assignment> assignment();

  // <name> [<address>] : { (<provide> | <keep> | <assignment> | <input-section> | ;)* }
  std::optional<OutputSectionDescription> output_section();

  // <file> <name-list>
  std::optional<InputSectionDescription> input_section();

  // <name> [: [<name>]] | : <name>
  // Parse a file pattern, returning it with its first token. Returns nullopt if the following tokens are not a <name>.
  std::optional<std::pair<Token, FilePattern>> file_pattern();

  // { (<item> | ;)* }, where item returns false if the next token does not start an item.
  template <typename Item> void braced(Item &&item);

  // ( (<name> [,])* )
  std::vector<std::string> name_list();

  // ( <name> )
  Token parenthesized_name();

  // Parse an expression with the expr sub-parser. Returns nullopt if no expression starts at the cursor.
  std::optional<expr::Tree> expression();

  // Match a name, either quoted or not. Returns nullopt if the next token is not a name.
  std::optional<Token> name();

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

template <typename Item> void Parser::braced(Item &&item) {
  expect_punct(Punct::LBrace);
  while (!_cursor.peek().is_punct(Punct::RBrace) && _cursor.peek().category != TokenCategory::Eof)
    if (!match_punct(Punct::Semi) && !item()) throw invalid();
  expect_punct(Punct::RBrace);
}

template <typename Predicate> std::optional<Token> Parser::match_keyword(Predicate &&matches) {
  const Token &identifier = _cursor.peek();
  if (identifier.category != TokenCategory::Ident || !matches(identifier.text)) return std::nullopt;
  return match_ident();
}

} // namespace

Parser::Parser(pepp::tc::DiagnosticTable &diag, pepp::tc::support::SeekableData text)
    : _diag(diag), _lexer(std::move(text)), _cursor(_lexer) {}

Script Parser::script() {
  Script ret;
  while (_cursor.peek().category != TokenCategory::Eof) {
    // Keep tokens in buffer until the entire command succeeds or synchronize() finishes.
    Cursor::Checkpoint cmd_cp(_cursor);
    try {
      if (match_punct(Punct::Semi)) continue;
      else if (auto command = this->command()) ret.commands.emplace_back(std::move(*command));
      else throw invalid();
    } catch (const ParserError &e) {
      _diag.add_message(e.loc, e.what(), pepp::tc::Severity::Fatal);
      synchronize(cmd_cp.token_index());
    }
  }
  return ret;
}

std::optional<pepp::tc::ldscript::Token> Parser::match_punct(Punct p) {
  if (_cursor.peek().is_punct(p)) return _cursor.advance();
  return std::nullopt;
}

std::optional<pepp::tc::ldscript::Token> Parser::match_ident() {
  if (_cursor.peek().category == TokenCategory::Ident) return _cursor.advance();
  return std::nullopt;
}

std::optional<pepp::tc::ldscript::Script::Command> Parser::command() {
  using Rule = Script::Command (Parser::*)(const Token &);
  // Rather than an if-else chain, dispatch directly to the handler for each keyword.
  static const std::unordered_map<std::string_view, Rule> rules{
      {"ENTRY", &Parser::as_command<&Parser::entry>},
      {"INPUT", &Parser::as_command<&Parser::input_files>},
      {"GROUP", &Parser::as_command<&Parser::input_files>},
      {"OUTPUT_FORMAT", &Parser::as_command<&Parser::output_format>},
      {"OUTPUT_ARCH", &Parser::as_command<&Parser::output_arch>},
      {"SECTIONS", &Parser::as_command<&Parser::sections>},
      {"PROVIDE", &Parser::as_command<&Parser::provide>},
      {"PROVIDE_HIDDEN", &Parser::as_command<&Parser::provide>},
      {"HIDDEN", &Parser::as_command<&Parser::provide>},
  };
  const Token &keyword = _cursor.peek();
  if (keyword.category == TokenCategory::Ident) {
    if (const auto rule = rules.find(keyword.text); rule != rules.end()) {
      const Token command_keyword = _cursor.advance();
      return (this->*rule->second)(command_keyword);
    }
  }
  if (auto assigned = assignment()) return std::move(*assigned);
  return std::nullopt;
}

pepp::tc::ldscript::Entry Parser::entry(const Token &keyword) {
  return Entry{std::string(parenthesized_name().text), matched_since(keyword)};
}

pepp::tc::ldscript::InputFiles Parser::input_files(const Token &keyword) {
  const auto kind = keyword.text == "GROUP" ? InputFiles::Kind::Group : InputFiles::Kind::Input;
  return InputFiles{kind, name_list(), matched_since(keyword)};
}

pepp::tc::ldscript::OutputFormat Parser::output_format(const Token &keyword) {
  expect_punct(Punct::LParen);
  OutputFormat ret{format()};
  if (match_punct(Punct::Comma)) {
    ret.big = format();
    expect_punct(Punct::Comma);
    ret.little = format();
  }
  expect_punct(Punct::RParen);
  ret.source_interval = matched_since(keyword);
  return ret;
}

pepp::tc::ldscript::OutputFormat::Format Parser::format() {
  const auto token = name();
  if (!token) throw missing(NullaryError::Name_Expected);
  else if (const auto ret = pepp::tc::ldscript::output_format(token->text)) return *ret;
  throw ParserError(UnaryError::Format_Unknown, std::string(token->text), token->location.span);
}

pepp::tc::ldscript::OutputArch Parser::output_arch(const Token &keyword) {
  const Token token = parenthesized_name();
  const auto machine = architecture(token.text);
  if (!machine) throw ParserError(UnaryError::Architecture_Unknown, std::string(token.text), token.location.span);
  return OutputArch{*machine, matched_since(keyword)};
}

pepp::tc::ldscript::Sections Parser::sections(const Token &keyword) {
  Sections ret;
  auto f = [&] {
    if (const auto provide_keyword = match_keyword(is_provide)) ret.commands.emplace_back(provide(*provide_keyword));
    else if (auto assigned = assignment()) ret.commands.emplace_back(std::move(*assigned));
    else if (auto section = output_section()) ret.commands.emplace_back(std::move(*section));
    else return false;
    return true;
  };
  braced(f);
  ret.source_interval = matched_since(keyword);
  return ret;
}

std::optional<pepp::tc::ldscript::Assignment> Parser::assignment() {
  // Roll back if the name is not followed by an assignment operator.
  Cursor::Checkpoint cp(_cursor);
  const auto symbol = name();
  if (!symbol || !_lexer.at_assignment()) return cp.rollback(), std::nullopt;
  const Token op = _cursor.advance();
  auto value = expression();
  if (!value) throw missing(NullaryError::Expression_Expected);
  expect_punct(Punct::Semi);
  const auto compound = op.punct() == Punct::Eq ? std::nullopt : expr::binary_op(op.text.substr(0, op.text.size() - 1));
  return Assignment{Assignment::Kind::Plain, std::string(symbol->text), compound, std::move(*value),
                    matched_since(*symbol)};
}

pepp::tc::ldscript::Assignment Parser::provide(const Token &keyword) {
  expect_punct(Punct::LParen);
  const auto symbol = name();
  if (!symbol) throw missing(NullaryError::Name_Expected);
  expect_punct(Punct::Eq);
  auto value = expression();
  if (!value) throw missing(NullaryError::Expression_Expected);
  expect_punct(Punct::RParen);
  const auto kind = *assignment_kind(keyword.text);
  return Assignment{kind, std::string(symbol->text), std::nullopt, std::move(*value), matched_since(keyword)};
}

std::optional<pepp::tc::ldscript::OutputSectionDescription> Parser::output_section() {
  const auto section_name = name();
  if (!section_name) return std::nullopt;
  const auto maybe_address = expression();
  OutputSectionDescription ret{.name = std::string(section_name->text), .address = maybe_address};
  expect_punct(Punct::Colon);
  auto f = [&] {
    if (const auto provide_keyword = match_keyword(is_provide)) ret.commands.emplace_back(provide(*provide_keyword));
    else if (const auto keep_keyword = match_keyword(is_keep)) ret.commands.emplace_back(keep(*keep_keyword));
    else if (auto assigned = assignment()) ret.commands.emplace_back(std::move(*assigned));
    else if (auto input = input_section()) ret.commands.emplace_back(std::move(*input));
    else return false;
    return true;
  };
  braced(f);
  ret.source_interval = matched_since(*section_name);
  return ret;
}

pepp::tc::ldscript::InputSectionDescription Parser::keep(const Token &keyword) {
  expect_punct(Punct::LParen);
  auto file = file_pattern();
  if (!file) throw missing(NullaryError::Name_Expected);
  auto sections = name_list();
  expect_punct(Punct::RParen);
  return InputSectionDescription{std::move(file->second), std::move(sections), true, matched_since(keyword)};
}

std::optional<pepp::tc::ldscript::InputSectionDescription> Parser::input_section() {
  auto file = file_pattern();
  if (!file) return std::nullopt;
  return InputSectionDescription{std::move(file->second), name_list(), false, matched_since(file->first)};
}

std::optional<std::pair<pepp::tc::ldscript::Token, pepp::tc::ldscript::FilePattern>> Parser::file_pattern() {
  using enum FilePattern::Match;
  using Ret = std::pair<Token, FilePattern>;
  if (const auto colon = match_punct(Punct::Colon)) {
    const auto file = name();
    if (!file) throw missing(NullaryError::Name_Expected);
    return Ret{*colon, {NotInArchive, std::string(file->text)}};
  }
  const auto first = name();
  if (!first) return std::nullopt;
  else if (!match_punct(Punct::Colon)) return Ret{*first, {Name, std::string(first->text)}};
  else if (const auto member = name())
    return Ret{*first, {Name, std::string(first->text) + ":" + std::string(member->text)}};
  return Ret{*first, {WholeArchive, std::string(first->text)}};
}

std::vector<std::string> Parser::name_list() {
  expect_punct(Punct::LParen);
  std::vector<std::string> ret;
  while (!_cursor.peek().is_punct(Punct::RParen) && _cursor.peek().category != TokenCategory::Eof) {
    if (match_punct(Punct::Comma)) continue;
    const auto item = name();
    if (!item) throw missing(NullaryError::Name_Expected);
    ret.emplace_back(item->text);
  }
  expect_punct(Punct::RParen);
  return ret;
}

Token Parser::parenthesized_name() {
  expect_punct(Punct::LParen);
  const auto ret = name();
  if (!ret) throw missing(NullaryError::Name_Expected);
  expect_punct(Punct::RParen);
  return *ret;
}

namespace {

// Returns where the first character that is not whitespace begins.
pepp::tc::support::Location first_character(pepp::tc::support::SeekableData text) {
  while (text.input_remains() && bits::is_ascii_space(text.peek())) {
    const bool newline = text.peek() == '\n';
    text.skip(1);
    if (newline) text.newline();
  }
  return text.location();
}

} // namespace

std::optional<expr::Tree> Parser::expression() {
  const expr::NameLocationCounter dot = [] { return std::string("."); };
  // Replay the placeholder from an earlier parse, since a rollback rewinds the buffer but not the lexer.
  if (const auto ahead = _cursor.lookahead();
      !ahead.empty() && ahead.front()->is_category(Category::ExpressionPlaceholder))
    return _lexer.expression(_cursor.advance());
  assert(_cursor.lookahead().empty() && "the expression parser reads text past any lookahead");
  _lexer.skip_comments();
  const auto start = first_character(_lexer.cursor());
  auto result = expr::parse(_lexer.cursor(), _options, dot);
  if (const auto *error = std::get_if<expr::Error>(&result))
    throw ParserError(UnaryError::Expression_Invalid, error->message(), error->location);
  auto *parsed = std::get_if<expr::Parsed>(&result);
  if (!parsed) return std::nullopt;
  _cursor.push(_lexer.resume_after(parsed->after, start, std::move(parsed->tree)));
  return _lexer.expression(_cursor.advance());
}

std::optional<Token> Parser::name() {
  if (_cursor.peek().is_name()) return _cursor.advance();
  return std::nullopt;
}

LocationInterval Parser::matched_since(const Token &first) const {
  return LocationInterval(first.location.span.lower(), _cursor.end_location());
}

void Parser::expect_punct(Punct p) {
  if (!match_punct(p))
    throw ParserError(UnaryError::Token_Expected, std::string(to_string(p)), _cursor.peek().location.span);
}

ParserError Parser::missing(NullaryError error) { return ParserError(error, _cursor.peek().location.span); }
pepp::tc::ldscript::ParserError Parser::invalid() {
  const Token &next = _cursor.peek();
  return ParserError(UnaryError::Token_Invalid, token_repr(next), next.location.span);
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
  return Parser(diag, support::SeekableData(text, origin)).script();
}

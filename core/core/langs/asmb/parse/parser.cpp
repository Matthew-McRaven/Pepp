/*
 * Copyright (c) 2025-2026 J. Stanley Warford, Matthew McRaven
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
#include "core/langs/asmb/parse/parser.hpp"
#include <algorithm>
#include <array>
#include <functional>
#include <limits>
#include <utility>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_machine/attr/comment.hpp"
#include "core/compile/ir_machine/attr/symbol.hpp"
#include "core/compile/ir_machine/line/comment.hpp"
#include "core/compile/ir_machine/line/empty.hpp"
#include "core/compile/ir_machine/line/macro.hpp"
#include "core/compile/ir_machine/line/symbol.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/symbol_table.hpp"
#include "core/ds/unicode/utf.hpp"
#include "core/langs/asmb/parse/parser_detail.hpp"
#include "core/macros.hpp"
#include "core/math/bitmanip/mask.hpp"
#include "core/text/ascii.hpp"

namespace pepp::tc::asmb {
bool match_line_end(Tokens &tokens) {
  if (!tokens.peek().ends_line()) return false;
  tokens.advance();
  return true;
}

bool match_line_marker(Tokens &tokens, const Lexer &lexer, Context &ctx) {
  Tokens::Mark mark(tokens);
  const auto marker = match(tokens, Category::LineMarker);
  if (!marker) return false;
  match_line_end(tokens);
  // A macro expansion has no file to renumber.
  if (!marker->location.file) return true;
  const auto presumed_name = string_operand(ctx.arena(), marker->text, lexer.options().numeric_escapes).bytes;
  const auto presumed_file = ctx.sources().find_or_add(std::string(presumed_name));
  ctx.line_directives().add(marker->location.file, marker->location.physical_line() + 1,
                            {presumed_file, static_cast<u32>(marker->value)});
  return true;
}

bool input_remains(const Tokens &tokens, const Lexer &lexer) {
  return !tokens.lookahead().empty() || lexer.input_remains();
}

support::LocationInterval matched_interval(const Tokens &tokens) {
  const auto matched = tokens.matched();
  if (matched.empty()) return {};
  return {matched.front()->location.span.lower(), matched.back()->location.span.upper()};
}
} // namespace pepp::tc::asmb

pepp::tc::asmb::Parser::Input::Input(support::SeekableData &&data, const LexerOptions &options,
                                     support::SourceFileID file,
                                     std::optional<support::SourceLocation> instantiation_location)
    : lexer(std::move(data), options, file), tokens(lexer), instantiation_location(instantiation_location) {}

pepp::tc::asmb::Parser::Parser(Context &ctx, support::SeekableData &&data, ParserOptions options,
                               support::SourceFileID file)
    : _ctx(ctx), _options(std::move(options)) {
  _inputs.emplace(std::move(data), _options.lexer, file);
}

pepp::tc::asmb::Parser::~Parser() = default;

std::span<pepp::tc::MachineIR *const> pepp::tc::asmb::Parser::parse(DiagnosticTable &diag) {
  const auto first = _ctx.lines().size();
  for (auto *line : parse_statements(diag)) _ctx.append_line(line);
  return _ctx.lines().subspan(first);
}

namespace {
using pepp::tc::asmb::Lexer;
using pepp::tc::asmb::NullaryError;
using pepp::tc::asmb::Token;
using pepp::tc::asmb::Tokens;

NullaryError conditional_error(pepp::tc::asmb::Conditionals::Error error) {
  using E = pepp::tc::asmb::Conditionals::Error;
  switch (error) {
  case E::UnmatchedElseif: return NullaryError::Conditional_UnmatchedElseif;
  case E::UnmatchedElse: return NullaryError::Conditional_UnmatchedElse;
  case E::MultipleElse: return NullaryError::Conditional_MultipleElse;
  case E::UnmatchedEndif: return NullaryError::Conditional_UnmatchedEndif;
  }
  PEPP_UNREACHABLE();
}

// Returns the source text of each item of a comma-separated token list (e.g., `1, 2`).
std::vector<std::string> split_arguments(std::span<Token *const> tokens, const Lexer &lexer) {
  const auto is_comma = [](const Token *token) { return token->is_punct(pepp::tc::lex::Punct::Comma); };
  std::vector<std::string> ret;
  if (tokens.empty()) return ret;
  auto head = tokens.begin();
  while (true) {
    const auto tail = std::find_if(head, tokens.end(), is_comma);
    if (head == tail) ret.emplace_back();
    else ret.emplace_back(lexer.view({(*head)->location.span.lower(), (*(tail - 1))->location.span.upper()}));
    if (tail == tokens.end()) break;
    head = tail + 1;
  }
  return ret;
}

// Returns true if the rest of the line is empty or a comment.
bool at_comment_or_line_end(Tokens &tokens) {
  const auto &next = tokens.peek();
  return next.ends_line() || next.category == pepp::tc::lex::TokenCategory::Comment;
}

// Returns true if the line gives its label an address or a value.
bool assigns_value_to_label(const pepp::tc::MachineIR &line) {
  const auto type = line.type();
  // A label alone or before a macro instantiation takes the address of a following line.
  return type == pepp::tc::SymbolLine::TYPE || type == pepp::tc::MacroInstantiation::TYPE ||
         type == pepp::tc::EquateDirective::TYPE || line.object_code_size(0).has_value();
}

// Restores the enclosing line's location counter on scope exit.
struct Restore {
  pepp::core::symbol::Entry *&slot, *saved;
  ~Restore() { slot = saved; }
};
} // namespace

std::vector<pepp::tc::MachineIR *> pepp::tc::asmb::Parser::parse_statements(DiagnosticTable &diag) {
  auto &tokens = active_tokens();
  const auto &lexer = active_lexer();
  std::vector<MachineIR *> ret;
  while (input_remains(tokens, lexer)) {
    try {
      ret.push_back(parse_statement(diag));
    } catch (const ParseError &e) {
      synchronize();
      diag.add_message(diagnostic_location(e.location), e.what(), Severity::Fatal);
    }
    // Skip after an error too, since the failed line may have opened an untaken group.
    skip_untaken_group();
  }

  if (active_conditionals().depth() > 0)
    diag.add_message(diagnostic_location({lexer.file(), lexer.cursor().location()}),
                     to_string(NullaryError::Conditional_Unterminated), Severity::Fatal);
  return ret;
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_statement(DiagnosticTable &diag) {
  auto &tokens = active_tokens();
  auto &lexer = active_lexer();

  Tokens::Mark mark(tokens);
  if (const auto next = tokens.peek(); match_line_end(tokens) || match_line_marker(tokens, lexer, _ctx)) {
    auto line = _ctx.make_line<EmptyLine>();
    line->location = next.location;
    return line;
  }

  pepp::tc::MachineIR *ret = nullptr;
  if (const auto comment = match(tokens, lex::TokenCategory::Comment); comment)
    ret = _ctx.make_line<CommentLine>(Comment(_ctx.arena().copy_text(comment->text)));
  else {
    auto *symbol = parse_symbol_declaration(diag);
    if (symbol && at_comment_or_line_end(tokens)) ret = _ctx.make_line<SymbolLine>(SymbolDeclaration{symbol});
    else ret = parse_directive_or_instruction(diag, symbol);
    if (!ret) {
      // The matched interval is invalid if the unrecognized token starts the line.
      const auto matched = matched_interval(tokens);
      throw ParseError(UnaryError::Token_Invalid,
                       {lexer.file(), matched.valid() ? matched : tokens.peek().location.span},
                       token_repr(tokens.peek()));
    }
  }
  if (const auto comment = match(tokens, lex::TokenCategory::Comment); comment)
    ret->insert<Comment>(_ctx.arena(), _ctx.arena().copy_text(comment->text));
  ret->location = {lexer.file(), matched_interval(tokens)};

  if (!match_line_end(tokens)) throw error(NullaryError::Token_MissingNewline);
  // The newline is already consumed, so a throw would make synchronize() skip the following line.
  if (ret->has_attribute<SymbolDeclaration>() && !assigns_value_to_label(*ret))
    diag.add_message(diagnostic_location(ret->location), to_string(NullaryError::SymbolDeclaration_Forbidden),
                     Severity::Fatal);
  // The line's location is set above, so it excludes the body consumed here.
  if (ret->type() == InlineMacroDefinition::TYPE) parse_macro_body(diag, static_cast<InlineMacroDefinition &>(*ret));
  return ret;
}

pepp::core::symbol::Entry *pepp::tc::asmb::Parser::parse_symbol_declaration(DiagnosticTable &diag) {
  const auto symbol = match(active_tokens(), Category::SymbolDeclaration);
  if (!symbol) return nullptr;
  // The limit counts characters, so skip the continuation bytes of UTF-8.
  if (_options.max_symbol_length &&
      std::cmp_greater(std::ranges::count_if(symbol->text, std::not_fn(bts::is_continuation_byte)),
                       *_options.max_symbol_length))
    diag.add_message(diagnostic_location(), to_string(NullaryError::SymbolDeclaration_TooLong), Severity::Warning);
  return _ctx.symbol_table().define(symbol->text);
}

void pepp::tc::asmb::Parser::skip_untaken_group() {
  auto &tokens = active_tokens();
  const auto &lexer = active_lexer();
  auto &conditionals = active_conditionals();
  const auto start_depth = conditionals.depth();
  const auto ends_skip = [&] {
    const std::size_t directive_offset = tokens.peek().is_category(Category::SymbolDeclaration) ? 1 : 0;
    return conditionals.resumes_at(tokens.peek(directive_offset), start_depth);
  };
  // Keep the line which ends the skip, so that parse_statement() can emit the directive and reject a label.
  while (conditionals.skipping() && input_remains(tokens, lexer) && !ends_skip()) {
    if (!match_line_marker(tokens, lexer, _ctx)) {
      synchronize();
      match_line_end(tokens);
    }
    tokens.release();
  }
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_directive(core::symbol::Entry *symbol) {
  static constexpr auto shared_directives = std::to_array<std::pair<std::string_view, MachineIR *(Parser::*)()>>({
      {"ASCII", &Parser::parse_ascii},
      {"BLOCK", &Parser::parse_block},
      {"SKIP", &Parser::parse_block},
      {"SPACE", &Parser::parse_block},
      {"ZERO", &Parser::parse_block},
      {"ORG", &Parser::parse_org},
      {"IF", &Parser::parse_if},
      {"ELSEIF", &Parser::parse_elseif},
      {"ELSE", &Parser::parse_else},
      {"ENDIF", &Parser::parse_endif},
      {"FILE", &Parser::parse_file},
      {"LOC", &Parser::parse_loc},
      {"SIZE", &Parser::parse_size},
      {"MACRO", &Parser::parse_macro_definition},
      {"ENDM", &Parser::parse_endm},
  });
  const auto dot = match(active_tokens(), Category::Directive);
  if (!dot) return nullptr;
  const auto name = bits::to_upper(dot->text);
  // Ask the target first, since a dialect may reject a shared directive.
  if (auto *line = parse_target_directive(name, symbol); line) return line;
  const auto it = std::ranges::find(shared_directives, name, [](const auto &entry) { return entry.first; });
  if (it == shared_directives.end()) throw error(UnaryError::Directive_Invalid, name);
  return (this->*it->second)();
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_directive_or_instruction(DiagnosticTable &diag,
                                                                            core::symbol::Entry *symbol) {
  // This line gets its own location counter, and a macro expanded from it does not share the line's.
  Restore restore{_location_counter, std::exchange(_location_counter, nullptr)};
  pepp::tc::MachineIR *ret = nullptr;
  if (auto dot = parse_directive(symbol); dot) ret = dot;
  else if (auto instruction = parse_instruction(diag); instruction) ret = instruction;
  else return nullptr;

  // Avoid re-attaching existing symbol declaration (e.g., .EQUATE in parse_target_directive).
  if (symbol && !ret->has_attribute<SymbolDeclaration>()) ret->insert<SymbolDeclaration>(_ctx.arena(), symbol);

  if (_location_counter) {
    // Alias the location counter to a declared symbol, except an equate's, which may have another address.
    if (symbol && ret->type() != EquateDirective::TYPE) _location_counter->value = core::symbol::Alias{symbol, 0};
    ret->insert<LocationCounterDeclaration>(_ctx.arena(), _location_counter);
  }
  return ret;
}

std::vector<std::string> pepp::tc::asmb::Parser::split_arguments_after(Tokens::TokenIndex start) {
  auto &tokens = active_tokens();
  while (!at_comment_or_line_end(tokens)) tokens.advance();
  return split_arguments(tokens.matched_after(start), active_lexer());
}

std::vector<std::string> pepp::tc::asmb::Parser::split_remaining_arguments() {
  Tokens::Mark arguments(active_tokens());
  return split_arguments_after(arguments.token_index());
}

pepp::tc::asmb::ExpressionResult pepp::tc::asmb::Parser::parse_expression() {
  const auto &options = _options.expressions;
  auto expression = asmb::parse_expression(
      active_tokens(), active_lexer(), options, [this] { return location_counter(); },
      constants_of(_ctx.symbol_table(), options.default_type));
  if (!expression) throw error(expression.error());
  return *std::move(expression);
}

pepp::tc::asmb::Operand pepp::tc::asmb::Parser::lower(const expr::Parsed &expression) {
  const auto operand = asmb::lower(_ctx.arena(), expression, _ctx.symbol_table(), _options.expressions.default_type,
                                   _options.expressions.operators);
  if (!operand) throw error(operand.error());
  return *operand;
}

pepp::tc::asmb::Operand pepp::tc::asmb::Parser::lower_unevaluated(const expr::Parsed &expression) {
  if (expr::is_constant_expression(expression.tree)) return lower(expression);
  const auto &options = _options.expressions;
  return Expression{.tree = _ctx.arena().make<expr::Tree>(expression.tree),
                    .default_type = options.default_type,
                    .operators = options.operators,
                    .size = address_size()};
}

pepp::tc::asmb::String pepp::tc::asmb::Parser::decode_string(std::string_view text) {
  return string_operand(_ctx.arena(), text, _options.lexer.numeric_escapes);
}

pepp::tc::asmb::Operand pepp::tc::asmb::Parser::parse_argument(bool evaluated) {
  // Must try expression first, otherwise we might lex part of the expression searching for a string constant.
  if (const auto expression = parse_expression(); expression)
    return evaluated ? lower(*expression) : lower_unevaluated(*expression);
  else if (const auto string = match(active_tokens(), lex::TokenCategory::StringLiteral); string)
    return decode_string(string->text);
  return {};
}

pepp::tc::asmb::Operand pepp::tc::asmb::Parser::parse_numeric_argument() {
  const auto arg = parse_argument();
  if (!is_integer(arg)) throw error(NullaryError::Argument_ExpectedInteger);
  return arg;
}

pepp::tc::asmb::Operand pepp::tc::asmb::Parser::parse_literal_argument() {
  const auto arg = parse_argument();
  if (is_empty(arg) || std::holds_alternative<String>(arg)) throw error(NullaryError::Argument_ExpectedInteger);
  return arg;
}

pepp::tc::asmb::Operand pepp::tc::asmb::Parser::parse_hex_argument() {
  const auto arg = parse_argument();
  if (!is_hexadecimal(arg)) throw error(NullaryError::Argument_ExpectedHex);
  check_address_width(arg);
  return arg;
}

void pepp::tc::asmb::Parser::check_address_width(const Operand &integer) {
  if (std::get<Immediate>(integer).value <= bits::mask(address_size())) return;
  throw error(address_size() == 2 ? NullaryError::Argument_Exceeded2Bytes : NullaryError::Argument_Exceeded4Bytes);
}

pepp::tc::asmb::Operand pepp::tc::asmb::Parser::parse_identifier_argument() {
  const auto arg = parse_argument();
  if (!is_symbol(arg)) throw error(NullaryError::Argument_ExpectedIdentifier);
  return arg;
}

pepp::core::symbol::Entry *pepp::tc::asmb::Parser::entry_of(const Operand &identifier) {
  return _ctx.symbol_table().reference(std::get<SymbolReference>(identifier).target.symbol->name);
}

std::string_view pepp::tc::asmb::Parser::parse_string_argument() {
  const auto string = match(active_tokens(), lex::TokenCategory::StringLiteral);
  if (!string) throw error(NullaryError::Argument_ExpectedString);
  return string->text;
}

std::string pepp::tc::asmb::Parser::location_counter() {
  if (!_location_counter) _location_counter = _ctx.symbol_table().location_counter();
  return std::string{_location_counter->name};
}

pepp::tc::asmb::ParseError pepp::tc::asmb::Parser::error(ParseErrorCode code, std::string_view argument) {
  return ParseError(code, {active_lexer().file(), matched_interval(active_tokens())}, argument);
}

pepp::tc::asmb::ParseError pepp::tc::asmb::Parser::error(const expr::Error &err) {
  return ParseError(UnaryError::Expression_Invalid, {active_lexer().file(), err.location}, err.message());
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_ascii() {
  return _ctx.make_line<LiteralDirective>(LiteralDirective::Which::ASCII, decode_string(parse_string_argument()));
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_literal(LiteralDirective::Which width) {
  return _ctx.make_line<LiteralDirective>(width, parse_literal_argument());
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_block() {
  const auto size = parse_numeric_argument();
  check_address_width(size);
  return _ctx.make_line<BlockDirective>(size);
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_org() {
  return _ctx.make_line<OrgDirective>(OrgDirective::Which::ORG, parse_hex_argument());
}

u32 pepp::tc::asmb::Parser::parse_integer_constant() {
  const auto number = match(active_tokens(), lex::TokenCategory::IntegerConstant);
  if (!number) throw error(NullaryError::Argument_ExpectedInteger);
  else if (number->value > std::numeric_limits<u32>::max()) throw error(NullaryError::Argument_Exceeded4Bytes);
  return static_cast<u32>(number->value);
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_file() {
  std::optional<u32> number;
  if (active_tokens().peek().category == lex::TokenCategory::IntegerConstant) number = parse_integer_constant();
  if (number == 0) throw error(NullaryError::File_NumberZero);
  const auto name = decode_string(parse_string_argument());
  if (number) {
    const auto file = _ctx.sources().find_or_add(std::string(name.bytes));
    if (_ctx.files_by_number().try_emplace(*number, file).first->second != file)
      throw error(NullaryError::File_NumberReassigned);
  }
  return _ctx.make_line<FileDirective>(number, name);
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_loc() {
  const u32 number = parse_integer_constant();
  if (!_ctx.files_by_number().contains(number)) throw error(NullaryError::Loc_UnassignedFile);
  const u32 line = parse_integer_constant();
  std::optional<u32> column;
  if (active_tokens().peek().category == lex::TokenCategory::IntegerConstant) column = parse_integer_constant();
  return _ctx.make_line<LocDirective>(number, line, column);
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_size() {
  const auto name = parse_identifier_argument();
  if (!match_punct(active_tokens(), lex::Punct::Comma)) throw error(NullaryError::Token_MissingComma);
  const auto size = parse_literal_argument();
  return _ctx.make_line<SizeDirective>(entry_of(name), size);
}

pepp::tc::expr::Value pepp::tc::asmb::Parser::constant_value(const Operand &arg, NullaryError not_constant) {
  using namespace bits;
  const auto &symtab = _ctx.symbol_table();
  if (const auto *symbolic = std::get_if<SymbolReference>(&arg)) {
    if (!symbolic->target.symbol->is_constant()) throw error(not_constant);
  } else if (const auto *expression = std::get_if<Expression>(&arg)) {
    const auto result = evaluate(*expression, constants_of(symtab, expression->default_type));
    if (result) return *result;
    // An error at a symbol or the location counter means the value is not a constant.
    const auto node = result.error().node;
    if (node && any(expression->tree->kinds()[*node] & expr::Kind::Symbolic)) throw error(not_constant);
    throw error(expr::Error{matched_interval(active_tokens()), result.error()});
  }
  if (const auto value = evaluate(arg, symtab)) return *value;
  // evaluate() fails for a string, so read its bytes as an integer.
  return {value_as<u64>(arg, symtab), {64, expr::Signedness::Bits}};
}

bool pepp::tc::asmb::Parser::condition_holds(const Operand &arg) {
  return (constant_value(arg, NullaryError::Conditional_NotConstant).bits & bits::mask(address_size())) != 0;
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_if() {
  // Open the group before anything can throw, so that the parser skips its lines and matches its .ENDIF.
  active_conditionals().on_if(false);
  auto arg = parse_argument();
  if (is_empty(arg)) throw error(NullaryError::Argument_Missing);
  else if (condition_holds(arg)) active_conditionals().take_group();
  return _ctx.make_line<ConditionalDirective>(ConditionalDirective::Which::IF, arg);
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_elseif() {
  // End the previous group before anything can throw, so that the parser skips the following lines after an error.
  const auto may_take = active_conditionals().on_elseif();
  if (!may_take) throw error(conditional_error(may_take.error()));
  auto arg = parse_argument(*may_take);
  if (is_empty(arg)) throw error(NullaryError::Argument_Missing);
  else if (*may_take && condition_holds(arg)) active_conditionals().take_group();
  return _ctx.make_line<ConditionalDirective>(ConditionalDirective::Which::ELSEIF, arg);
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_else() {
  if (const auto ok = active_conditionals().on_else(); !ok) throw error(conditional_error(ok.error()));
  return _ctx.make_line<ConditionalDirective>(ConditionalDirective::Which::ELSE);
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_endif() {
  if (const auto ok = active_conditionals().on_endif(); !ok) throw error(conditional_error(ok.error()));
  return _ctx.make_line<ConditionalDirective>(ConditionalDirective::Which::ENDIF);
}

void pepp::tc::asmb::Parser::synchronize() {
  auto &tokens = active_tokens();
  while (input_remains(tokens, active_lexer()) && !tokens.peek().ends_line()) {
    tokens.advance();
    tokens.release();
  }
}

pepp::tc::support::SourceLocation pepp::tc::asmb::Parser::diagnostic_location() {
  return diagnostic_location({active_lexer().file(), matched_interval(active_tokens())});
}

pepp::tc::support::SourceLocation pepp::tc::asmb::Parser::diagnostic_location(const support::SourceLocation &location) {
  return _inputs.top().instantiation_location.value_or(location);
}

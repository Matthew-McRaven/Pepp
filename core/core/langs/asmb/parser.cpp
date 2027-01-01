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
#include "core/langs/asmb/parser.hpp"
#include <algorithm>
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
#include "core/compile/macro/macro_table.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/symbol_table.hpp"
#include "core/ds/unicode/utf.hpp"
#include "core/macros.hpp"
#include "core/math/bitmanip/mask.hpp"
#include "core/text/ascii.hpp"

pepp::tc::asmb::Parser::Input::Input(support::SeekableData &&data, const LexerOptions &options,
                                     support::SourceFileID file,
                                     std::optional<support::SourceLocation> instantiation_location)
    : lexer(std::move(data), options, file), tokens(lexer), instantiation_location(instantiation_location) {}

pepp::tc::asmb::Parser::Parser(Context &ctx, support::SeekableData &&data, Options options, support::SourceFileID file)
    : _ctx(ctx), _symtab(ctx.symbol_table()), _macros(ctx.macros()), _options(std::move(options)), _streamer(ctx) {
  _inputs.emplace(std::move(data), _options.lexer, file);
}

pepp::tc::asmb::Parser::~Parser() = default;

std::span<pepp::tc::MachineIR *const> pepp::tc::asmb::Parser::parse(DiagnosticTable &diag) {
  const auto first = _ctx.lines().size();
  parse_statements(diag, nullptr);
  return _ctx.lines().subspan(first);
}

namespace {
using pepp::tc::asmb::NullaryError;
using pepp::tc::asmb::ParseError;
using pepp::tc::asmb::UnaryError;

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

ParseError macro_error(const pepp::tc::asmb::MacroCapture::Error &error, pepp::tc::support::SourceFileID file) {
  using K = pepp::tc::asmb::MacroCapture::Error::Kind;
  switch (error.kind) {
  case K::MissingNewline: return ParseError(NullaryError::Token_MissingNewline, {file, error.location});
  case K::Unterminated: return ParseError(NullaryError::Macro_Unterminated, {file, error.location});
  case K::Redefinition: return ParseError(UnaryError::Macro_Redefinition, {file, error.location}, error.macro);
  }
  PEPP_UNREACHABLE();
}

// Returns true if the line gives its label an address or a value.
bool assigns_value_to_label(const pepp::tc::MachineIR &line) {
  const auto type = line.type();
  // A label alone or before a macro instantiation takes the address of a following line.
  return type == pepp::tc::SymbolLine::TYPE || type == pepp::tc::MacroInstantiation::TYPE ||
         type == pepp::tc::EquateDirective::TYPE || line.object_code_size(0).has_value();
}

// Assume that an expansion nested deeper than this recurses forever.
constexpr std::size_t max_expansion_depth = 4;

// Restores the enclosing line's location counter on scope exit.
struct Restore {
  pepp::core::symbol::Entry *&slot, *saved;
  ~Restore() { slot = saved; }
};
} // namespace

void pepp::tc::asmb::Parser::parse_statements(DiagnosticTable &diag, std::vector<MachineIR *> *lines) {
  auto &tokens = active_tokens();
  const auto &lexer = active_lexer();
  while (input_remains(tokens, lexer)) {
    try {
      if (auto *line = parse_statement(diag); line && lines) lines->push_back(line);
      else if (line) _streamer.append_line(line);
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
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_statement(DiagnosticTable &diag) {
  auto &tokens = active_tokens();
  auto &lexer = active_lexer();
  pepp::tc::MachineIR *ret = nullptr;

  Tokens::Mark mark(tokens);
  if (const auto next = tokens.peek(); match_line_end(tokens) || match_line_marker(tokens, lexer, _ctx)) {
    auto line = _ctx.make_line<EmptyLine>();
    line->location = next.location;
    return line;
  }
  if (auto comment = match(tokens, lex::TokenCategory::Comment); comment) {
    auto line = _ctx.make_line<CommentLine>(Comment(_ctx.arena().copy_text(comment->text)));
    line->location = comment->location;
    ret = line;
  } else {
    auto symbol = match(tokens, Category::SymbolDeclaration);
    // The limit counts characters, so skip the continuation bytes of UTF-8.
    if (symbol && _options.max_symbol_length &&
        std::cmp_greater(std::ranges::count_if(symbol->text, std::not_fn(bts::is_continuation_byte)),
                         *_options.max_symbol_length))
      diag.add_message(diagnostic_location(), to_string(NullaryError::SymbolDeclaration_TooLong), Severity::Warning);

    auto *symbol_decl = symbol ? _symtab->define(symbol->text) : nullptr;
    if (auto maybe_comment = match(tokens, lex::TokenCategory::Comment);
        symbol_decl && (tokens.peek().ends_line() || maybe_comment)) {
      ret = _ctx.make_line<SymbolLine>(SymbolDeclaration{symbol_decl});
      if (maybe_comment) ret->insert<Comment>(_ctx.arena(), _ctx.arena().copy_text(maybe_comment->text));
    } else ret = parse_line(diag, symbol_decl);
    if (!ret) {
      // The matched interval is invalid if the unrecognized token starts the line.
      const auto matched = matched_interval(tokens);
      throw ParseError(UnaryError::Token_Invalid,
                       {lexer.file(), matched.valid() ? matched : tokens.peek().location.span},
                       token_repr(tokens.peek()));
    } else {
      ret->location = {lexer.file(), matched_interval(tokens)};
    }
  }

  if (!match_line_end(tokens)) throw error(NullaryError::Token_MissingNewline);
  // The newline is already consumed, so a throw would make synchronize() skip the following line.
  if (ret->has_attribute<SymbolDeclaration>() && !assigns_value_to_label(*ret))
    diag.add_message(diagnostic_location(ret->location), to_string(NullaryError::SymbolDeclaration_Forbidden),
                     Severity::Fatal);
  // Parse the .MACRO line before capturing, so that its location excludes the body.
  if (_macro_capture.capturing()) {
    if (const auto ok = _macro_capture.capture(tokens, lexer, _ctx); !ok) throw macro_error(ok.error(), lexer.file());
  }
  return ret;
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

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_line(DiagnosticTable &diag, core::symbol::Entry *symbol) {
  // This line gets its own location counter, and a macro expanded from it does not share the line's.
  Restore restore{_location_counter, std::exchange(_location_counter, nullptr)};
  auto &tokens = active_tokens();
  pepp::tc::MachineIR *ret = nullptr;
  if (auto dot = parse_directive(symbol); dot) ret = dot;
  else if (auto instruction = parse_instruction(diag); instruction) ret = instruction;
  else return nullptr;

  if (auto comment = match(tokens, lex::TokenCategory::Comment); comment)
    ret->insert<Comment>(_ctx.arena(), _ctx.arena().copy_text(comment->text));

  // Avoid re-attaching existing symbol declaration (e.g., .EQUATE in parse_directive).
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
  skip_to_line_end(tokens, true);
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
      constants_of(*_symtab, options.default_type));
  if (!expression) throw error(expression.error());
  return *std::move(expression);
}

pepp::tc::asmb::Operand pepp::tc::asmb::Parser::lower(const expr::Parsed &expression) {
  const auto operand = asmb::lower(_ctx.arena(), expression, *_symtab, _options.expressions.default_type,
                                   _options.expressions.operators, address_size());
  if (!operand) throw error(operand.error());
  return *operand;
}

pepp::tc::asmb::String pepp::tc::asmb::Parser::decode_string(std::string_view text) {
  return string_operand(_ctx.arena(), text, _options.lexer.numeric_escapes);
}

pepp::tc::asmb::Operand pepp::tc::asmb::Parser::parse_argument() {
  // Must try expression first, otherwise we might lex part of the expression searching for a string constant.
  if (const auto expression = parse_expression(); expression) return lower(*expression);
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
  return arg;
}

pepp::tc::asmb::Operand pepp::tc::asmb::Parser::parse_identifier_argument() {
  const auto arg = parse_argument();
  if (!is_symbol(arg)) throw error(NullaryError::Argument_ExpectedIdentifier);
  return arg;
}

pepp::core::symbol::Entry *pepp::tc::asmb::Parser::entry_of(const Operand &identifier) {
  return _symtab->reference(std::get<SymbolReference>(identifier).target.symbol->name);
}

std::string_view pepp::tc::asmb::Parser::parse_string_argument() {
  const auto string = match(active_tokens(), lex::TokenCategory::StringLiteral);
  if (!string) throw error(NullaryError::Argument_ExpectedString);
  return string->text;
}

std::string pepp::tc::asmb::Parser::location_counter() {
  if (!_location_counter) _location_counter = _symtab->location_counter();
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
  return _ctx.make_line<BlockDirective>(parse_numeric_argument());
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
  const auto numbered = _ctx.files_by_number().find(number);
  if (numbered == _ctx.files_by_number().end()) throw error(NullaryError::Loc_UnassignedFile);
  const u32 line = parse_integer_constant();
  std::optional<u32> column;
  if (active_tokens().peek().category == lex::TokenCategory::IntegerConstant) column = parse_integer_constant();
  // Every line of an expansion has the location of its instantiation.
  if (_inputs.top().instantiation_location) throw error(NullaryError::Loc_InMacro);
  const support::SourceLocation location{active_lexer().file(), matched_interval(active_tokens())};
  _ctx.loc_directives().add(location.file, location.physical_line() + 1, {numbered->second, line});
  return _ctx.make_line<LocDirective>(number, line, column);
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_size() {
  const auto name = parse_identifier_argument();
  if (!match_punct(active_tokens(), lex::Punct::Comma)) throw error(NullaryError::Token_MissingComma);
  const auto size = parse_literal_argument();
  return _ctx.make_line<SizeDirective>(entry_of(name), size);
}

pepp::tc::expr::Value pepp::tc::asmb::Parser::constant_value(const Operand &arg, NullaryError not_constant) {
  const auto value = equate_value(arg, *_symtab, matched_interval(active_tokens()));
  if (!value) throw error(value.error());
  else if (!*value) throw error(not_constant);
  return **value;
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
  auto arg = parse_argument();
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

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_macro_definition() {
  auto &tokens = active_tokens();
  // A macro's name is not a symbol, and may use characters which expressions cannot (e.g., @TEST).
  auto name = match(tokens, lex::TokenCategory::Identifier);
  if (!name) throw error(NullaryError::Argument_ExpectedIdentifier);
  Tokens::Mark parameters(tokens);
  skip_to_line_end(tokens, false);
  auto *definition = _ctx.make_line<InlineMacroDefinition>(
      _ctx.arena().copy_text(name->text),
      _ctx.arena().copy_texts(split_arguments(tokens.matched_after(parameters.token_index()), active_lexer())));
  _macro_capture.begin(definition);
  return definition;
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::parse_macro_instantiation(DiagnosticTable &diag, const std::string &macro,
                                                                       std::string_view written_name,
                                                                       Tokens::TokenIndex arguments_start,
                                                                       const std::optional<ParseError> &operand_error) {
  const auto args = split_arguments_after(arguments_start);
  // A name may have one definition per number of parameters.
  const auto definition = _macros->find(macro, args.size());
  if (!definition && operand_error) throw *operand_error;
  else if (!definition) throw error(UnaryError::Macro_WrongArgumentCount, written_name);

  // Collect the expansion's diagnostics apart, so that the instruction's error can replace them.
  DiagnosticTable expansion;
  auto *ret = expand(operand_error ? expansion : diag, definition.get(), args);
  // Both parses failed, so report the instruction's error.
  if (expansion.count(Severity::Error) > 0) throw *operand_error;
  diag.merge(std::move(expansion));
  return ret;
}

pepp::tc::MachineIR *pepp::tc::asmb::Parser::expand(DiagnosticTable &diag, const MacroDefinition *definition,
                                                    std::span<const std::string> args) {
  if (_inputs.size() > max_expansion_depth) throw error(NullaryError::Macro_ExcessiveRecursion);
  const auto instantiation_location = diagnostic_location();
  auto replacements = _counters.counters_for(definition->name);
  for (std::size_t it = 0; it < definition->parameters.size(); it++) {
    const auto &parameter = definition->parameters[it];
    replacements["\\" + parameter.name] = it < args.size() ? args[it] : parameter.default_value.value_or("");
  }

  const auto body =
      _ctx.arena().copy_text(bits::rtrimmed_view(replace_macro_arguments(definition->body, replacements)));
  // Pass no file, since positions in the body do not index the source. flatten_macros() replaces each line's location.
  _inputs.emplace(support::SeekableData{body}, _options.lexer, support::SourceFileID{}, instantiation_location);

  auto *ret = _ctx.make_line<MacroInstantiation>(definition, _ctx.arena().copy_texts(args));
  using namespace bits;
  if (!definition->expansion_comments) ret->line_flags |= MachineIR::Flags::ExpansionCommentsSuppressed;
  std::vector<MachineIR *> lines;
  parse_statements(diag, &lines);
  ret->lines = _ctx.arena().copy_array<MachineIR *>(lines);
  if (!definition->list_conditionals)
    for (const auto &line : ret->lines)
      if (line->type() == ConditionalDirective::TYPE) line->line_flags |= MachineIR::Flags::HiddenFromListing;
  _inputs.pop();
  return ret;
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

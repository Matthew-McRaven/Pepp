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
#include "core/langs/c/pp/error.hpp"
#include "core/macros.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {

std::string to_string(PPNullaryError err) {
  switch (err) {
  case PPNullaryError::UnterminatedConditional: return "unterminated conditional directive";
  case PPNullaryError::StrayElif: return "stray #elif directive";
  case PPNullaryError::StrayElse: return "stray #else directive";
  case PPNullaryError::StrayEndif: return "stray #endif directive";
  case PPNullaryError::ExpectedIncludeFilename: return "expected filename in #include";
  case PPNullaryError::IncludeDepthExceeded: return "maximum #include nesting depth exceeded";
  case PPNullaryError::ExpectedMacroName: return "expected macro name";
  case PPNullaryError::ExpectedMacroNameAfterUndef: return "expected macro name in #undef";
  case PPNullaryError::DefinedAsMacroName: return "'defined' cannot be used as a macro name";
  case PPNullaryError::MissingSpaceAfterMacroName: return "ISO C99 requires whitespace after the macro name";
  case PPNullaryError::ExpectedMacroNameAfterIfdef: return "expected macro name in #ifdef/#ifndef";
  case PPNullaryError::ExpectedMacroNameAfterElifdef: return "expected macro name in #elifdef/#elifndef";
  case PPNullaryError::ExpectedMacroNameAfterDefined: return "expected macro name after 'defined'";
  case PPNullaryError::ExpectedRParenAfterDefined: return "expected ')' after defined(macro)";
  case PPNullaryError::ExpectedParameterComma: return "expected ',' in macro parameter list";
  case PPNullaryError::ExpectedParameterName: return "expected macro parameter name";
  case PPNullaryError::UnterminatedParameterList: return "unterminated macro parameter list";
  case PPNullaryError::NamedVariadicMacro: return "ISO C does not permit named variadic macros";
  case PPNullaryError::HashWithoutParameter: return "'#' is not followed by a macro parameter";
  case PPNullaryError::PasteAtEdge: return "'##' cannot appear at either end of a macro expansion";
  case PPNullaryError::UnterminatedVaOpt: return "unterminated __VA_OPT__";
  case PPNullaryError::NestedVaOpt: return "__VA_OPT__ may not appear in a __VA_OPT__";
  case PPNullaryError::ExpectedLineNumber: return "expected line number in #line directive";
  case PPNullaryError::InvalidLineNumber: return "invalid line number in #line directive";
  case PPNullaryError::PragmaOperand: return "_Pragma takes a parenthesized string literal";
  case PPNullaryError::ExpectedEmbedFilename: return "expected filename in #embed";
  case PPNullaryError::DefinedInEmbedParameter: return "'defined' in '#embed' parameter";
  case PPNullaryError::NegativeEmbedOperand: return "negative embed parameter operand";
  case PPNullaryError::ExtraTokensInIf: return "extra tokens in #if expression";
  case PPNullaryError::ExpectedColonInIf: return "expected ':' in #if ternary expression";
  case PPNullaryError::ExpectedExpressionInIf: return "expected expression in #if";
  case PPNullaryError::ExpectedRParenInIf: return "expected ')' in #if expression";
  case PPNullaryError::OverflowInIf: return "integer overflow in #if expression";
  case PPNullaryError::DivisionByZeroInIf: return "division by zero in #if expression";
  case PPNullaryError::ModuloByZeroInIf: return "modulo by zero in #if expression";
  }
  PEPP_UNREACHABLE();
}

std::string to_string(PPUnaryError err, std::string_view arg) {
  switch (err) {
  case PPUnaryError::InvalidDirective: return fmt::format("invalid preprocessing directive '#{}'", arg);
  case PPUnaryError::ExtraTokens: return fmt::format("extra tokens at end of '#{}' directive", arg);
  case PPUnaryError::InvalidFilename: return fmt::format("'{}' is not a valid filename", arg);
  case PPUnaryError::HeaderNotFound: return fmt::format("header '{}' not found", arg);
  case PPUnaryError::ResourceNotFound: return fmt::format("resource '{}' not found", arg);
  case PPUnaryError::UnknownEmbedParameter: return fmt::format("unknown embed parameter '{}'", arg);
  case PPUnaryError::DuplicateEmbedParameter: return fmt::format("duplicate embed parameter '{}'", arg);
  case PPUnaryError::CannotOpenSource: return fmt::format("cannot open source file '{}'", arg);
  case PPUnaryError::SourceAlreadyRead: return fmt::format("source '{}' was already read", arg);
  case PPUnaryError::DuplicateParameter: return fmt::format("duplicate macro parameter '{}'", arg);
  case PPUnaryError::MisplacedVariadicIdentifier:
    return fmt::format("{} can only appear in the expansion of a variadic macro", arg);
  case PPUnaryError::MacroRedefined: return fmt::format("'{}' redefined", arg);
  case PPUnaryError::UndefiningMacro: return fmt::format("undefining '{}'", arg);
  case PPUnaryError::UnterminatedInvocation: return fmt::format("unterminated invocation of macro '{}'", arg);
  case PPUnaryError::TooFewArguments: return fmt::format("too few arguments to macro '{}'", arg);
  case PPUnaryError::TooManyArguments: return fmt::format("too many arguments to macro '{}'", arg);
  case PPUnaryError::ExpectedLParenAfter: return fmt::format("expected '(' after {}", arg);
  case PPUnaryError::ExpectedRParenAfterOperand: return fmt::format("expected ')' after {} operand", arg);
  case PPUnaryError::ExpectedIdentifier: return fmt::format("'{}' requires an identifier", arg);
  case PPUnaryError::ExpectedHeaderName: return fmt::format("'{}' requires a header name", arg);
  case PPUnaryError::InvalidIntegerInIf: return fmt::format("invalid integer constant '{}' in #if", arg);
  case PPUnaryError::UnexpectedTokenInIf: return fmt::format("unexpected token '{}' in #if", arg);
  }
  PEPP_UNREACHABLE();
}

std::string to_string(PPBinaryError err, std::string_view lhs, std::string_view rhs) {
  switch (err) {
  case PPBinaryError::InvalidPaste:
    return fmt::format("pasting '{}' and '{}' does not produce a valid token", lhs, rhs);
  }
  PEPP_UNREACHABLE();
}

std::string to_string(const PPErrorCode &code, std::string_view arg, std::string_view second_arg) {
  if (const auto *nullary = std::get_if<PPNullaryError>(&code)) return to_string(*nullary);
  if (const auto *unary = std::get_if<PPUnaryError>(&code)) return to_string(*unary, arg);
  if (const auto *binary = std::get_if<PPBinaryError>(&code)) return to_string(*binary, arg, second_arg);
  return to_string(std::get<LexError>(code), arg);
}

PPError::PPError(SourceSite site, PPNullaryError err) : site(site), code(err) {}

PPError::PPError(SourceSite site, PPUnaryError err, std::string_view arg)
    : site(site), code(err), argument(arg) {}

PPError::PPError(SourceSite site, PPBinaryError err, std::string_view lhs, std::string_view rhs)
    : site(site), code(err), argument(lhs), second_argument(rhs) {}

PPError::PPError(SourceSite site, LexError err, std::string_view text) : site(site), code(err), argument(text) {}

void report_error(CompileContext &ctx, const PPError &error, Severity severity) {
  report_diagnostic(ctx, error.site, severity, error.message());
}

bool report_if_invalid(const Token &tok, CompileContext &ctx) {
  if (tok.has_flag(TokenFlag::Diagnosed)) return true;
  else if (tok.category != lex::TokenCategory::Invalid) return false;
  report_error(ctx, {tok, tok.lex_error(), tok.text});
  return true;
}

} // namespace pepp::tc::c

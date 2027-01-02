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

#include <string>
#include <string_view>
#include <variant>
#include "core/integers.h"
#include "core/langs/c/context.hpp"
#include "core/langs/c/diagnostic.hpp"
#include "core/langs/c/lex/token.hpp"

namespace pepp::tc::c {

// The error takes no arguments.
enum class PPNullaryError : u8 {
  UnterminatedConditional,
  StrayElif,
  StrayElse,
  StrayEndif,
  ExpectedIncludeFilename,
  IncludeDepthExceeded,
  ExpectedMacroName,
  ExpectedMacroNameAfterUndef,
  DefinedAsMacroName,
  MissingSpaceAfterMacroName,
  ExpectedMacroNameAfterIfdef,
  ExpectedMacroNameAfterElifdef,
  ExpectedMacroNameAfterDefined,
  ExpectedRParenAfterDefined,
  ExpectedParameterComma,
  ExpectedParameterName,
  UnterminatedParameterList,
  NamedVariadicMacro,
  HashWithoutParameter,
  PasteAtEdge,
  UnterminatedVaOpt,
  NestedVaOpt,
  ExpectedLineNumber,
  InvalidLineNumber,
  PragmaOperand,
  ExpectedEmbedFilename,
  DefinedInEmbedParameter,
  NegativeEmbedOperand,
  ExtraTokensInIf,
  ExpectedColonInIf,
  ExpectedExpressionInIf,
  ExpectedRParenInIf,
  OverflowInIf,
  DivisionByZeroInIf,
  ModuloByZeroInIf,
};
// The argument is the text causing the error (e.g., a macro name or header path).
enum class PPUnaryError : u8 {
  InvalidDirective,
  ExtraTokens,
  InvalidFilename,
  HeaderNotFound,
  ResourceNotFound,
  UnknownEmbedParameter,
  DuplicateEmbedParameter,
  CannotOpenSource,
  SourceAlreadyRead,
  DuplicateParameter,
  MisplacedVariadicIdentifier,
  MacroRedefined,
  UndefiningMacro,
  UnterminatedInvocation,
  TooFewArguments,
  TooManyArguments,
  ExpectedLParenAfter,
  ExpectedRParenAfterOperand,
  ExpectedIdentifier,
  ExpectedHeaderName,
  InvalidIntegerInIf,
  UnexpectedTokenInIf,
};
// The arguments are the left and right operands as text.
enum class PPBinaryError : u8 { InvalidPaste };
using PPErrorCode = std::variant<PPNullaryError, PPUnaryError, PPBinaryError, LexError>;

std::string to_string(PPNullaryError err);
std::string to_string(PPUnaryError err, std::string_view arg);
std::string to_string(PPBinaryError err, std::string_view lhs, std::string_view rhs);
std::string to_string(const PPErrorCode &code, std::string_view arg, std::string_view second_arg);

// A diagnostic raised while preprocessing.
struct PPError {
  PPError(SourceSite site, PPNullaryError err);
  PPError(SourceSite site, PPUnaryError err, std::string_view arg);
  PPError(SourceSite site, PPBinaryError err, std::string_view lhs, std::string_view rhs);
  PPError(SourceSite site, LexError err, std::string_view text);
  // Returns true if the error has the given code and arguments.
  bool matches(PPErrorCode code, std::string_view arg = {}, std::string_view second_arg = {}) const {
    return this->code == code && argument == arg && second_argument == second_arg;
  }
  std::string message() const { return to_string(code, argument, second_argument); }

  SourceSite site;
  PPErrorCode code;
  std::string argument;
  std::string second_argument;
};

// Report an error to the diagnostics of a compile context.
void report_error(CompileContext &ctx, const PPError &error, Severity severity = Severity::Error);
// Return true after reporting an invalid token or if preprocessing already diagnosed it.
// Call only on tokens that survive preprocessing, since C allows invalid tokens in skipped groups.
bool report_if_invalid(const Token &tok, CompileContext &ctx);

} // namespace pepp::tc::c

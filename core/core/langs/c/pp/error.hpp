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
#include "core/compile/source/location.hpp"
#include "core/integers.h"
#include "core/langs/c/context.hpp"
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
  ExpectedMacroNameAfterIfdef,
  ExpectedMacroNameAfterElifdef,
  ExpectedMacroNameAfterDefined,
  ExpectedRParenAfterDefined,
  ExpectedParameterComma,
  ExpectedParameterName,
  UnterminatedParameterList,
  HashWithoutParameter,
  PasteAtEdge,
  ExpectedLineNumber,
  InvalidLineNumber,
  PragmaOperand,
};
// The argument is the text causing the error (e.g., a macro name or header path).
enum class PPUnaryError : u8 {
  InvalidDirective,
  HeaderNotFound,
  CannotOpenInclude,
  CannotOpenSource,
  SourceAlreadyRead,
  DuplicateParameter,
  UnterminatedInvocation,
  TooFewArguments,
  TooManyArguments,
  ExpectedLParenAfter,
  ExpectedRParenAfterOperand,
  StrayCharacter,
};
// The arguments are the left and right operands as text.
enum class PPBinaryError : u8 { InvalidPaste };
using PPErrorCode = std::variant<PPNullaryError, PPUnaryError, PPBinaryError, LexError>;

std::string to_string(PPNullaryError err);
std::string to_string(PPUnaryError err, std::string_view arg);
std::string to_string(PPBinaryError err, std::string_view lhs, std::string_view rhs);
std::string to_string(const PPErrorCode &code, std::string_view arg, std::string_view second_arg);

// The location of a diagnostic, and the macro expansion its token came from.
struct ErrorSite {
  ErrorSite() = default;
  ErrorSite(support::SourceLocation location, ExpansionID expansion = {}) : location(location), expansion(expansion) {}
  ErrorSite(const Token &tok) : location(tok.location), expansion(tok.expansion) {}
  support::SourceLocation location;
  ExpansionID expansion;
};

// A diagnostic raised while preprocessing.
struct PPError {
  PPError(ErrorSite site, PPNullaryError err);
  PPError(ErrorSite site, PPUnaryError err, std::string_view arg);
  PPError(ErrorSite site, PPBinaryError err, std::string_view lhs, std::string_view rhs);
  PPError(ErrorSite site, LexError err);
  // Returns true if the error has the given code and arguments.
  bool matches(PPErrorCode code, std::string_view arg = {}, std::string_view second_arg = {}) const {
    return this->code == code && argument == arg && second_argument == second_arg;
  }
  std::string message() const { return to_string(code, argument, second_argument); }

  ErrorSite site;
  PPErrorCode code;
  std::string argument;
  std::string second_argument;
};

// Report an error to the diagnostics of a compile context.
void report_error(CompileContext &ctx, const PPError &error, Severity severity = Severity::Error);

} // namespace pepp::tc::c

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
#include "core/langs/expr/error.hpp"
#include "core/macros.hpp"
#include "fmt/format.h"

std::string pepp::tc::expr::to_string(NullaryError err) {
  switch (err) {
  case NullaryError::Syntax_ExpectedOperand: return "expected an operand";
  case NullaryError::Syntax_ExpectedOpenParen: return "expected '('";
  case NullaryError::Syntax_ExpectedCloseParen: return "expected ')'";
  case NullaryError::Syntax_InvalidCharacter: return "invalid character constant";
  case NullaryError::Syntax_MemberAccess: return "member access is not implemented";
  case NullaryError::Syntax_BufferedToken: return "unexpected token before an expression";
  case NullaryError::LocationCounter_Unavailable: return "the location counter is not available";
  case NullaryError::LocationCounter_NoValue: return "the location counter has no value";
  case NullaryError::Evaluation_Empty: return "empty expression";
  case NullaryError::Evaluation_DivisionByZero: return "division by zero";
  case NullaryError::Evaluation_SignedDivisionOverflow: return "signed division overflow";
  case NullaryError::Evaluation_ShiftOutOfRange: return "shift amount out of range";
  case NullaryError::Evaluation_UnknownOperator: return "unknown operator";
  }
  PEPP_UNREACHABLE();
}

std::string pepp::tc::expr::to_string(UnaryError err, std::string_view arg) {
  switch (err) {
  case UnaryError::Function_Unknown: return fmt::format("unknown function {}", arg);
  case UnaryError::Function_NotConstExpr: return fmt::format("{} cannot be evaluated here", arg);
  case UnaryError::Function_WrongArity: return fmt::format("wrong number of arguments to {}", arg);
  case UnaryError::Function_ExpectedSymbol: return fmt::format("{} expects a symbol name", arg);
  case UnaryError::Function_Unavailable: return fmt::format("{} is not available here", arg);
  case UnaryError::Symbol_NoValue: return fmt::format("symbol has no value: {}", arg);
  case UnaryError::Symbol_InvalidForwardReference: return fmt::format("invalid forward reference to {}", arg);
  case UnaryError::Constant_Unknown: return fmt::format("unknown constant {}", arg);
  }
  PEPP_UNREACHABLE();
}

std::string pepp::tc::expr::to_string(const ErrorCode &code, std::string_view arg) {
  if (const auto *nullary = std::get_if<NullaryError>(&code)) return to_string(*nullary);
  return to_string(std::get<UnaryError>(code), arg);
}

pepp::tc::expr::EvaluationError::EvaluationError(std::optional<NodeId> node, NullaryError err)
    : node(node), code(err) {}

pepp::tc::expr::EvaluationError::EvaluationError(std::optional<NodeId> node, UnaryError err, std::string_view arg)
    : node(node), code(err), argument(arg) {}

pepp::tc::expr::Error::Error(support::LocationInterval location, NullaryError err)
    : location(location), code(err) {}

pepp::tc::expr::Error::Error(support::LocationInterval location, UnaryError err, std::string_view arg)
    : location(location), code(err), argument(arg) {}

pepp::tc::expr::Error::Error(support::LocationInterval location, const EvaluationError &err)
    : location(location), code(err.code), argument(err.argument) {}

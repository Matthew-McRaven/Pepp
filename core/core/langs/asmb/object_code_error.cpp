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
#include "core/langs/asmb/object_code_error.hpp"
#include "core/macros.hpp"
#include "fmt/format.h"

std::string pepp::tc::asmb::ObjectCodeError::to_string(NullaryError err) {
  switch (err) {
  case NullaryError::Argument_OddOffset: return "branch and jump offsets must be even";
  case NullaryError::Argument_UnpairedPcrelLo: return "%pcrel_lo must target an auipc using %pcrel_hi";
  case NullaryError::Argument_NotRelocatable: return "this use of a symbol cannot be relocated";
  case NullaryError::Argument_NotSymbolOffset:
    return "operands referencing symbols must be of the form symbol [+ constant]";
  }
  PEPP_UNREACHABLE();
}

std::string pepp::tc::asmb::ObjectCodeError::to_string(UnaryError err, std::string_view arg) {
  switch (err) {
  case UnaryError::Argument_ValueDoesNotFit: return fmt::format("argument does not fit in {}", arg);
  case UnaryError::Argument_AddressDoesNotFit: return fmt::format("a symbol's address does not fit in {}", arg);
  case UnaryError::Expression_Invalid: return fmt::format("invalid expression: {}", arg);
  case UnaryError::Section_FlagsChanged: return fmt::format("modifying flags for existing section {}", arg);
  case UnaryError::Symbol_MultiplyDefined: return fmt::format("multiply defined symbol {}", arg);
  case UnaryError::Symbol_WeakCommon: return fmt::format("symbol {} cannot be both weak and common", arg);
  case UnaryError::Port_LocalLabel: return fmt::format("port {} cannot be a local label", arg);
  case UnaryError::Equate_CommonSymbol: return fmt::format("cannot equate to common symbol {}", arg);
  case UnaryError::Equate_UndefinedSymbol: return fmt::format("cannot equate to undefined symbol {}", arg);
  case UnaryError::Size_UndefinedSymbol: return fmt::format("cannot set the size of undefined symbol {}", arg);
  case UnaryError::Size_NotConstant: return fmt::format("the size of {} is not constant", arg);
  }
  PEPP_UNREACHABLE();
}

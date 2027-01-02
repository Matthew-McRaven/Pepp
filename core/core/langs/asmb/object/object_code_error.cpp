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
#include "core/langs/asmb/object/object_code_error.hpp"
#include "core/macros.hpp"
#include "fmt/format.h"

std::string pepp::tc::asmb::to_string(ObjectCodeError error, std::string_view arg) {
  using enum ObjectCodeError;
  switch (error) {
  case Argument_OddOffset: return "branch and jump offsets must be even";
  case Argument_UnpairedPcrelLo: return "%pcrel_lo must target an auipc using %pcrel_hi";
  case Argument_NotRelocatable: return "this use of a symbol cannot be relocated";
  case Argument_NotSymbolOffset: return "operands referencing symbols must be of the form symbol [+ constant]";
  case Burn_Repeated: return "only one .BURN is allowed";
  case StackTrace_NotImmediate: return "stack trace not possible unless immediate addressing is specified";
  case Org_Backwards: return fmt::format("cannot move location counter backwards ({})", arg);
  case ObjectCode_TooLarge: return fmt::format("object code must fit within {} bytes.", arg);
  case Argument_ValueDoesNotFit: return fmt::format("argument does not fit in {}", arg);
  case Argument_AddressDoesNotFit: return fmt::format("a symbol's address does not fit in {}", arg);
  case Expression_Invalid: return fmt::format("invalid expression: {}", arg);
  case Section_FlagsChanged: return fmt::format("modifying flags for existing section {}", arg);
  case Symbol_MultiplyDefined: return fmt::format("multiply defined symbol {}", arg);
  case Symbol_WeakCommon: return fmt::format("symbol {} cannot be both weak and common", arg);
  case Port_LocalLabel: return fmt::format("port {} cannot be a local label", arg);
  case Equate_CommonSymbol: return fmt::format("cannot equate to common symbol {}", arg);
  case Equate_UndefinedSymbol: return fmt::format("cannot equate to undefined symbol {}", arg);
  case Size_UndefinedSymbol: return fmt::format("cannot set the size of undefined symbol {}", arg);
  case Size_NotConstant: return fmt::format("the size of {} is not constant", arg);
  }
  PEPP_UNREACHABLE();
}

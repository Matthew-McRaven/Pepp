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
#pragma once
#include <string>
#include <string_view>

namespace pepp::tc::asmb {
enum class ObjectCodeError {
  Argument_OddOffset,
  Argument_NotRelocatable,
  Argument_NotSymbolOffset,
  Argument_UnpairedPcrelLo,
  Argument_ValueDoesNotFit,   // The argument is the constraint (e.g., "signed 12 bits").
  Argument_AddressDoesNotFit, // The argument is the constraint. A symbol is address-sized whatever its value.
  Equate_CommonSymbol,        // The argument is the name of the common symbol.
  Equate_UndefinedSymbol,     // The argument is the name of the undefined symbol.
  Expression_Invalid,         // The argument is the reason.
  Section_FlagsChanged,       // The argument is the section's name.
  Symbol_MultiplyDefined,
  Symbol_WeakCommon,
  Port_LocalLabel,      // The argument is the port's name.
  Size_UndefinedSymbol, // The argument is the symbol's name.
  Size_NotConstant,     // The argument is the symbol's name.
  Org_Backwards,        // The argument is the current and target addresses (e.g., "from 0x4 to 0x2").
  ObjectCode_TooLarge,  // The argument is the limit in bytes.
  Burn_Repeated,
  StackTrace_NotImmediate,
};

// Returns the diagnostic's message. Some messages insert the argument.
std::string to_string(ObjectCodeError error, std::string_view arg = {});
} // namespace pepp::tc::asmb

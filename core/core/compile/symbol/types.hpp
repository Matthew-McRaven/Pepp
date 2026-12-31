/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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
#include "core/integers.h"
namespace pepp::core::symbol {
/*!
 * The definition_state of a symbol tracks the number of times a symbol has been
 * defined within a translation unit.
 *
 * Multiply defined symbols should cause assembly or linkage to fail very
 * quickly, as there is no way to recover.
 */
enum class DefinitionState : u8 {
  Undefined, // A symbol that is not defined and referenced 1+ times.
  Single,    // A symbol defined once and referenced 0+ times.
  Multiple,  // A symbol defined 2+ times and referenced 0+ times.
};

// What a symbol stands for. Most entries correspond to an ELF symbol type.
enum class Type : u8 {
  /*! Represent a not-yet-defined symbol's value.
   * Maps to ELF's STT_NOTYPE.*/
  Empty,
  /*! The associated symbol is an address in memory of data.
   * These types arise from symbol declarations like: \code{.s}hi:.WORD
   * 2\endcode Maps to ELF's STT_OBJECT. */
  Object,
  /*! The associated symbol represents an address in memory of code.
   * These types arise from symbol declarations like: \code{.s}hi:NOP\endcode
   * Maps to ELF's STT_FUNC. */
  Code,
  /*! The associated symbol represents a numeric value or string in memory.
   * These types arise from symbol declarations like: \code{.asm}hi:.EQUATE
   * 10\endcode Maps to ELF's STT_OBJECT in section SHN_ABS.*/
  Constant,
  /*! Data which the linker merges by name across files. Maps to ELF's STT_OBJECT in section SHN_COMMON.*/
  Common,
  /*! This symbol is an alias for another symbol.*/
  Alias,
  /*! The address of a line whose expressions use the location counter (`.`).
   * Internal to the assembler, so it is never exported to ELF or listed.*/
  LocationCounter,
};

// Decides if other translation units see a symbol, following the bindings of ELF.
enum class Binding : u8 {
  Local,  // Local definitons allows a symbol to be declared in every translation unit.
  Global, // Requires a symbol be defined in only one translation unit.
  Weak    // A global definition that may be overridden by a Global
};
enum class Visibility : u8 {
  Default,
  Internal,  // Neither visible nor referenced outside of the defining module.
  Hidden,    // Resolved normally at static link, and either made local or dropped from shared objects.
  Protected, // References within the defining module will always bind to the local definition.
};

} // namespace pepp::core::symbol

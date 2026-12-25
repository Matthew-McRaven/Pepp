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
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "core/compile/source/location.hpp"
#include "core/langs/asmb/ir_program.hpp"

namespace pepp::tc {
class AsmbContext;
class MacroRegistry;
struct InlineMacroDefinition;
namespace lex {
struct AsmbToken;
class AsmbLexer;
} // namespace lex
} // namespace pepp::tc

namespace pepp::tc::parser {

// Split a token list into the source text of each comma-separated argument (e.g., `.MACRO name a, b` or `name 1, 2`).
std::vector<std::string> split_arguments(std::span<lex::AsmbToken *const> tokens, const lex::AsmbLexer &lexer);

// Reads the body of a .MACRO definition directly from the lexer, then registers the macro.
class MacroCapture {
public:
  struct Error {
    enum class Kind { MissingNewline, Unterminated, Redefinition } kind;
    support::LocationInterval location;
    std::string macro;
  };
  // A .MACRO line was parsed, and its body follows.
  void begin(InlineMacroDefinition *definition);
  bool capturing() const { return _definition != nullptr; }
  // Read up to the .ENDM matching the .MACRO (a nested definition is part of the body) and the newline after it. Then
  // copy the definition's body and source into the context's arena, and insert the macro into the registry.
  std::expected<void, Error> capture(lex::AsmbLexer &lexer, AsmbContext &ctx);

private:
  InlineMacroDefinition *_definition = nullptr;
};

// Formats a listing's four columns, for comments around each expanded macro.
struct MacroComments {
  std::function<std::string(const std::string &, const std::string &, const std::string &, const std::string &)> columns;
  char comment_leader;
  std::string_view argument_separator;
  bool list_definition = false;
};
// Replace each macro instantiation with its lines, and drop macro definitions unless listing them is requested. An
// instantiation's symbol goes on its own line before its lines. Function nodes must hold no macros.
IRProgram flatten_macros(AsmbContext &ctx, std::span<MachineIR *const> program,
                         std::optional<MacroComments> comments = std::nullopt);
// Replace each function node with its lines.
IRProgram flatten_functions(std::span<MachineIR *const> program);
// Return each .MACRO in an unflattened program, in source order. After flattening, a definition inside an expansion
// has the location of the outermost instantiation.
std::vector<const InlineMacroDefinition *> defined_macros(std::span<MachineIR *const> program);

} // namespace pepp::tc::parser

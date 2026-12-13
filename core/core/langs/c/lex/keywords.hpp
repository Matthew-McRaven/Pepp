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

#include <optional>
#include <string_view>
#include "core/langs/c/ident_table.hpp"
#include "core/langs/c/lex/token_enum.hpp"

namespace pepp::tc::c {

struct CompileOptions;

// Return a keyword only when the active dialect reserves the spelling.
std::optional<Keyword> classify_keyword(std::string_view text, const CompileOptions &options) noexcept;

class KeywordTable {
public:
  explicit KeywordTable(IdentTable &idents);

  std::optional<Keyword> classify(IdentID id, const CompileOptions &options) const noexcept;
  // Seed immediately after an identifier table reset to preserve keyword IDs.
  void seed_identifiers();

private:
  IdentTable &_idents;
};

} // namespace pepp::tc::c

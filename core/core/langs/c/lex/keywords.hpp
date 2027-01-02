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
#include <vector>
#include "core/ds/hashed_string_pool.hpp"
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/pp_ident.hpp"

namespace pepp::tc::c {

struct CompileOptions;

class KeywordTable {
public:
  explicit KeywordTable(bts::HashedStringPool &idents) noexcept : _idents(idents) {}

  // Returns the keyword if the active dialect reserves the identifier.
  std::optional<Keyword> classify(IdentID id, const CompileOptions &options) const;
  // Intern keywords after assigning the preprocessor's fixed IDs.
  void seed_identifiers();

private:
  bts::HashedStringPool &_idents;
  // Indexed by identifier ID. 0 marks a non-keyword, and N selects entry N - 1 of the keyword table.
  std::vector<u8> _keyword_indices;
};

} // namespace pepp::tc::c

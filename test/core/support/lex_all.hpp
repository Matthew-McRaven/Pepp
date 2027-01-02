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

#include <concepts>
#include <cstddef>
#include <type_traits>
#include <vector>
#include "core/compile/lex/lexer_base.hpp"

// Returns tokens through Eof, or up to the cap without Eof. Token text views the input, so the lexer must outlive them.
template <std::derived_from<pepp::tc::lex::LexerBase> Lexer> auto lex_all(Lexer &lexer, std::size_t max_tokens) {
  std::vector<std::remove_pointer_t<decltype(lexer.next_token())>> ret;
  do {
    ret.push_back(*lexer.next_token());
  } while (!ret.back().is_eof() && ret.size() < max_tokens);
  return ret;
}

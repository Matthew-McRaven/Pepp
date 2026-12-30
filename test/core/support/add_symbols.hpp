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

#include <initializer_list>
#include <string_view>
#include "core/formats/elf/packed_access_symbol.hpp"

// Add a copy of the symbol for each name to a table without named symbols. Returns the index of the last copy.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
u32 add_symbols(pepp::bts::PackedSymbolWriter<B, E> &writer, pepp::bts::PackedElfSymbol<B, E> symbol, u16 section,
                std::initializer_list<std::string_view> names) {
  pepp::bts::StringTableBuilder strings;
  symbol.st_shndx = section;
  for (const auto name : names) {
    symbol.st_name = strings.add(name);
    writer.add_symbol(pepp::bts::PackedElfSymbol<B, E>(symbol));
  }
  writer.finalize_names(strings);
  return writer.symbol_count() - 1;
}

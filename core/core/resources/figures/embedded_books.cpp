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

#include "core/resources/figures/embedded_books.hpp"
#include <cstddef>

#if PEPP_HAS_EMBEDDED_BOOKS
extern "C" {
extern const u8 *const pepp_books_tar_zst_data;
extern const std::size_t pepp_books_tar_zst_size;
}
#endif

bits::span<const u8> pepp::embedded_books_tar_zst() noexcept {
#if PEPP_HAS_EMBEDDED_BOOKS
  if (pepp_books_tar_zst_data == nullptr || pepp_books_tar_zst_size == 0) return {};
  return {pepp_books_tar_zst_data, pepp_books_tar_zst_size};
#else
  return {};
#endif
}

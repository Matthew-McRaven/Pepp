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
 *
 * Portions of this file are derived from slimcc under the MIT License.
 *
 * Copyright (c) 2019 Rui Ueyama
 * Copyright (c) 2023-2026 Hsiang-Ying Fu
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#pragma once

#include <cstddef>
#include <string_view>
#include <vector>
#include "core/compile/source/location.hpp"

namespace pepp::bts {
class ObjectArena;
}

namespace pepp::tc::c {

// Source text after newline folding and backslash-newline splicing, with its physical location map.
class SplicedSource {
public:
  SplicedSource() = default;
  // The arena owns the prepared text.
  SplicedSource(std::string_view raw, bts::ObjectArena &text_arena);
  // As above, but view a text that needs no change. The text must outlive the tokens.
  static SplicedSource borrow(std::string_view raw, bts::ObjectArena &text_arena);

  std::string_view text() const noexcept { return _text; }
  // Map half-open byte offsets in text() to physical coordinates.
  support::LocationInterval interval(std::size_t begin, std::size_t end) const noexcept;

private:
  std::size_t row(std::size_t offset) const noexcept;
  support::Location location(std::size_t row, std::size_t offset) const noexcept;

  std::string_view _text;
  std::vector<std::size_t> _row_starts{0};
};

} // namespace pepp::tc::c

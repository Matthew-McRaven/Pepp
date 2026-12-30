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
#include <memory>
#include <optional>
#include <string>
#include "core/compile/source/source_table.hpp"
#include "core/langs/c/pp/span_cursor.hpp"

namespace pepp::tc::c {

class CompileContext;

struct HeaderName {
  std::string path;
  bool is_angled;
};

struct ResolvedHeader {
  std::string path;
  // Index into include_dirs when the search path supplied the header.
  std::optional<std::size_t> search_index;
  std::shared_ptr<const std::string> contents;
};

// Advance the cursor only past a complete header name. White space in an angled name becomes one space (C23 6.10.2p4).
std::optional<HeaderName> read_header_name(SpanCursor &cursor);
// Use the supplied file for quoted lookup (C23 6.10.2p3) and the current search index for #include_next.
std::optional<ResolvedHeader> resolve_header(const CompileContext &ctx, const HeaderName &header, bool is_next,
                                             support::SourceFileID includer, bool is_main_file,
                                             std::optional<std::size_t> search_index);

} // namespace pepp::tc::c

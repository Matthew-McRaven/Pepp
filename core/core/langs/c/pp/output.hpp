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

#include <optional>
#include <string>
#include <string_view>
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/token.hpp"

namespace pepp::tc::c {

// Append the text, adding a \ before each \ and ".
void append_escaped(std::string &out, std::string_view text);
// Quote a string as a C string literal, escaping \ and ".
std::string quote_string(std::string_view text);

// Return true after reporting an invalid token or if preprocessing already diagnosed it.
// Must run after preprocessing, so skipped groups, #error text, and -E output stay silent.
bool report_if_invalid(const Token &tok, CompileContext &ctx);

// Formats preprocessed tokens as C source text, adding #line markers when the caller asks for them.
class PreprocessedWriter {
public:
  PreprocessedWriter(const CompileContext &ctx, bool line_markers) : _ctx(ctx), _line_markers(line_markers) {}

  // Append a token, with any space or line break it needs.
  void add(const Token &tok);
  // Returns the text written so far, ending the last line.
  std::string finish();

private:
  const CompileContext &_ctx;
  bool _line_markers;
  std::string _out;
  u32 _cur_line = 1;
  support::SourceFileID _cur_file;
  bool _at_line_start = true;
  std::optional<Token> _prev;
};

} // namespace pepp::tc::c

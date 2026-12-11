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
#include "core/langs/c/pp/output.hpp"
#include <string_view>
#include "core/math/bitmanip/strings.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

// Returns true if a character may continue an identifier or pp-number, including bytes that start a UCN or a \ escape.
constexpr bool continues_word(char c) noexcept {
  return bits::is_ascii_ident(c) || c == '$' || c == '\\' || static_cast<unsigned char>(c) >= 0x80;
}

// Returns true if printing a token right after the previous one would lex differently (e.g., + then + as ++).
bool would_paste(const Token *prev, const Token *tok) {
  const std::string_view prev_text = prev->text, tok_text = tok->text;
  if (prev_text.empty() || tok_text.empty()) return false;
  const char last_char = prev_text.back(), first_char = tok_text.front();
  const bool is_number = prev->is_category(CCategory::PPNum) || prev->category == TokenCategory::Int ||
                         prev->is_category(CCategory::Float);
  // An identifier may become an encoding prefix, and a number may take a digit separator.
  if (continues_word(last_char) && (continues_word(first_char) || first_char == '"' || first_char == '\''))
    return true;
  if (is_number && (first_char == '.' || ((first_char == '+' || first_char == '-') &&
                                          std::string_view("eEpP").contains(last_char))))
    return true;
  if (prev->category != TokenCategory::Punct) return false;
  if (last_char == '.' && (bits::is_ascii_digit(first_char) || first_char == '.')) return true;
  if (last_char == '/' && (first_char == '/' || first_char == '*')) return true;
  std::string joined(prev_text);
  joined.append(tok_text.substr(0, 2));
  const auto match = match_punct(joined, true);
  return match && match->second > prev_text.size();
}

} // namespace

std::string quote_string(std::string_view text) {
  std::string out;
  out.reserve(text.size() + 2);
  out.push_back('"');
  for (char c : text) {
    if (c == '\\' || c == '"') out.push_back('\\');
    out.push_back(c);
  }
  out.push_back('"');
  return out;
}

void report_invalid_tokens(const Token *head, CompileContext &ctx) {
  for (const Token *t = head; t && t->category != TokenCategory::Eof; t = t->next) {
    if (t->category == TokenCategory::Invalid)
      ctx.report(t->location, Severity::Error, std::string(to_string(t->lex_error())));
    else if (t->is_punct(Punct::Other))
      ctx.report(t->location, Severity::Error, fmt::format("stray '{}' in program", t->text));
  }
}

std::string format_preprocessed(const Token *head, const CompileContext &ctx, bool line_markers) {
  std::string out;
  u32 cur_line = 1;
  support::SourceFileID cur_file;
  bool at_line_start = true;
  const Token *prev = nullptr;

  for (const Token *tok = head; tok && tok->category != TokenCategory::Eof; tok = tok->next) {
    const auto tok_file = tok->display_file ? tok->display_file : tok->location.file;
    if (line_markers && tok->at_bol() && (tok_file != cur_file || tok->display_line != cur_line)) {
      if (!at_line_start) out.push_back('\n');
      const std::string_view fname = tok_file ? ctx.sources().name(tok_file) : "<stdin>";
      out.append(fmt::format("# {} {}\n", tok->display_line, quote_string(fname)));
      cur_file = tok_file;
      cur_line = tok->display_line;
      at_line_start = true;
    } else if (tok->at_bol() && !at_line_start) {
      out.push_back('\n');
      ++cur_line;
      at_line_start = true;
    }
    if (tok->has_space() || (!at_line_start && would_paste(prev, tok))) out.push_back(' ');

    out.append(tok->text);
    at_line_start = false;
    prev = tok;
  }

  if (!at_line_start) out.push_back('\n');
  return out;
}

} // namespace pepp::tc::c

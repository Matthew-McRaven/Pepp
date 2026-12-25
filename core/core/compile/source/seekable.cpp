/*
 * /Copyright (c) 2026. Stanley Warford, Matthew McRaven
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

#include <optional>
#include "./seekable.hpp"

pepp::tc::support::SeekableData::SeekableData() : _data("\n") {}

pepp::tc::support::SeekableData::SeekableData(std::string_view d, support::Location loc)
    : _data(d), _origin(loc), _end_loc(loc) {}

char pepp::tc::support::SeekableData::peek() {
  if (!input_remains()) return '\0';
  return _data[_end];
}

std::string_view pepp::tc::support::SeekableData::select() const {
  auto count = _end - _start;
  return text().substr(_start, count);
}

std::string_view pepp::tc::support::SeekableData::rest() const { return text().substr(_end); }

bool pepp::tc::support::SeekableData::input_remains() const { return _end < _data.size(); }

void pepp::tc::support::SeekableData::advance(size_t n) {
  _end += n;
  _end_loc.column += n;
}

void pepp::tc::support::SeekableData::skip(size_t n) {
  _start = _end += n;
  _end_loc.column += n;
}

void pepp::tc::support::SeekableData::newline() { _end_loc.row++, _end_loc.column = 0; }

size_t pepp::tc::support::SeekableData::start() const { return _start; }

size_t pepp::tc::support::SeekableData::end() const { return _end; }

std::string_view pepp::tc::support::SeekableData::view_between(size_t start, size_t end) const {
  return text().substr(start, end - start);
}

pepp::tc::support::SeekableData::match pepp::tc::support::SeekableData::matchView(const std::regex &re) {
  auto str = text().substr(_start);

  // match_continuous acts like old Anchored.
  std::match_results<std::string_view::const_iterator> m;
  std::regex_search(str.begin(), str.end(), m, re, std::regex_constants::match_continuous);
  return m;
}

pepp::tc::support::Location pepp::tc::support::SeekableData::location() const { return _end_loc; }

namespace {
// Returns the offset of a location in the text, or nullopt if it precedes the text or lies past its end.
std::optional<size_t> offset_of(std::string_view text, pepp::tc::support::Location origin,
                                pepp::tc::support::Location location) {
  if (location.row < origin.row || (location.row == origin.row && location.column < origin.column)) return std::nullopt;
  size_t row_start = 0;
  for (auto row = origin.row; row < location.row; ++row) {
    const auto newline = text.find('\n', row_start);
    if (newline == text.npos) return std::nullopt;
    row_start = newline + 1;
  }
  const size_t column = location.row == origin.row ? location.column - origin.column : location.column;
  return row_start + column <= text.size() ? std::optional(row_start + column) : std::nullopt;
}
} // namespace

std::string_view pepp::tc::support::SeekableData::view(support::LocationInterval interval) const {
  const auto lower = offset_of(_data, _origin, interval.lower());
  const auto upper = offset_of(_data, _origin, interval.upper());
  if (!lower || !upper || *upper < *lower) return {};
  return view_between(*lower, *upper);
}

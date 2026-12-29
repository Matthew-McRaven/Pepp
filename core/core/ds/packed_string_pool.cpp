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

#include "core/ds/packed_string_pool.hpp"
#include <algorithm>
#include <compare>
#include <cstring>
#include <ranges>
#include <stdexcept>
#include <string>
#include "core/math/bitmanip/span.hpp"

pepp::bts::PooledString::PooledString(uint16_t page, uint16_t offset, uint16_t length)
    : _page(page), _offset(offset), _length(length) {}

bool pepp::bts::PooledString::valid() const { return _page != INVALID_PAGE; }

std::strong_ordering pepp::bts::PooledString::operator<=>(const PooledString &other) const {
  if (auto cmp = _page <=> other._page; cmp != 0) return cmp;
  else if (auto cmp = _offset <=> other._offset; cmp != 0) return cmp;
  return _length <=> other._length;
}

bool pepp::bts::PooledString::operator==(const PooledString &other) const {
  return _page == other._page && _offset == other._offset && _length == other._length;
}

uint16_t pepp::bts::PooledString::page() const { return _page; }

uint16_t pepp::bts::PooledString::offset() const { return _offset; }

uint16_t pepp::bts::PooledString::length() const { return _length; }

namespace {
// Helper to compare strings lexicographically in a less verbose manner.
constexpr std::strong_ordering compare_lex(std::string_view lhs, std::string_view rhs) {
  return std::lexicographical_compare_three_way(lhs.begin(), lhs.end(), rhs.begin(), rhs.end());
}
} // namespace

bool pepp::bts::PooledString::Less::operator()(PooledString ident_lhs, PooledString ident_rhs) const {
  if (!context) [[unlikely]]
    throw std::invalid_argument("PooledString::Less context must not be null");
  auto lhs = context->find(ident_lhs), rhs = context->find(ident_rhs);
  if (!lhs) [[unlikely]]
    throw std::invalid_argument("PooledString::Less given bad lhs");
  if (!rhs) [[unlikely]]
    throw std::invalid_argument("PooledString::Less given bad rhs");
  return this->operator()(*lhs, *rhs);
}

bool pepp::bts::PooledString::Less::operator()(PooledString ident_lhs, std::string_view rhs) const {
  if (!context) [[unlikely]]
    throw std::invalid_argument("PooledString::Less context must not be null");
  auto lhs = context->find(ident_lhs);
  if (!lhs) [[unlikely]]
    throw std::invalid_argument("PooledString::Less given bad lhs");
  return this->operator()(*lhs, rhs);
}

bool pepp::bts::PooledString::Less::operator()(std::string_view lhs, PooledString ident_rhs) const {
  if (!context) [[unlikely]]
    throw std::invalid_argument("PooledString::Less context must not be null");
  auto rhs = context->find(ident_rhs);
  if (!rhs) [[unlikely]]
    throw std::invalid_argument("PooledString::Less given bad rhs");
  return this->operator()(lhs, *rhs);
}

bool pepp::bts::PooledString::Less::operator()(std::string_view lhs, std::string_view rhs) const {
  if (lhs.size() != rhs.size()) return lhs.size() < rhs.size();
  return compare_lex(lhs, rhs) < 0;
}

bool pepp::bts::PooledString::Less::operator()(std::string_view lhs, NullTerminated rhs) const {
  // rhs is really rhs.str + '\0'.
  const size_t rhs_size = rhs.str.size() + 1;
  if (lhs.size() != rhs_size) return lhs.size() < rhs_size;
  // rhs's real size is 1 less than lhs, so we have to compare the final byte by hand afterwards.
  if (auto cmp = compare_lex(lhs.substr(0, lhs.size() - 1), rhs.str); cmp != 0) return cmp < 0;
  return lhs.back() < '\0';
}

bool pepp::bts::PooledString::Less::operator()(NullTerminated lhs, std::string_view rhs) const {
  const size_t lhs_size = lhs.str.size() + 1;
  if (lhs_size != rhs.size()) return lhs_size < rhs.size();
  // lhs's real size is 1 less than rhs, so we have to compare the final byte by hand afterwards.
  if (auto cmp = compare_lex(lhs.str, rhs.substr(0, rhs.size() - 1)); cmp != 0) return cmp < 0;
  return '\0' < rhs.back();
}

bool pepp::bts::PooledString::Less::operator()(PooledString ident_lhs, NullTerminated rhs) const {
  if (!context) [[unlikely]]
    throw std::invalid_argument("PooledString::Less context must not be null");
  auto lhs = context->find(ident_lhs);
  if (!lhs) [[unlikely]]
    throw std::invalid_argument("PooledString::Less given bad lhs");
  return this->operator()(*lhs, rhs);
}

bool pepp::bts::PooledString::Less::operator()(NullTerminated lhs, PooledString ident_rhs) const {
  if (!context) [[unlikely]]
    throw std::invalid_argument("PooledString::Less context must not be null");
  auto rhs = context->find(ident_rhs);
  if (!rhs) [[unlikely]]
    throw std::invalid_argument("PooledString::Less given bad rhs");
  return this->operator()(lhs, *rhs);
}

bool pepp::bts::PooledString::Equals::operator()(PooledString ident_lhs, PooledString ident_rhs) const {
  // Testing for equality and not < means that we can compare handles directly!
  // This is because we don't need to "sort" the contents of the strings.
  return ident_lhs == ident_rhs;
}

bool pepp::bts::PooledString::Equals::operator()(PooledString ident_lhs, std::string_view rhs) const {
  if (!context) [[unlikely]]
    throw std::invalid_argument("PooledString::Equals context must not be null");
  auto lhs = context->find(ident_lhs);
  if (!lhs) return false;
  return operator()(*lhs, rhs);
}

bool pepp::bts::PooledString::Equals::operator()(std::string_view lhs, PooledString ident_rhs) const {
  if (!context) [[unlikely]]
    throw std::invalid_argument("PooledString::Equals context must not be null");
  auto rhs = context->find(ident_rhs);
  if (!rhs) return false;
  return this->operator()(lhs, *rhs);
}

bool pepp::bts::PooledString::Equals::operator()(std::string_view lhs, std::string_view rhs) const {
  if (lhs.size() != rhs.size()) return false;
  return std::equal(lhs.begin(), lhs.end(), rhs.begin(), rhs.end());
}

size_t pepp::bts::PooledString::Hash::operator()(const PooledString &id) const {
  auto str = context->find(id);
  if (!str) return 0;
  return std::hash<std::string_view>()(*str);
}

size_t pepp::bts::PooledString::Hash::operator()(const std::string_view str) const {
  if (str.empty()) return 0;
  return std::hash<std::string_view>()(str);
}
size_t pepp::bts::PooledString::Hash::operator()(const std::string &str) const {
  if (str.empty()) return 0;
  return std::hash<std::string_view>()(str);
}

pepp::bts::PackedStringPool::PackedStringPool() : _identifiers(PooledString::Less{this}) {}

pepp::bts::PackedStringPool::PackedStringPool(null_entry_t) : PackedStringPool() { allocate(std::string_view{}, true); }

pepp::bts::PackedStringPool pepp::bts::PackedStringPool::with_null_entry() {
  // Must stay a prvalue, otherwise _identifiers holds a dangling pointer. This depends on copy elision.
  return PackedStringPool(null_entry_t{});
}

std::optional<pepp::bts::PooledString> pepp::bts::PackedStringPool::find(std::string_view str) const {
  auto item = _identifiers.find(str);
  if (item == _identifiers.end()) return std::nullopt;
  return *item;
}

std::optional<pepp::bts::PooledString> pepp::bts::PackedStringPool::find(NullTerminated str) const {
  auto item = _identifiers.find(str);
  if (item == _identifiers.end()) return std::nullopt;
  return *item;
}

std::optional<std::string_view> pepp::bts::PackedStringPool::find(const PooledString &id) const {
  if (!id.valid() || id._page >= _allocator.page_count()) return std::nullopt;
  if (auto &_page = _allocator.page(id._page); id._offset + id._length > _page.capacity()) return std::nullopt;
  else return std::string_view((char *)&_page.data()[id._offset], id._length);
}

bool pepp::bts::PackedStringPool::contains(std::string_view str) const { return _identifiers.contains(str); }

bool pepp::bts::PackedStringPool::contains(const PooledString &id) const { return _identifiers.contains(id); }

size_t pepp::bts::PackedStringPool::count() const { return _identifiers.size(); }

size_t pepp::bts::PackedStringPool::byte_offset(const PooledString &id) const {
  if (!id.valid() || id._page >= _allocator.page_count()) throw std::invalid_argument("Invalid PooledString");
  return _allocator.offset_for_indices({id._page, id._offset});
}

size_t pepp::bts::PackedStringPool::pooled_byte_size() const { return _allocator.size(); }

size_t pepp::bts::PackedStringPool::unpooled_byte_size() const {
  size_t ret = 0;
  for (const auto &ident : _identifiers)
    if (auto str = find(ident); str) ret += str->size();
  return ret;
}

pepp::bts::PooledString pepp::bts::PackedStringPool::longest_container_of(std::string_view target) {
  // `_identifiers` sorts by length, so search backward to find the longest match.
  const auto candidates = std::ranges::subrange(_identifiers.lower_bound(target), _identifiers.end());
  for (const PooledString candidate : candidates | std::views::reverse)
    if (auto str = find(candidate); str && str->find(target) != std::string_view::npos) return candidate;
  return PooledString();
}

pepp::bts::PooledString pepp::bts::PackedStringPool::longest_container_of(NullTerminated target) {
  const auto target_size = target.str.size();
  const auto candidates = std::ranges::subrange(_identifiers.lower_bound(target), _identifiers.end());
  for (const PooledString candidate : candidates | std::views::reverse) {
    auto str = find(candidate);
    // Only test the tail of the candidate string and ignore the possibility of interior nulls.
    // So, candidate string must be at least as long as the target+'\0' and must be null-terminated.
    if (!str || str->size() < target_size + 1 || str->back() != '\0') continue;
    if (str->substr(str->size() - target_size - 1, target_size) == target.str) return candidate;
  }
  return PooledString();
}

pepp::bts::PooledString pepp::bts::PackedStringPool::insert(std::string_view str) {
  if (auto existing = _identifiers.find(str); existing != _identifiers.end()) return *existing;
  else if (auto superstring = longest_container_of(str); superstring.valid()) {
    auto superstring_view = find(superstring);
    auto substr_offset = superstring_view->find(str) + superstring._offset;
    return *_identifiers.insert(PooledString(superstring._page, substr_offset, str.size())).first;
  } else return allocate(str, false);
}

pepp::bts::PooledString pepp::bts::PackedStringPool::insert_null_terminated(std::string_view str) {
  // Avoid allocating a repeated null terminator.
  if (!str.empty() && str.back() == '\0') str.remove_suffix(1);
  const auto key = NullTerminated{str};

  if (auto existing = _identifiers.find(key); existing != _identifiers.end()) return *existing;
  // Check if we are the tail of some longer, null-terminated string.
  else if (auto superstring = longest_container_of(key); superstring.valid()) {
    auto superstring_view = find(superstring);
    auto substr_offset = superstring._offset + (superstring_view->size() - str.size() - 1);
    return *_identifiers.insert(PooledString(superstring._page, substr_offset, str.size() + 1)).first;
  } else return allocate(str, true);
}

std::vector<pepp::bts::Slab<char>>::const_iterator pepp::bts::PackedStringPool::pages_cbegin() const {
  return _allocator.pages_cbegin();
}

std::vector<pepp::bts::Slab<char>>::const_iterator pepp::bts::PackedStringPool::pages_cend() const {
  return _allocator.pages_cend();
}

using PooledStringSet = pepp::bts::PackedStringPool::PooledStringSet;
PooledStringSet::const_iterator pepp::bts::PackedStringPool::identifiers_cbegin() const {
  return _identifiers.cbegin();
}

PooledStringSet::const_iterator pepp::bts::PackedStringPool::identifiers_cend() const { return _identifiers.cend(); }

pepp::bts::PooledString pepp::bts::PackedStringPool::allocate(std::string_view str, bool terminate) {
  // Include null-terminator in stored length so that calculation of pooled size works as expected.
  const size_t stored_length = str.size() + (terminate ? 1 : 0);
  if (stored_length >= Slab<char>::MAX_PAGE_SIZE) throw std::invalid_argument("String too long to allocate");
  // Use pad=1, fill=0 to ensure that the string is null-terminated without having to create a temporary.
  auto global_index = terminate
                          ? _allocator.insert(bits::span<const char>{str.data(), str.size()}, 0, 1, 0)
                          : _allocator.insert(bits::span<const char>{str.data(), str.size()});

  return *_identifiers
              .insert(PooledString(static_cast<uint16_t>(global_index.indices.index),
                                   static_cast<uint16_t>(global_index.indices.offset),
                                   static_cast<uint16_t>(stored_length)))
              .first;
}

/*
QString pepp::core::AnnotatedPage::to_string() const {
  QStringList lines;
  for (const auto &id : identifiers) {
    QStringView str_view = QStringView(&page->data()[id.offset()], id.length());
    lines.push_back(
        QStringLiteral("    [%1,%2]: %3").arg(id.offset(), 4).arg(id.offset() + id.length(), 4).arg(str_view));
  }
  return lines.join('\n');
}

std::vector<pepp::core::AnnotatedPage> pepp::core::annotated_pages(const PackedStringPool &pool) {
  std::vector<AnnotatedPage> ret;
  for (auto it = pool.pages_cbegin(); it != pool.pages_cend(); ++it) ret.push_back(AnnotatedPage{&*it, {}});
  for (auto it = pool.identifiers_cbegin(); it != pool.identifiers_cend(); ++it)
    if (it->page() < ret.size()) ret[it->page()].identifiers.push_back(*it);
  for (auto &page : ret)
    // Sort identifiers by offset rather than by length, which is how they were ordered in the above set.
    std::sort(page.identifiers.begin(), page.identifiers.end(), [](const PooledString &a, const PooledString &b) {
      using namespace sim::api2::memory;
      Interval<int16_t> a_range(a.offset(), a.offset() + a.length());
      Interval<int16_t> b_range(b.offset(), b.offset() + b.length());
      // If one string is contained by the other, sort the longer string first. Then sort by start address.
      if (contains(b_range, a_range)) return false;
      else if (contains(a_range, b_range)) return true;
      else return a_range < b_range;
    });
  return ret;
}*/

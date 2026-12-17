#include "text.hpp"
#include <algorithm>
#include "core/math/bitmanip/copy.hpp"
#include "core/math/bitmanip/strings.hpp"
#include "fmt/format.h"

pepp::ast::String::String() = default;

pepp::ast::String::String(std::string value) {
  auto start = value.begin();
  bool okay = true;
  uint8_t temp = 0;
  while (start != value.end()) {
    okay &= bits::charactersToByte(start, value.end(), temp);
    _bytes.push_back(temp);
  }
  _size = _bytes.size();

  if (!okay) {
    static const char *const e = "Invalid escape sequence in string";
    std::cerr << e;
    throw std::logic_error(e);
  }
}

pepp::ast::String::String(const String &other) : _size(other._size), _bytes(other._bytes) {}

pepp::ast::String::String(String &&other) noexcept { swap(*this, other); }

[[nodiscard]]
u32 pepp::ast::serialize_text(std::string_view bytes, bits::span<u8> dest, u32 max_size) noexcept {
  using size_type = bits::span<const u8>::size_type;
  const auto size = std::min<size_type>(max_size, bytes.size());
  std::span<const u8> src(reinterpret_cast<const u8 *>(bytes.data()), size);
  bits::memcpy(dest.first(size), src);
  return size;
}

std::string pepp::ast::escaped(std::string_view bytes) {
  std::string out;
  for (auto byte : bytes) bits::byteToEscaped(byte, std::back_inserter(out));
  return out;
}

[[nodiscard]]
u32 pepp::ast::String::serialize(bits::span<u8> dest, bits::Order, u32 max_size) const noexcept {
  return serialize_text(std::string_view(_bytes.data(), _size), dest, max_size);
}

std::string pepp::ast::String::string() const { return fmt::format("\"{}\"", raw_string()); }

std::string pepp::ast::String::raw_string() const { return escaped(std::string_view(_bytes.data(), _size)); }

pepp::ast::Character::Character() = default;

pepp::ast::Character::Character(char value) : _value(value) {}

pepp::ast::Character::Character(const Character &other) : _value(other._value) {}

pepp::ast::Character::Character(Character &&other) noexcept { swap(*this, other); }

[[nodiscard]]
u32 pepp::ast::serialize_character(char value, bits::span<u8> dest, bits::Order destEndian, u32 max_size) noexcept {
  using size_type = bits::span<const u8>::size_type;
  auto out = dest.first(std::min<size_type>(max_size, dest.size()));
  std::ranges::fill(out, 0);
  const auto byte = static_cast<u8>(value);
  bits::memcpy_endian(out, destEndian, bits::span<const u8>{&byte, 1}, bits::hostOrder());
  return static_cast<u32>(out.size());
}

[[nodiscard]]
u32 pepp::ast::Character::serialize(bits::span<u8> dest, bits::Order destEndian, u32 max_size) const noexcept {
  return serialize_character(_value, dest, destEndian, max_size);
}

std::string pepp::ast::Character::string() const { return fmt::format("'{}'", raw_string()); }

std::string pepp::ast::Character::raw_string() const { return escaped(std::string_view(&_value, 1)); }

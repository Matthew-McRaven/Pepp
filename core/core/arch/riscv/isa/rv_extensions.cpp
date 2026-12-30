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

#include "core/arch/riscv/isa/rv_extensions.hpp"
#include <algorithm>
#include <array>
#include <fmt/format.h>
#include <utility>
#include "core/math/bitmanip/strings.hpp"

namespace riscv {
namespace {
using namespace bits;
using enum IsaStringErrorCode;

// Versions come from riscv-ext.def in GCC b7da91af0cd.
constexpr auto extension_table = std::to_array<ExtensionInfo>({
    {Extensions::I, "i", 2, 1},
});

// Consumes and returns a name. Names starting with s, x or z end at '_', and the rest are one letter.
std::string_view read_name(std::string_view &text) {
  const bool multiple_letters = std::string_view("sxz").contains(text.front());
  const auto name = text.substr(0, multiple_letters ? text.find('_') : 1);
  text.remove_prefix(name.size());
  return name;
}

// Consumes and returns the version starting the text (e.g., 2p1), if any. Takes a 'p' only before a digit.
std::string_view read_version(std::string_view &text) {
  const std::string_view start = text;
  text.remove_prefix(digits_length(text, Radix::Decimal));
  if (text.size() < start.size() && text.size() > 1 && text[0] == 'p' && is_ascii_digit(text[1])) {
    text.remove_prefix(1);
    text.remove_prefix(digits_length(text, Radix::Decimal));
  }
  return start.substr(0, start.size() - text.size());
}

bool is_supported_version(const ExtensionInfo &info, std::string_view version) {
  return version.empty() || version == fmt::format("{}p{}", info.major, info.minor) ||
         (info.minor == 0 && version == fmt::to_string(info.major));
}
} // namespace

std::span<const ExtensionInfo> supported_extensions() { return extension_table; }

std::string to_string(const IsaStringError &error) {
  const auto &name = error.extension;
  switch (error.code) {
  case MissingPrefix: return "ISA string must begin with rv32 or rv64";
  case UnsupportedXlen: return "ABI requires '-march=rv32'";
  case MissingBase: return "first ISA subset must be 'e', 'i' or 'g'";
  case MisplacedBase: return "i, e or g must be the first extension";
  case UnsupportedVersion: {
    auto version = error.version;
    std::ranges::replace(version, 'p', '.');
    return fmt::format("unsupported version number {} for extension '{}'", version, name);
  }
  case UnsupportedExtension:
    switch (name.size() == 1 ? '\0' : name.front()) {
    case 's':
      return fmt::format("extension '{}' starts with 's' but is unsupported standard supervisor extension", name);
    case 'x': return fmt::format("extension '{}' starts with 'x' but is unsupported non-standard extension", name);
    case 'z': return fmt::format("extension '{}' starts with 'z' but is unsupported standard extension", name);
    default: return fmt::format("extension '{}' is unsupported standard single letter extension", name);
    }
  }
  std::unreachable();
}

std::expected<Extensions, IsaStringError> parse_isa_string(std::string_view text) {
  static constexpr std::string_view prefix = "rv32", bases = "eig";
  if (text.starts_with("rv64")) return std::unexpected(IsaStringError{UnsupportedXlen});
  else if (!text.starts_with(prefix)) return std::unexpected(IsaStringError{MissingPrefix});
  text.remove_prefix(prefix.size());
  if (text.empty() || !bases.contains(text.front())) return std::unexpected(IsaStringError{MissingBase});

  auto listed = Extensions::None;
  while (!text.empty()) {
    if (text.front() == '_') {
      text.remove_prefix(1);
      continue;
    } else if (any(listed) && bases.contains(text.front())) return std::unexpected(IsaStringError{MisplacedBase});
    const auto name = read_name(text);
    const auto info = std::ranges::find(extension_table, name, &ExtensionInfo::name);
    if (info == extension_table.end()) return std::unexpected(IsaStringError{UnsupportedExtension, std::string(name)});
    const auto version = read_version(text);
    if (!is_supported_version(*info, version))
      return std::unexpected(IsaStringError{UnsupportedVersion, std::string(name), std::string(version)});
    listed |= info->extension;
  }
  return listed;
}

} // namespace riscv

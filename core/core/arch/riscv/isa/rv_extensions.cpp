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
#include <fmt/ranges.h>
#include <optional>
#include <ranges>
#include <tuple>
#include <utility>
#include "core/text/ascii.hpp"
#include "core/text/numbers.hpp"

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

// Consumes the rv32 before the base, or returns the error.
std::expected<void, IsaStringError> read_xlen(std::string_view &text) {
  static constexpr std::string_view prefix = "rv32";
  if (text.starts_with("rv64")) return std::unexpected(IsaStringError{UnsupportedXlen});
  else if (!text.starts_with(prefix)) return std::unexpected(IsaStringError{MissingPrefix});
  text.remove_prefix(prefix.size());
  return {};
}

// Returns nullopt without a name and a version. The major version is the digits before the last 'p' (e.g., zve32f1p0).
std::optional<ExtensionVersion> read_versioned_extension(std::string_view text) {
  const auto point = text.rfind('p');
  if (point == std::string_view::npos) return std::nullopt;
  const auto before = text.substr(0, point);
  const auto name = before.substr(0, before.find_last_not_of("0123456789") + 1);
  const auto major = from_chars_exact<u32>(before.substr(name.size()));
  const auto minor = from_chars_exact<u32>(text.substr(point + 1));
  if (name.empty() || !major || !minor) return std::nullopt;
  return ExtensionVersion{std::string(name), *major, *minor};
}

// Returns the sort key for canonical order (ISA manual, Volume I, "ISA Extension Naming Conventions").
std::tuple<std::size_t, std::size_t, std::string_view> canonical_order(const ExtensionVersion &extension) {
  static constexpr std::string_view letters = "iemafdqlcbkjtpvnh", prefixes = "zsx";
  const std::string_view name = extension.name;
  if (name.size() == 1) return {0, letters.find(name.front()), name};
  const std::size_t category = name.front() == 'z' ? letters.find(name[1]) : 0;
  return {1 + prefixes.find(name.front()), category, name};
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
  case MissingVersion: return fmt::format("extension '{}' lacks a version", name);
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
  static constexpr std::string_view bases = "eig";
  if (const auto xlen = read_xlen(text); !xlen) return std::unexpected(xlen.error());
  else if (text.empty() || !bases.contains(text.front())) return std::unexpected(IsaStringError{MissingBase});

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

std::expected<std::vector<ExtensionVersion>, IsaStringError> parse_normalized_isa_string(std::string_view text) {
  if (const auto xlen = read_xlen(text); !xlen) return std::unexpected(xlen.error());
  std::vector<ExtensionVersion> ret;
  for (const auto part : text | std::views::split('_')) {
    const std::string_view item(part.begin(), part.end());
    auto extension = read_versioned_extension(item);
    if (!extension) return std::unexpected(IsaStringError{MissingVersion, std::string(item)});
    ret.push_back(std::move(*extension));
  }
  return ret;
}

std::string normalized_isa_string(std::vector<ExtensionVersion> extensions) {
  std::ranges::sort(extensions, {}, canonical_order);
  const auto item = [](const ExtensionVersion &extension) {
    return fmt::format("{}{}p{}", extension.name, extension.major, extension.minor);
  };
  return fmt::format("rv32{}", fmt::join(extensions | std::views::transform(item), "_"));
}

std::string normalized_isa_string(Extensions extensions) {
  std::vector<ExtensionVersion> listed;
  for (const auto &info : extension_table)
    if (any(extensions & info.extension)) listed.push_back({std::string(info.name), info.major, info.minor});
  return normalized_isa_string(std::move(listed));
}

void merge_extensions(std::vector<ExtensionVersion> &into, std::span<const ExtensionVersion> extensions) {
  for (const auto &extension : extensions) {
    const auto it = std::ranges::find(into, extension.name, &ExtensionVersion::name);
    if (it == into.end()) into.push_back(extension);
    else if (std::pair(it->major, it->minor) < std::pair(extension.major, extension.minor)) *it = extension;
  }
}

} // namespace riscv

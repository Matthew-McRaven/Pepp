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

#pragma once

#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "core/integers.h"
#include "core/math/bitmanip/enums.hpp"

namespace riscv {

// A set of extensions, including the base I.
enum class Extensions : u32 {
  None = 0,
  I = 1 << 0,
  M = 1 << 1,
  // The multiplications of M. A set with M must also have Zmmul.
  Zmmul = 1 << 2,
};
consteval void is_bitflags(Extensions);

struct ExtensionInfo {
  Extensions extension;
  std::string_view name;
  u8 major, minor;
};

// Returns the extensions accepted by parse_isa_string().
std::span<const ExtensionInfo> supported_extensions();

enum class IsaStringErrorCode : u8 {
  MissingPrefix,
  UnsupportedXlen,
  MissingBase,
  MisplacedBase,
  UnsupportedExtension,
  UnsupportedVersion,
  // Only parse_normalized_isa_string() requires a version.
  MissingVersion,
};

struct IsaStringError {
  IsaStringErrorCode code;
  std::string extension = {};
  // As written (e.g., 2p1).
  std::string version = {};
};
// Returns GCC's message, or LLVM's for an unsupported version, which GCC accepts.
std::string to_string(const IsaStringError &error);

// Returns the extensions listed in an ISA string (e.g., rv32i2p1).
std::expected<Extensions, IsaStringError> parse_isa_string(std::string_view text);

// An extension listed by an object file. Other tools can list extensions unsupported by Pepp.
struct ExtensionVersion {
  std::string name;
  u32 major = 0, minor = 0;
  bool operator==(const ExtensionVersion &) const = default;
};
// Parses the ISA string of an object file, where each extension has a version (e.g., rv32i2p1_m2p0). Accepts any name.
std::expected<std::vector<ExtensionVersion>, IsaStringError> parse_normalized_isa_string(std::string_view text);
// Returns the ISA string of an object file, with the extensions in canonical order.
std::string normalized_isa_string(std::vector<ExtensionVersion> extensions);
std::string normalized_isa_string(Extensions extensions);
// Appends each new extension to the list, and raises the version of each older one.
void merge_extensions(std::vector<ExtensionVersion> &into, std::span<const ExtensionVersion> extensions);

} // namespace riscv

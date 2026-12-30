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
#include "core/link/riscv_file_info.hpp"
#include <algorithm>
#include <array>
#include <fmt/format.h>
#include <map>
#include <optional>
#include <ranges>
#include <string_view>
#include <utility>
#include "core/arch/riscv/isa/rv_extensions.hpp"
#include "core/formats/elf/enums_eheader.hpp"
#include "core/formats/elf/riscv_attributes.hpp"
#include "core/math/bitmanip/enums.hpp"

namespace pepp::link {
namespace {
using namespace bits;
using bts::RISCVAttributeTag;
using enum bts::RISCVFlags;
using bts::RISCVFlags;

void report_incompatible(Diagnostics &diagnostics, const RISCVFileInfo &file, std::string message) {
  diagnostics.add({Severity::Error, LinkCode::IncompatibleABI, ScriptMessage{file.name, {}, std::move(message)}});
}

void report_ignored(Diagnostics &diagnostics, const RISCVFileInfo &file, std::string message) {
  diagnostics.add({Severity::Warning, LinkCode::IgnoredAttribute, ScriptMessage{file.name, {}, std::move(message)}});
}

std::string_view float_abi_name(RISCVFlags flags) {
  switch (flags & EF_RISCV_FLOAT_ABI) {
  case EF_RISCV_FLOAT_ABI_SINGLE: return "single-float";
  case EF_RISCV_FLOAT_ABI_DOUBLE: return "double-float";
  case EF_RISCV_FLOAT_ABI_QUAD: return "quad-float";
  default: return "soft-float";
  }
}

bool is_known_integer_tag(u64 tag) {
  using enum RISCVAttributeTag;
  constexpr std::array tags{StackAlign,       UnalignedAccess, PrivSpec,  PrivSpecMinor,
                            PrivSpecRevision, AtomicABI,       X3RegUsage};
  return std::ranges::contains(tags, static_cast<RISCVAttributeTag>(tag));
}

// The attributes of the files merged so far. The values lack the arch attribute until the last file is merged.
struct MergedAttributes {
  std::map<u64, bts::RISCVAttributeValue> values;
  std::vector<riscv::ExtensionVersion> extensions;
};

void merge_arch(Diagnostics &diagnostics, const RISCVFileInfo &file, std::string_view isa_string,
                MergedAttributes &merged) {
  if (const auto extensions = riscv::parse_normalized_isa_string(isa_string); extensions)
    riscv::merge_extensions(merged.extensions, *extensions);
  else report_incompatible(diagnostics, file, riscv::to_string(extensions.error()));
}

// Merges two unequal values by the RISC-V ELF psABI, or returns nullopt if they are incompatible.
std::optional<u64> merge_values(RISCVAttributeTag tag, u64 a, u64 b) {
  const u64 low = std::min(a, b), high = std::max(a, b);
  constexpr u64 a6c = 1, a6s = 2, a7 = 3;
  switch (tag) {
  case RISCVAttributeTag::UnalignedAccess: return high;
  case RISCVAttributeTag::AtomicABI:
    if (low == 0 || (low == a6s && high == a7)) return high;
    return low == a6c && high == a6s ? std::optional(a6c) : std::nullopt;
  // Unlike the psABI, accept 0 with usage 3 or higher, since a missing tag also means 0.
  case RISCVAttributeTag::X3RegUsage: return low == 0 ? std::optional(high) : std::nullopt;
  default: return std::nullopt;
  }
}

std::string incompatible_message(RISCVAttributeTag tag, u64 value, u64 output) {
  switch (tag) {
  case RISCVAttributeTag::StackAlign:
    return fmt::format("uses a {}-byte stack alignment but the output uses {} bytes", value, output);
  case RISCVAttributeTag::AtomicABI:
    return fmt::format("uses atomic ABI {} but the output uses atomic ABI {}", value, output);
  case RISCVAttributeTag::X3RegUsage:
    return fmt::format("uses x3 for purpose {} but the output uses it for purpose {}", value, output);
  default: return "uses a different version of the privileged specification";
  }
}

void merge_integer_attribute(Diagnostics &diagnostics, const RISCVFileInfo &file, u64 tag, u64 value,
                             MergedAttributes &merged) {
  auto &output = std::get<u64>(merged.values.try_emplace(tag, value).first->second);
  if (output == value) return;
  const auto attribute = static_cast<RISCVAttributeTag>(tag);
  if (const auto result = merge_values(attribute, output, value)) output = *result;
  else report_incompatible(diagnostics, file, incompatible_message(attribute, value, output));
}
} // namespace

u32 merge_e_flags(Diagnostics &diagnostics, std::span<const RISCVFileInfo> files) {
  if (files.empty()) return 0;
  const auto first = static_cast<RISCVFlags>(files.front().e_flags);
  auto ret = first;
  for (const auto &file : files | std::views::drop(1)) {
    const auto flags = static_cast<RISCVFlags>(file.e_flags);
    if ((flags & EF_RISCV_FLOAT_ABI) != (first & EF_RISCV_FLOAT_ABI))
      report_incompatible(
          diagnostics, file,
          fmt::format("cannot link {} modules with {} modules", float_abi_name(flags), float_abi_name(first)));
    if ((flags & EF_RISCV_RVE) != (first & EF_RISCV_RVE))
      report_incompatible(diagnostics, file, "cannot link RVE with other target");
    ret |= flags & (EF_RISCV_RVC | EF_RISCV_TSO);
  }
  return to_underlying(ret);
}

std::map<u64, bts::RISCVAttributeValue> merge_riscv_attributes(Diagnostics &diagnostics,
                                                               std::span<const RISCVFileInfo> files) {
  MergedAttributes merged;
  for (const auto &file : files) {
    if (file.attributes.empty()) continue;
    const auto attributes = bts::read_riscv_attributes(file.attributes);
    if (!attributes) {
      report_ignored(diagnostics, file,
                     fmt::format("ignoring .riscv.attributes: {}", bts::to_string(attributes.error())));
      continue;
    }
    for (const auto &[tag, value] : *attributes) {
      if (tag == to_underlying(RISCVAttributeTag::Arch))
        merge_arch(diagnostics, file, std::get<std::string>(value), merged);
      else if (is_known_integer_tag(tag)) merge_integer_attribute(diagnostics, file, tag, std::get<u64>(value), merged);
      else report_ignored(diagnostics, file, fmt::format("unknown RISCV ABI object attribute {}", tag));
    }
  }
  if (!merged.extensions.empty())
    merged.values.emplace(to_underlying(RISCVAttributeTag::Arch), riscv::normalized_isa_string(merged.extensions));
  return std::move(merged.values);
}

} // namespace pepp::link

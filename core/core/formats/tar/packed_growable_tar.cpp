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

#include "core/formats/tar/packed_tar.hpp"
#include <array>
#include <fmt/format.h>
#include <iterator>
#include <ostream>
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/math/bitmanip/log2.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace {
using namespace pepp::bts;
using enum TarError::Code;

using bits::as_u8_span;
using bits::object_bytes;

// Maximum size representable in 11 octal digits of a ustar header (8 GiB - 1).
constexpr u64 max_ustar_size = 077'777'777'777ULL;
constexpr std::array<u8, 2 * tar_block_size> zero_trailer{};

// Return an unexpected TarError at a byte offset.
std::unexpected<TarError> fail(TarError::Code code, u64 offset) { return std::unexpected(TarError{code, offset}); }

// Append one POSIX.1-2001 PAX record ("<len> <key>=<value>\n") to the buffer.
void append_pax_record(std::string &out, std::string_view key, std::string_view value) {
  const u64 tail = key.size() + value.size() + std::string_view(" =\n").size();
  u64 total = fmt::formatted_size("{}", tail) + tail;
  total = fmt::formatted_size("{}", total) + tail;
  fmt::format_to(std::back_inserter(out), "{} {}={}\n", total, key, value);
}

} // namespace

std::string pepp::bts::PackedGrowableTar::resolve_name(std::string_view name) const {
  if (_base_dir.empty()) return std::string(name);
  std::string_view base(_base_dir);
  while (!base.empty() && base.back() == '/') base.remove_suffix(1);
  while (!name.empty() && name.front() == '/') name.remove_prefix(1);
  if (base.empty()) return std::string(name);
  else if (name.empty()) return std::string(base);
  else return fmt::format("{}/{}", base, name);
}

std::expected<u32, pepp::bts::TarError> pepp::bts::PackedGrowableTar::add_entry(std::string_view name,
                                                                                TarEntryType type,
                                                                                std::shared_ptr<const AStorage> data,
                                                                                u32 mode) {
  if (name.contains('\0')) return fail(NameHasNul, 0);
  const std::string entry_path = resolve_name(name);
  if (entry_path.empty()) return fail(EmptyName, 0);
  else if (type == TarEntryType::Regular && !data) return fail(NullData, 0);
  const u32 index = static_cast<u32>(_entries.size());
  _entries.push_back(Entry{entry_path, type, mode, std::move(data), {}, {}, {}});
  return index;
}

std::expected<u32, pepp::bts::TarError>
pepp::bts::PackedGrowableTar::add_file(std::string_view name, std::shared_ptr<const AStorage> data, u32 mode) {
  return add_entry(name, TarEntryType::Regular, std::move(data), mode);
}

std::expected<u32, pepp::bts::TarError> pepp::bts::PackedGrowableTar::add_directory(std::string_view name, u32 mode) {
  return add_entry(name, TarEntryType::Directory, nullptr, mode);
}

std::expected<std::vector<pepp::bts::LayoutItem>, pepp::bts::TarError>
pepp::bts::PackedGrowableTar::calculate_layout() {
  std::vector<LayoutItem> ret;
  u64 at = 0;

  for (auto &entry : _entries) {
    const u64 data_size = entry.data ? entry.data->size() : 0;
    const bool needs_pax_path = entry.name.size() > sizeof(PackedTarHeader::name);
    const bool needs_pax_size = data_size > max_ustar_size;

    entry.pax_payload.clear();
    if (needs_pax_path) append_pax_record(entry.pax_payload, "path", entry.name);
    if (needs_pax_size) append_pax_record(entry.pax_payload, "size", fmt::format("{}", data_size));

    if (!entry.pax_payload.empty()) {
      entry.pax_header = PackedTarHeader("/", entry.pax_payload.size(), TarEntryType::PaxExtended, 0644);
      ret.push_back({at, object_bytes(entry.pax_header)});
      at += tar_block_size;
      ret.push_back({at, as_u8_span(entry.pax_payload)});
      at += bits::align_up<u64>(entry.pax_payload.size(), tar_block_size);
    }

    const std::string_view header_name = needs_pax_path ? std::string_view{} : std::string_view{entry.name};
    const u64 header_size = needs_pax_size ? 0 : data_size;
    entry.header = PackedTarHeader(header_name, header_size, entry.type, entry.mode);
    ret.push_back({at, object_bytes(entry.header)});
    at += tar_block_size;

    if (entry.data && data_size > 0) {
      entry.data->calculate_layout(ret, at);
      at += bits::align_up(data_size, tar_block_size);
    }
  }

  ret.push_back({at, zero_trailer});
  return ret;
}

std::expected<std::vector<u8>, pepp::bts::TarError> pepp::bts::tar_bytes(PackedGrowableTar &tar) {
  const auto layout = tar.calculate_layout();
  if (!layout) return std::unexpected(layout.error());
  std::vector<u8> ret(size_for_layout(*layout), 0);
  write(ret, *layout);
  return ret;
}

std::expected<void, pepp::bts::TarError> pepp::bts::write_tar(PackedGrowableTar &tar, std::ostream &out) {
  auto layout = tar.calculate_layout();
  if (!layout) return std::unexpected(layout.error());
  write(out, std::move(*layout));
  return {};
}

std::expected<pepp::bts::PackedInputTar, pepp::bts::TarError> pepp::bts::to_input_tar(PackedGrowableTar &tar) {
  const auto layout = tar.calculate_layout();
  if (!layout) return std::unexpected(layout.error());
  std::vector<char> bytes(size_for_layout(*layout), 0);
  write(std::span<u8>(reinterpret_cast<u8 *>(bytes.data()), bytes.size()), *layout);
  return PackedInputTar::open(std::make_shared<BufferSource>(std::move(bytes)));
}

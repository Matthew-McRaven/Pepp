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
#include <algorithm>
#include <charconv>
#include <cstring>
#include <fmt/format.h>
#include <stdexcept>
#include "core/formats/elf/packed_elf.hpp"
#include "core/math/bitmanip/enums.hpp"
#include "core/math/bitmanip/log2.hpp"
#include "core/math/bitmanip/span.hpp"
#include "core/text/ascii.hpp"
#include "core/text/numbers.hpp"

namespace {
using namespace pepp::bts;
using enum TarError::Code;

using bits::as_string_view;

// Return an unexpected TarError at a byte offset.
std::unexpected<TarError> fail(TarError::Code code, u64 offset) { return std::unexpected(TarError{code, offset}); }

// Parse an octal ustar field, treating an all-NUL or all-space field as 0 when allowed.
template <std::integral T> std::optional<T> parse_octal(std::string_view field, bool empty_is_zero) noexcept {
  auto text = bits::until_nul(field);
  while (!text.empty() && text.front() == ' ') text.remove_prefix(1);
  text = bits::rtrimmed_view(text, ' ');
  if (text.empty()) return empty_is_zero ? std::optional<T>(0) : std::nullopt;
  return bits::from_chars_exact<T>(text, 8);
}

// Write a zero-padded octal integer followed by a NUL terminator into a fixed ustar field.
template <size_t N> void put_octal(char (&field)[N], u64 value) noexcept {
  static_assert(N >= 2);
  std::ranges::fill(field, '0');
  field[N - 1] = '\0';
  char digits[24];
  const auto end = std::to_chars(std::begin(digits), std::end(digits), value, 8).ptr;
  const std::string_view text(digits, end);
  const size_t width = N - 1;
  if (text.size() >= width) std::ranges::copy(text.substr(text.size() - width), field);
  else std::ranges::copy(text, field + (width - text.size()));
}

// Copy a string into a fixed ustar field, leaving any remaining bytes NUL.
template <size_t N> void put_text(char (&field)[N], std::string_view text) noexcept {
  std::ranges::fill(field, '\0');
  std::ranges::copy(text.substr(0, N), field);
}

// Normalize legacy NUL regular-file typeflag to TarEntryType::Regular.
TarEntryType decode_type(char typeflag) noexcept {
  const auto type = static_cast<TarEntryType>(typeflag);
  return type == TarEntryType::RegularLegacy ? TarEntryType::Regular : type;
}

// Pending overrides parsed from a PAX 'x' extended header.
struct PaxOverrides {
  std::optional<std::string> path;
  std::optional<u64> size;
};

// Consume one POSIX.1-2001 PAX record ("<len> <key>=<value>\n") from the text and apply it.
std::expected<void, TarError::Code> read_pax_record(std::string_view &payload, PaxOverrides &out) {
  const auto space = payload.find(' ');
  if (space == std::string_view::npos) return std::unexpected(BadPaxRecord);
  const size_t header_prefix = space + 1;
  const auto rec_len = bits::from_chars_exact<size_t>(payload.substr(0, space), 10);
  if (!rec_len || *rec_len <= header_prefix + 1 || *rec_len > payload.size()) return std::unexpected(BadPaxRecord);
  const auto record = payload.substr(0, *rec_len);
  if (record.back() != '\n') return std::unexpected(BadPaxRecord);
  const auto body = record.substr(header_prefix, record.size() - header_prefix - 1);
  const auto eq = body.find('=');
  if (eq == std::string_view::npos) return std::unexpected(BadPaxRecord);
  const auto key = body.substr(0, eq);
  const auto val = body.substr(eq + 1);
  if (key == "path") out.path = std::string(val);
  else if (key == "size") {
    const auto parsed = bits::from_chars_exact<u64>(val, 10);
    if (!parsed) return std::unexpected(BadPaxRecord);
    out.size = *parsed;
  }
  payload.remove_prefix(*rec_len);
  return {};
}

// Parse all PAX extended header records in the payload.
std::expected<void, TarError::Code> parse_pax_records(std::string_view payload, PaxOverrides &out) {
  while (!payload.empty()) {
    if (const auto status = read_pax_record(payload, out); !status) return status;
  }
  return {};
}

// Validate a non-zero ustar header and return its parsed size field.
std::expected<u64, TarError::Code> validate_header(const PackedTarHeader &header) noexcept {
  if (!header.has_valid_magic()) return std::unexpected(BadMagic);
  else if (!header.has_valid_checksum()) return std::unexpected(BadChecksum);
  else if (!header.parsed_mode()) return std::unexpected(BadMode);
  else if (!header.parsed_uid()) return std::unexpected(BadUid);
  else if (!header.parsed_gid()) return std::unexpected(BadGid);
  else if (!header.parsed_mtime()) return std::unexpected(BadMtime);
  const auto header_size = header.parsed_size();
  if (!header_size) return std::unexpected(BadSize);
  return *header_size;
}

// Returns true if the typeflag belongs to a metadata header rather than an archive entry.
bool is_metadata_type(TarEntryType type) noexcept {
  return type == TarEntryType::PaxExtended || type == TarEntryType::PaxGlobal || type == TarEntryType::GnuLongName;
}

// Read an entry's payload bytes and advance past its 512-byte block padding, or return std::nullopt if truncated.
std::optional<bits::span<const u8>> read_padded_payload(ByteCursor &cursor, u64 size) noexcept {
  const auto payload = cursor.bytes(size);
  if (!cursor.ok()) return std::nullopt;
  const u64 padded_size = bits::align_up(size, tar_block_size);
  if (padded_size > size) {
    cursor.bytes(padded_size - size);
    if (!cursor.ok()) return std::nullopt;
  }
  return payload;
}

// Combine ustar prefix and name fields into one entry path.
std::string ustar_entry_name(const PackedTarHeader &header) {
  const auto prefix = header.raw_prefix();
  const auto name = header.raw_name();
  if (prefix.empty()) return std::string(name);
  else if (name.empty()) return std::string(prefix);
  else return fmt::format("{}/{}", prefix, name);
}

// Select the entry name from pending extended headers or the ustar header itself.
std::string resolve_entry_name(const PackedTarHeader &header, PaxOverrides &pax,
                               std::optional<std::string> &gnu_name) {
  if (pax.path) return std::move(*pax.path);
  else if (gnu_name) return std::move(*gnu_name);
  else return ustar_entry_name(header);
}

} // namespace

pepp::bts::PackedTarHeader::PackedTarHeader() noexcept { std::memset(this, 0, sizeof(*this)); }

pepp::bts::PackedTarHeader::PackedTarHeader(std::string_view entry_name, u64 entry_size, TarEntryType entry_type,
                                            u32 entry_mode, std::string_view entry_prefix) noexcept
    : PackedTarHeader() {
  put_text(name, entry_name);
  put_octal(mode, entry_mode);
  put_octal(uid, 0);
  put_octal(gid, 0);
  put_octal(size, entry_size);
  put_octal(mtime, 0);
  typeflag = bits::to_underlying(entry_type);
  std::ranges::copy(USTAR_MAGIC, magic);
  magic[5] = '\0';
  std::ranges::copy(USTAR_VERSION, version);
  put_text(prefix, entry_prefix);
  finalize_checksum();
}

bool pepp::bts::PackedTarHeader::is_zero_block() const noexcept {
  return std::ranges::all_of(bits::object_bytes(*this), [](u8 byte) { return byte == 0; });
}

bool pepp::bts::PackedTarHeader::has_valid_magic() const noexcept {
  return std::string_view(magic, USTAR_MAGIC.size()) == USTAR_MAGIC;
}

u32 pepp::bts::PackedTarHeader::compute_checksum() const noexcept {
  const auto raw = bits::object_bytes(*this);
  const size_t chksum_off = offsetof(PackedTarHeader, checksum);
  const size_t chksum_end = chksum_off + sizeof(checksum);
  u32 sum = 0;
  for (size_t i = 0; i < raw.size(); ++i) sum += (i >= chksum_off && i < chksum_end) ? u32(' ') : u32(raw[i]);
  return sum;
}

bool pepp::bts::PackedTarHeader::has_valid_checksum() const noexcept {
  const auto stored = parse_octal<u32>(as_string_view(checksum), false);
  return stored.has_value() && *stored == compute_checksum();
}

void pepp::bts::PackedTarHeader::finalize_checksum() noexcept {
  const u32 sum = compute_checksum();
  char octal[7];
  put_octal(octal, sum);
  std::ranges::copy(octal, checksum);
  checksum[7] = ' ';
}

std::string_view pepp::bts::PackedTarHeader::raw_name() const noexcept { return bits::until_nul(name); }

std::string_view pepp::bts::PackedTarHeader::raw_prefix() const noexcept { return bits::until_nul(prefix); }

std::string_view pepp::bts::PackedTarHeader::raw_linkname() const noexcept { return bits::until_nul(linkname); }

std::optional<u32> pepp::bts::PackedTarHeader::parsed_mode() const noexcept {
  return parse_octal<u32>(as_string_view(mode), true);
}

std::optional<u32> pepp::bts::PackedTarHeader::parsed_uid() const noexcept {
  return parse_octal<u32>(as_string_view(uid), true);
}

std::optional<u32> pepp::bts::PackedTarHeader::parsed_gid() const noexcept {
  return parse_octal<u32>(as_string_view(gid), true);
}

std::optional<u64> pepp::bts::PackedTarHeader::parsed_size() const noexcept {
  return parse_octal<u64>(as_string_view(size), false);
}

std::optional<u64> pepp::bts::PackedTarHeader::parsed_mtime() const noexcept {
  return parse_octal<u64>(as_string_view(mtime), true);
}

std::string_view pepp::bts::TarError::to_string(Code code) {
  switch (code) {
  case CannotOpen: return "cannot open file";
  case CannotDecompress: return "cannot decompress archive";
  case TruncatedHeader: return "truncated tar header";
  case BadMagic: return "invalid ustar magic";
  case BadChecksum: return "header checksum mismatch";
  case BadMode: return "entry mode is not an octal number";
  case BadUid: return "entry uid is not an octal number";
  case BadGid: return "entry gid is not an octal number";
  case BadSize: return "entry size is not an octal number";
  case BadMtime: return "entry mtime is not an octal number";
  case EntryPastEnd: return "entry extends past the end of the archive";
  case EmptyName: return "entry has an empty name";
  case BadPaxRecord: return "malformed PAX extended header record";
  case DanglingExtendedHeader: return "extended header has no following entry";
  case NullData: return "file entry storage must be non-null";
  case NameHasNul: return "entry name contains a NUL byte";
  }
  return "unknown tar error";
}

pepp::bts::TarEntryIterator::TarEntryIterator(const PackedInputTar &tar, ByteCursor cursor)
    : _tar(&tar), _cursor(cursor) {
  ++*this;
}

pepp::bts::TarEntryIterator &pepp::bts::TarEntryIterator::operator++() {
  if (_tar == nullptr) return *this;
  else if (!_current || _cursor.remaining() == 0) {
    _tar = nullptr;
    return *this;
  }
  auto next = _tar->read_entry(_cursor);
  if (!next) _current = std::unexpected(next.error());
  else if (!next->has_value()) _tar = nullptr;
  else _current = std::move(**next);
  return *this;
}

std::expected<pepp::bts::PackedInputTar, pepp::bts::TarError>
pepp::bts::PackedInputTar::open(std::shared_ptr<const AMemorySource> source) {
  if (!source) throw std::invalid_argument("null source passed to PackedInputTar");
  PackedInputTar ret;
  ret._source = std::move(source);
  ret._contents = ret._source->slice(0, ret._source->size());
  ret._bytes = ret._contents->get(0, ret._contents->size());
  return ret;
}

std::expected<pepp::bts::PackedInputTar, pepp::bts::TarError>
pepp::bts::PackedInputTar::open(const std::string &path) {
  auto source = MappedFileSource::open(path);
  if (!source) return fail(CannotOpen, 0);
  return open(std::move(source));
}

std::expected<pepp::bts::PackedInputTar, pepp::bts::TarError>
pepp::bts::PackedInputTar::open(bits::span<const u8> bytes) {
  PackedInputTar ret;
  ret._bytes = bytes;
  return ret;
}

bits::span<const u8> pepp::bts::PackedInputTar::bytes(u64 offset, u64 length) const noexcept {
  if (offset > _bytes.size() || length > _bytes.size() - offset) return {};
  return _bytes.subspan(offset, length);
}

std::ranges::subrange<pepp::bts::TarEntryIterator, std::default_sentinel_t>
pepp::bts::PackedInputTar::entries() const {
  return {TarEntryIterator(*this, ByteCursor(LayoutItem{0, _bytes})), std::default_sentinel};
}

bits::span<const u8> pepp::bts::PackedInputTar::data(const PackedTarEntry &entry) const noexcept {
  return bytes(entry.data_offset, entry.size);
}

std::shared_ptr<const pepp::bts::AStorage>
pepp::bts::PackedInputTar::entry_storage(const PackedTarEntry &entry) const {
  if (_source) return _source->slice(entry.data_offset, entry.size);
  auto storage = std::make_shared<BlockStorage>();
  storage->append(data(entry));
  return storage;
}

std::expected<std::optional<pepp::bts::PackedTarEntry>, pepp::bts::TarError>
pepp::bts::PackedInputTar::read_entry(ByteCursor &cursor) const {
  PaxOverrides pending_pax;
  std::optional<std::string> pending_gnu_name;
  bool has_pending_ext = false;

  while (cursor.remaining() > 0) {
    const u64 at = cursor.position();
    const auto header = cursor.fixed<PackedTarHeader>();
    if (!cursor.ok()) return fail(TruncatedHeader, at);
    else if (header.is_zero_block()) {
      if (has_pending_ext) return fail(DanglingExtendedHeader, at);
      return std::nullopt;
    }
    const auto header_size = validate_header(header);
    if (!header_size) return fail(header_size.error(), at);

    const auto raw_type = static_cast<TarEntryType>(header.typeflag);
    const u64 entry_size = is_metadata_type(raw_type) ? *header_size : pending_pax.size.value_or(*header_size);
    const u64 data_offset = cursor.position();
    const auto payload = read_padded_payload(cursor, entry_size);
    if (!payload) return fail(EntryPastEnd, at);

    if (raw_type == TarEntryType::PaxExtended) {
      if (const auto status = parse_pax_records(as_string_view(*payload), pending_pax); !status)
        return fail(status.error(), at);
      has_pending_ext = true;
      continue;
    } else if (raw_type == TarEntryType::PaxGlobal) {
      continue;
    } else if (raw_type == TarEntryType::GnuLongName) {
      pending_gnu_name = std::string(bits::until_nul(as_string_view(*payload)));
      has_pending_ext = true;
      continue;
    }

    auto entry_name = resolve_entry_name(header, pending_pax, pending_gnu_name);
    if (entry_name.empty()) return fail(EmptyName, at);
    return PackedTarEntry{header, decode_type(header.typeflag), std::move(entry_name), at, data_offset, entry_size};
  }

  if (has_pending_ext) return fail(DanglingExtendedHeader, cursor.position());
  return std::nullopt;
}

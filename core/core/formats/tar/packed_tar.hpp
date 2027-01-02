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

#include <cstddef>
#include <expected>
#include <iosfwd>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "core/formats/byte_cursor.hpp"
#include "core/formats/elf/packed_storage.hpp"
#include "core/formats/layout_item.hpp"
#include "core/integers.h"
#include "core/math/bitmanip/span.hpp"

namespace pepp::bts {
struct AMemorySource;

inline constexpr u64 tar_block_size = 512;

// POSIX ustar/PAX typeflag values.
enum class TarEntryType : char {
  RegularLegacy = '\0',
  Regular = '0',
  Hardlink = '1',
  Symlink = '2',
  CharDevice = '3',
  BlockDevice = '4',
  Directory = '5',
  Fifo = '6',
  Contiguous = '7',
  PaxExtended = 'x',
  PaxGlobal = 'g',
  GnuLongName = 'L',
};

#pragma pack(push, 1)
// One 512-byte POSIX ustar member header matching the on-disk layout.
struct PackedTarHeader {
  inline static constexpr std::string_view USTAR_MAGIC = "ustar";
  inline static constexpr std::string_view USTAR_VERSION = "00";

  char name[100];
  char mode[8];
  char uid[8];
  char gid[8];
  char size[12];
  char mtime[12];
  char checksum[8];
  char typeflag;
  char linkname[100];
  char magic[6];
  char version[2];
  char uname[32];
  char gname[32];
  char devmajor[8];
  char devminor[8];
  char prefix[155];
  char pad[12];

  PackedTarHeader() noexcept;
  // Build a finalized ustar header with deterministic uid, gid, and mtime of 0.
  PackedTarHeader(std::string_view entry_name, u64 entry_size, TarEntryType entry_type = TarEntryType::Regular,
                  u32 entry_mode = 0644, std::string_view entry_prefix = {}) noexcept;

  bool is_zero_block() const noexcept;
  bool has_valid_magic() const noexcept;
  bool has_valid_checksum() const noexcept;
  u32 compute_checksum() const noexcept;
  void finalize_checksum() noexcept;

  std::string_view raw_name() const noexcept;
  std::string_view raw_prefix() const noexcept;
  std::string_view raw_linkname() const noexcept;
  std::optional<u32> parsed_mode() const noexcept;
  std::optional<u32> parsed_uid() const noexcept;
  std::optional<u32> parsed_gid() const noexcept;
  std::optional<u64> parsed_size() const noexcept;
  std::optional<u64> parsed_mtime() const noexcept;
};
#pragma pack(pop)
static_assert(sizeof(PackedTarHeader) == tar_block_size);

struct TarError {
  enum class Code : u8 {
    CannotOpen,
    CannotDecompress,
    TruncatedHeader,
    BadMagic,
    BadChecksum,
    BadMode,
    BadUid,
    BadGid,
    BadSize,
    BadMtime,
    EntryPastEnd,
    EmptyName,
    BadPaxRecord,
    DanglingExtendedHeader,
    NullData,
    NameHasNul,
  };
  // Return a short, lower-case description of a TAR error code.
  static std::string_view to_string(Code code);

  Code code;
  // Byte offset into the archive where the error occurred.
  u64 offset = 0;
};

// Decoded metadata and byte offsets of one TAR entry.
struct PackedTarEntry {
  PackedTarHeader header;
  TarEntryType type = TarEntryType::Regular;
  std::string name;
  u64 header_offset = 0;
  u64 data_offset = 0;
  u64 size = 0;
};

class PackedInputTar;

// Sequential iterator over TAR entries in file order. Yields an error once, then reaches its sentinel.
class TarEntryIterator {
public:
  using value_type = std::expected<PackedTarEntry, TarError>;
  using difference_type = std::ptrdiff_t;

  TarEntryIterator() = default;
  const value_type &operator*() const noexcept { return _current; }
  const value_type *operator->() const noexcept { return &_current; }
  TarEntryIterator &operator++();
  void operator++(int) { ++*this; }
  bool operator==(std::default_sentinel_t) const noexcept { return _tar == nullptr; }

private:
  friend class PackedInputTar;
  TarEntryIterator(const PackedInputTar &tar, ByteCursor cursor);

  const PackedInputTar *_tar = nullptr;
  ByteCursor _cursor;
  value_type _current;
};

// Read-only POSIX ustar/PAX archive over a memory-mapped file, buffer source, or non-owning byte span.
// Iterators read and parse headers on each pass, so wrap large archives in a cache if read repeatedly.
class PackedInputTar {
public:
  // Open a TAR archive backed by a source. Throws if the source is null.
  static std::expected<PackedInputTar, TarError> open(std::shared_ptr<const AMemorySource> source);
  static std::expected<PackedInputTar, TarError> open(const std::string &path);
  // Open a TAR archive over a caller-owned byte span without copying.
  static std::expected<PackedInputTar, TarError> open(bits::span<const u8> bytes);

  u64 size() const noexcept { return _bytes.size(); }
  // Return a subspan of the archive, or empty if out of bounds.
  bits::span<const u8> bytes(u64 offset, u64 length) const noexcept;
  // Iterate entries in file order. This archive must outlive the returned range.
  std::ranges::subrange<TarEntryIterator, std::default_sentinel_t> entries() const;

  bits::span<const u8> data(const PackedTarEntry &entry) const noexcept;
  // Return an AStorage viewing an entry's bytes, copying if the archive wraps a raw span.
  std::shared_ptr<const AStorage> entry_storage(const PackedTarEntry &entry) const;

private:
  friend class TarEntryIterator;
  PackedInputTar() = default;
  // Decode the next non-metadata entry at the cursor, or return std::nullopt at end of archive.
  std::expected<std::optional<PackedTarEntry>, TarError> read_entry(ByteCursor &cursor) const;

  std::shared_ptr<const AMemorySource> _source;
  // Owns the mapping behind _bytes when _source is non-null.
  std::shared_ptr<const AStorage> _contents;
  bits::span<const u8> _bytes;
};
static_assert(std::input_iterator<TarEntryIterator>);

// Incrementally constructed POSIX ustar/PAX archive sharing entry storage with callers.
class PackedGrowableTar {
public:
  PackedGrowableTar() = default;
  // Prepend a base directory to every added entry path when non-empty.
  explicit PackedGrowableTar(std::string base_dir) : _base_dir(std::move(base_dir)) {}

  // Append a regular file entry. Data must be non-null. Pass NullStorage for an empty file.
  std::expected<u32, TarError> add_file(std::string_view name, std::shared_ptr<const AStorage> data, u32 mode = 0644);
  std::expected<u32, TarError> add_directory(std::string_view name, u32 mode = 0755);

  u32 entry_count() const noexcept { return static_cast<u32>(_entries.size()); }

  // Compute file locations for headers, PAX records, payloads, and trailing zero blocks. Valid until mutated.
  std::expected<std::vector<LayoutItem>, TarError> calculate_layout();

private:
  struct Entry {
    std::string name;
    TarEntryType type = TarEntryType::Regular;
    u32 mode = 0644;
    std::shared_ptr<const AStorage> data;
    std::string pax_payload;
    PackedTarHeader pax_header;
    PackedTarHeader header;
  };

  std::string resolve_name(std::string_view name) const;
  std::expected<u32, TarError> add_entry(std::string_view name, TarEntryType type,
                                         std::shared_ptr<const AStorage> data, u32 mode);

  std::string _base_dir;
  std::vector<Entry> _entries;
};

std::expected<std::vector<u8>, TarError> tar_bytes(PackedGrowableTar &tar);
std::expected<void, TarError> write_tar(PackedGrowableTar &tar, std::ostream &out);
// Serialize into memory and open the result as a PackedInputTar.
std::expected<PackedInputTar, TarError> to_input_tar(PackedGrowableTar &tar);

} // namespace pepp::bts

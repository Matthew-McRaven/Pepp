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

#include <catch.hpp>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include "core/formats/tar/packed_tar.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace {
using namespace pepp::bts;

// Wrap a string in a BlockStorage for PackedGrowableTar tests.
std::shared_ptr<const AStorage> make_storage(std::string_view text) {
  auto storage = std::make_shared<BlockStorage>();
  storage->append(bits::as_u8_span(text));
  return storage;
}

// Append a 512-byte header and its padded payload to a raw TAR buffer.
void append_raw_entry(std::vector<u8> &out, const PackedTarHeader &header, std::string_view payload) {
  const auto hdr_bytes = bits::object_bytes(header);
  out.insert(out.end(), hdr_bytes.begin(), hdr_bytes.end());
  const auto data_bytes = bits::as_u8_span(payload);
  out.insert(out.end(), data_bytes.begin(), data_bytes.end());
  const size_t rem = payload.size() % tar_block_size;
  if (rem != 0) out.resize(out.size() + (tar_block_size - rem), 0);
}
} // namespace

TEST_CASE("PackedGrowableTar and PackedInputTar round-trip", "[scope:core][scope:core.formats][kind:unit][arch:*]") {
  PackedGrowableTar writer;
  const std::string exact_block(tar_block_size, 'x');
  const std::string over_block(tar_block_size + 7, 'y');

  REQUIRE(writer.add_directory("cs6e").has_value());
  REQUIRE(writer.add_file("cs6e/empty.txt", std::make_shared<NullStorage>()).has_value());
  REQUIRE(writer.add_file("cs6e/block.bin", make_storage(exact_block)).has_value());
  REQUIRE(writer.add_file("cs6e/over.bin", make_storage(over_block), 0755).has_value());
  CHECK(writer.entry_count() == 4);

  const auto bytes = tar_bytes(writer);
  REQUIRE(bytes.has_value());
  CHECK(bytes->size() % tar_block_size == 0);

  // Stream writer must produce identical bytes.
  std::ostringstream stream(std::ios::binary);
  REQUIRE(write_tar(writer, stream).has_value());
  const std::string streamed = stream.str();
  CHECK(streamed.size() == bytes->size());
  CHECK(bits::as_string_view(*bytes) == streamed);

  // Verify reading via both BufferSource (to_input_tar) and raw non-owning span.
  const auto input = to_input_tar(writer);
  REQUIRE(input.has_value());
  const auto span_input = PackedInputTar::open(bits::span<const u8>{*bytes});
  REQUIRE(span_input.has_value());

  std::vector<PackedTarEntry> entries;
  for (const auto &entry : span_input->entries()) {
    REQUIRE(entry.has_value());
    entries.push_back(*entry);
  }
  REQUIRE(entries.size() == 4);
  CHECK(entries[0].type == TarEntryType::Directory);
  CHECK(entries[0].name == "cs6e");
  CHECK(entries[1].name == "cs6e/empty.txt");
  CHECK(span_input->data(entries[1]).empty());
  CHECK(entries[2].name == "cs6e/block.bin");
  CHECK(bits::as_string_view(span_input->data(entries[2])) == exact_block);
  CHECK(entries[3].name == "cs6e/over.bin");
  CHECK(entries[3].header.parsed_mode() == 0755);
  CHECK(bits::as_string_view(span_input->data(entries[3])) == over_block);
  CHECK(bits::as_string_view(input->entry_storage(entries[3])->get(0, over_block.size())) == over_block);
}

TEST_CASE("PackedGrowableTar base_dir and long PAX names", "[scope:core][scope:core.formats][kind:unit][arch:*]") {
  const std::string long_path = std::string(140, 'a') + "/" + std::string(140, 'b') + ".pep";
  PackedGrowableTar writer("repro/");
  REQUIRE(writer.add_file("/short.txt", make_storage("hi")).has_value());
  REQUIRE(writer.add_file(long_path, make_storage("long body")).has_value());

  const auto input = to_input_tar(writer);
  REQUIRE(input.has_value());

  std::vector<PackedTarEntry> entries;
  for (const auto &entry : input->entries()) {
    REQUIRE(entry.has_value());
    entries.push_back(*entry);
  }
  REQUIRE(entries.size() == 2);
  CHECK(entries[0].name == "repro/short.txt");
  CHECK(bits::as_string_view(input->data(entries[0])) == "hi");
  CHECK(entries[1].name == "repro/" + long_path);
  CHECK(bits::as_string_view(input->data(entries[1])) == "long body");
}

TEST_CASE("PackedInputTar reads ustar prefix and GNU LongLink", "[scope:core][scope:core.formats][kind:unit][arch:*]") {
  std::vector<u8> raw;
  append_raw_entry(raw, PackedTarHeader("fig.pep", 2, TarEntryType::Regular, 0644, "cs6e/ch05"), "ok");
  const std::string gnu_name = "very/long/gnu/path.pep";
  append_raw_entry(raw, PackedTarHeader("././@LongLink", gnu_name.size() + 1, TarEntryType::GnuLongName, 0644),
                   std::string_view(gnu_name.data(), gnu_name.size() + 1));
  append_raw_entry(raw, PackedTarHeader("truncated", 3, TarEntryType::RegularLegacy, 0644), "abc");
  raw.resize(raw.size() + 2 * tar_block_size, 0);

  const auto input = PackedInputTar::open(bits::span<const u8>{raw});
  REQUIRE(input.has_value());
  std::vector<PackedTarEntry> entries;
  for (const auto &entry : input->entries()) {
    REQUIRE(entry.has_value());
    entries.push_back(*entry);
  }
  REQUIRE(entries.size() == 2);
  CHECK(entries[0].name == "cs6e/ch05/fig.pep");
  CHECK(bits::as_string_view(input->data(entries[0])) == "ok");
  CHECK(entries[1].name == gnu_name);
  CHECK(entries[1].type == TarEntryType::Regular);
  CHECK(bits::as_string_view(input->data(entries[1])) == "abc");
}

TEST_CASE("PackedTar error handling", "[scope:core][scope:core.formats][kind:unit][arch:*]") {
  PackedGrowableTar writer;
  CHECK(writer.add_file("", make_storage("x")).error().code == TarError::Code::EmptyName);
  CHECK(writer.add_file(std::string_view("a\0b", 3), make_storage("x")).error().code == TarError::Code::NameHasNul);
  CHECK(writer.add_file("a.txt", nullptr).error().code == TarError::Code::NullData);

  const auto first_error = [](bits::span<const u8> bytes) -> std::optional<TarError::Code> {
    const auto input = PackedInputTar::open(bytes);
    if (!input) return input.error().code;
    for (const auto &entry : input->entries())
      if (!entry) return entry.error().code;
    return std::nullopt;
  };

  std::vector<u8> truncated(100, 'a');
  CHECK(first_error(truncated) == TarError::Code::TruncatedHeader);

  std::vector<u8> bad_magic(tar_block_size, 0);
  bad_magic[0] = 'x';
  CHECK(first_error(bad_magic) == TarError::Code::BadMagic);

  std::vector<u8> bad_checksum;
  append_raw_entry(bad_checksum, PackedTarHeader("a.txt", 1, TarEntryType::Regular, 0644), "x");
  bad_checksum[0] = 'b';
  CHECK(first_error(bad_checksum) == TarError::Code::BadChecksum);

  std::vector<u8> past_end;
  const auto hdr = PackedTarHeader("a.txt", 20, TarEntryType::Regular, 0644);
  const auto hdr_bytes = bits::object_bytes(hdr);
  past_end.insert(past_end.end(), hdr_bytes.begin(), hdr_bytes.end());
  CHECK(first_error(past_end) == TarError::Code::EntryPastEnd);

  std::vector<u8> bad_pax;
  append_raw_entry(bad_pax, PackedTarHeader("/", 6, TarEntryType::PaxExtended, 0644), "2 a=b\n");
  append_raw_entry(bad_pax, PackedTarHeader("a.txt", 0, TarEntryType::Regular, 0644), "");
  CHECK(first_error(bad_pax) == TarError::Code::BadPaxRecord);

  std::vector<u8> dangling_pax;
  append_raw_entry(dangling_pax, PackedTarHeader("/", 10, TarEntryType::PaxExtended, 0644), "10 path=a\n");
  dangling_pax.resize(dangling_pax.size() + 2 * tar_block_size, 0);
  CHECK(first_error(dangling_pax) == TarError::Code::DanglingExtendedHeader);
}

TEST_CASE("PackedInputTar rejects null source", "[scope:core][scope:core.formats][kind:unit][arch:*][!throws]") {
  REQUIRE_THROWS_AS(PackedInputTar::open(std::shared_ptr<const AElfSource>{}), std::invalid_argument);
}

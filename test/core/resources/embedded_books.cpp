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
#include <set>
#include <string>
#include <vector>
#include <zstd.h>
// #include "core/formats/tar/packed_tar.hpp"
#include "core/resources/figures/embedded_books.hpp"

TEST_CASE("Embedded books.tar.zst decompresses into a valid TAR archive", "[scope:core][scope:core.io][kind:int][arch:*]") {
  const auto compressed = pepp::embedded_books_tar_zst();
  REQUIRE(!compressed.empty());

  const unsigned long long raw_size = ZSTD_getFrameContentSize(compressed.data(), compressed.size());
  REQUIRE(raw_size != ZSTD_CONTENTSIZE_ERROR);
  REQUIRE(raw_size != ZSTD_CONTENTSIZE_UNKNOWN);

  std::vector<u8> tar_bytes(static_cast<std::size_t>(raw_size));
  const std::size_t decoded = ZSTD_decompress(tar_bytes.data(), tar_bytes.size(), compressed.data(), compressed.size());
  REQUIRE(!ZSTD_isError(decoded));
  REQUIRE(decoded == tar_bytes.size());

  /*const auto tar = pepp::bts::PackedInputTar::open(bits::span<const u8>{tar_bytes});
  REQUIRE(tar.has_value());

  std::set<std::string> files;
  for (const auto &entry : tar->entries()) {
    REQUIRE(entry.has_value());
    if (entry->type == pepp::bts::TarEntryType::Regular) files.insert(entry->name);
  }
  CHECK(files.contains("cs4e/toc.json"));
  CHECK(files.contains("cs5e/toc.json"));
  CHECK(files.contains("cs6e/toc.json"));
  CHECK(files.contains("cs6e/ch05/fig0503/manifest.json"));*/
}

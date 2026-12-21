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
#include "repro_archive.hpp"
#include <cstddef>
#include <fmt/format.h>
#include <fstream>
#include <memory>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string_view>
#include <zstd.h>
#include "core/formats/elf/packed_ops.hpp"
#include "core/formats/tar/packed_tar.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace term {
namespace {

using namespace pepp::bts;
using nlohmann::json;

constexpr std::string_view manifest_name = "command.json";
constexpr int manifest_version = 1;
constexpr std::size_t max_tar_size = 256 * 1024 * 1024;
constexpr int compression_level = 20;

std::runtime_error tar_error(const TarError &error) {
  return std::runtime_error(fmt::format("invalid reproducer tar at offset {}: {}", error.offset,
                                        TarError::to_string(error.code)));
}

std::vector<u8> read_tar_bytes(const std::string &path) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  const std::streamoff file_size = file.tellg();
  if (file_size < 0) throw std::runtime_error(fmt::format("cannot open reproducer '{}'", path));
  if (static_cast<u64>(file_size) > ZSTD_compressBound(max_tar_size))
    throw std::runtime_error("compressed reproducer is too large");
  std::string compressed(static_cast<std::size_t>(file_size), '\0');
  file.seekg(0);
  if (!file.read(compressed.data(), static_cast<std::streamsize>(file_size)))
    throw std::runtime_error(fmt::format("cannot read reproducer '{}'", path));
  const auto size = ZSTD_getFrameContentSize(compressed.data(), compressed.size());
  if (size == ZSTD_CONTENTSIZE_ERROR || size == ZSTD_CONTENTSIZE_UNKNOWN)
    throw std::runtime_error("reproducer must be a zstd frame with a known size");
  if (size > max_tar_size) throw std::runtime_error("reproducer exceeds 256 MiB after decompression");
  std::vector<u8> bytes(static_cast<std::size_t>(size));
  const auto decoded = ZSTD_decompress(bytes.data(), bytes.size(), compressed.data(), compressed.size());
  if (ZSTD_isError(decoded)) throw std::runtime_error(ZSTD_getErrorName(decoded));
  if (decoded != bytes.size()) throw std::runtime_error("reproducer size does not match the zstd frame");
  return bytes;
}

void add_file(PackedGrowableTar &archive, std::string_view name, std::string_view text) {
  auto storage = std::make_shared<BlockStorage>();
  storage->append(bits::as_u8_span(text));
  if (const auto entry = archive.add_file(name, storage); !entry) throw tar_error(entry.error());
}

} // namespace

ReproArchive read_repro_archive(const std::string &path) {
  const auto bytes = read_tar_bytes(path);
  const auto tar = PackedInputTar::open(bits::span<const u8>{bytes});
  if (!tar) throw tar_error(tar.error());
  ReproArchive archive;
  for (const auto &entry : tar->entries()) {
    if (!entry) throw tar_error(entry.error());
    if (entry->type != TarEntryType::Regular)
      throw std::runtime_error(fmt::format("reproducer member '{}' must be a regular file", entry->name));
    if (!archive.files.try_emplace(entry->name, bits::as_string_view(tar->data(*entry))).second)
      throw std::runtime_error(fmt::format("duplicate reproducer member '{}'", entry->name));
  }
  const auto manifest = archive.files.find(manifest_name);
  if (manifest == archive.files.end()) throw std::runtime_error("reproducer has no command.json");
  const auto command = json::parse(manifest->second);
  if (command.at("version") != manifest_version) throw std::runtime_error("unsupported reproducer version");
  archive.argv = command.at("argv").get<std::vector<std::string>>();
  archive.files.erase(manifest);
  return archive;
}

void write_repro_archive(const std::string &path, const ReproArchive &archive) {
  PackedGrowableTar tar;
  const json command = {{"version", manifest_version}, {"argv", archive.argv}};
  add_file(tar, manifest_name, command.dump(2) + '\n');
  for (const auto &[name, text] : archive.files) {
    if (name == manifest_name) throw std::logic_error("reproducer input uses the manifest name");
    add_file(tar, name, text);
  }
  const auto layout = tar.calculate_layout();
  if (!layout) throw tar_error(layout.error());
  const auto tar_size = size_for_layout(*layout);
  if (tar_size > max_tar_size) throw std::runtime_error("reproducer exceeds 256 MiB before compression");
  std::vector<u8> bytes(static_cast<std::size_t>(tar_size));
  write(bits::span<u8>{bytes}, *layout);
  std::vector<char> compressed(ZSTD_compressBound(bytes.size()));
  const auto size = ZSTD_compress(compressed.data(), compressed.size(), bytes.data(), bytes.size(), compression_level);
  if (ZSTD_isError(size)) throw std::runtime_error(ZSTD_getErrorName(size));
  std::ofstream output(path, std::ios::binary);
  if (!output) throw std::runtime_error(fmt::format("cannot open reproducer '{}'", path));
  output.write(compressed.data(), static_cast<std::streamsize>(size));
  output.close();
  if (!output) throw std::runtime_error(fmt::format("cannot write reproducer '{}'", path));
}

} // namespace term

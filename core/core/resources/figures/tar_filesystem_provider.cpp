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

#include "core/resources/figures/tar_filesystem_provider.hpp"
#include <algorithm>
#include <array>
#include <fmt/format.h>
#include <fstream>
#include <iterator>
#include <set>
#include <spdlog/spdlog.h>
#include <system_error>
#include <zstd.h>
#include "core/math/bitmanip/strings.hpp"
#include "core/resources/figures/disk_filesystem_provider.hpp"
#include "core/resources/figures/embedded_books.hpp"

namespace pepp {
namespace {

constexpr std::array<u8, 4> zstd_magic = {0x28, 0xB5, 0x2F, 0xFD};

// Returns true if the buffer begins with the zstd frame magic number.
bool is_zstd_frame(bits::span<const u8> bytes) noexcept {
  return bytes.size() >= zstd_magic.size() && std::equal(zstd_magic.begin(), zstd_magic.end(), bytes.begin());
}

// Decompress a zstd frame into a byte vector, or return std::nullopt on error.
std::optional<std::vector<u8>> decompress_zstd(bits::span<const u8> compressed) {
  if (compressed.empty()) return std::nullopt;
  const unsigned long long frame_size = ZSTD_getFrameContentSize(compressed.data(), compressed.size());
  if (frame_size == ZSTD_CONTENTSIZE_ERROR) {
    SPDLOG_WARN("Invalid zstd frame header");
    return std::nullopt;
  } else if (frame_size != ZSTD_CONTENTSIZE_UNKNOWN) {
    std::vector<u8> out(static_cast<std::size_t>(frame_size));
    const std::size_t decoded = ZSTD_decompress(out.data(), out.size(), compressed.data(), compressed.size());
    if (ZSTD_isError(decoded)) {
      SPDLOG_WARN("Failed to decompress zstd archive: {}", ZSTD_getErrorName(decoded));
      return std::nullopt;
    }
    out.resize(decoded);
    return out;
  }

  ZSTD_DCtx *dctx = ZSTD_createDCtx();
  if (dctx == nullptr) return std::nullopt;
  ZSTD_inBuffer input{compressed.data(), compressed.size(), 0};
  std::vector<u8> out;
  std::vector<u8> chunk(ZSTD_DStreamOutSize());
  std::size_t status = 1;
  while (status != 0) {
    const std::size_t prev_in = input.pos;
    ZSTD_outBuffer output{chunk.data(), chunk.size(), 0};
    status = ZSTD_decompressStream(dctx, &output, &input);
    if (ZSTD_isError(status)) {
      SPDLOG_WARN("Failed to stream-decompress zstd archive: {}", ZSTD_getErrorName(status));
      ZSTD_freeDCtx(dctx);
      return std::nullopt;
    }
    out.insert(out.end(), chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(output.pos));
    if (status != 0 && input.pos == prev_in && output.pos == 0) {
      SPDLOG_WARN("Truncated zstd archive");
      ZSTD_freeDCtx(dctx);
      return std::nullopt;
    }
  }
  ZSTD_freeDCtx(dctx);
  return out;
}

// Register a directory path and every ancestor directory up to root "".
void ensure_dirs(std::map<std::string, std::set<std::string>, std::less<>> &dir_sets, std::string_view dir_path) {
  dir_sets.try_emplace(std::string{});
  std::string current(dir_path);
  while (!current.empty()) {
    dir_sets.try_emplace(current);
    const auto slash = current.rfind('/');
    const std::string parent = (slash == std::string::npos) ? std::string{} : current.substr(0, slash);
    dir_sets[parent].insert(current);
    current = parent;
  }
}

// Build an ArchiveIndex from an open PackedInputTar and optional backing buffer.
std::shared_ptr<TarFilesystemProvider::ArchiveIndex> index_tar(std::shared_ptr<const std::vector<u8>> buffer,
                                                               bts::PackedInputTar tar) {
  auto index = std::make_shared<TarFilesystemProvider::ArchiveIndex>();
  index->buffer = std::move(buffer);
  index->tar = std::make_shared<const bts::PackedInputTar>(std::move(tar));

  std::map<std::string, std::set<std::string>, std::less<>> dir_sets;
  dir_sets.try_emplace(std::string{});

  for (const auto &entry : index->tar->entries()) {
    if (!entry) {
      SPDLOG_WARN("Error reading TAR entry at offset {}: {}", entry.error().offset,
                  bts::TarError::to_string(entry.error().code));
      break;
    }
    const auto clean = TarFilesystemProvider::normalize_path(entry->name);
    if (!clean || clean->empty()) continue;

    if (entry->type == bts::TarEntryType::Directory) {
      ensure_dirs(dir_sets, *clean);
    } else if (entry->type == bts::TarEntryType::Regular) {
      const auto slash = clean->rfind('/');
      const std::string parent = (slash == std::string::npos) ? std::string{} : clean->substr(0, slash);
      ensure_dirs(dir_sets, parent);
      dir_sets[parent].insert(*clean);
      index->files.insert_or_assign(*clean, index->tar->data(*entry));
    }
  }

  for (auto &[dir, children] : dir_sets) {
    index->dirs.emplace(dir, std::vector<std::string>(children.begin(), children.end()));
  }
  return index;
}

// Return an empty ArchiveIndex for fallback when an archive fails to open.
std::shared_ptr<const TarFilesystemProvider::ArchiveIndex> empty_index() {
  static const auto instance = [] {
    auto idx = std::make_shared<TarFilesystemProvider::ArchiveIndex>();
    idx->dirs.try_emplace(std::string{});
    return idx;
  }();
  return instance;
}

// Decompress and index the compiled-in books archive once per process.
std::shared_ptr<const TarFilesystemProvider::ArchiveIndex> embedded_index() {
  static const auto instance = []() -> std::shared_ptr<const TarFilesystemProvider::ArchiveIndex> {
    const auto compressed = embedded_books_tar_zst();
    if (compressed.empty()) return empty_index();
    auto decoded = decompress_zstd(compressed);
    if (!decoded) return empty_index();
    auto buffer = std::make_shared<std::vector<u8>>(std::move(*decoded));
    auto tar = bts::PackedInputTar::open(bits::span<const u8>{*buffer});
    if (!tar) {
      SPDLOG_WARN("Failed to open embedded books TAR: {}", bts::TarError::to_string(tar.error().code));
      return empty_index();
    }
    return index_tar(std::move(buffer), std::move(*tar));
  }();
  return instance;
}

} // namespace

TarFilesystemProvider::TarFilesystemProvider(std::shared_ptr<const ArchiveIndex> index, bool external)
    : _index(index ? std::move(index) : empty_index()), _external(external) {}

std::unique_ptr<TarFilesystemProvider> TarFilesystemProvider::embedded() {
  return std::make_unique<TarFilesystemProvider>(embedded_index(), false);
}

std::unique_ptr<TarFilesystemProvider> TarFilesystemProvider::from_tar(bts::PackedInputTar tar, bool external) {
  return std::make_unique<TarFilesystemProvider>(index_tar(nullptr, std::move(tar)), external);
}

std::unique_ptr<TarFilesystemProvider> TarFilesystemProvider::from_zstd(bits::span<const u8> compressed,
                                                                        bool external) {
  auto decoded = decompress_zstd(compressed);
  if (!decoded) return std::make_unique<TarFilesystemProvider>(empty_index(), external);
  auto buffer = std::make_shared<std::vector<u8>>(std::move(*decoded));
  auto tar = bts::PackedInputTar::open(bits::span<const u8>{*buffer});
  if (!tar) {
    SPDLOG_WARN("Failed to open decompressed TAR: {}", bts::TarError::to_string(tar.error().code));
    return std::make_unique<TarFilesystemProvider>(empty_index(), external);
  }
  return std::make_unique<TarFilesystemProvider>(index_tar(std::move(buffer), std::move(*tar)), external);
}

std::unique_ptr<TarFilesystemProvider> TarFilesystemProvider::from_file(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    SPDLOG_WARN("Failed to open archive file {}", path.string());
    return std::make_unique<TarFilesystemProvider>(empty_index(), true);
  }
  std::array<u8, 4> head{};
  file.read(reinterpret_cast<char *>(head.data()), static_cast<std::streamsize>(head.size()));
  const auto count = static_cast<std::size_t>(file.gcount());
  if (is_zstd_frame(bits::span<const u8>{head.data(), count})) {
    file.clear();
    file.seekg(0, std::ios::beg);
    std::vector<u8> raw{std::istreambuf_iterator<char>(file), {}};
    return from_zstd(raw, true);
  }
  auto tar = bts::PackedInputTar::open(path.string());
  if (!tar) {
    SPDLOG_WARN("Failed to open TAR file {}: {}", path.string(), bts::TarError::to_string(tar.error().code));
    return std::make_unique<TarFilesystemProvider>(empty_index(), true);
  }
  return from_tar(std::move(*tar), true);
}

std::optional<std::string> TarFilesystemProvider::normalize_path(std::string_view path) {
  std::vector<std::string_view> parts;
  while (!path.empty()) {
    const auto sep = path.find_first_of("/\\");
    const auto segment = path.substr(0, sep);
    path = (sep == std::string_view::npos) ? std::string_view{} : path.substr(sep + 1);
    if (segment.empty() || segment == ".") continue;
    else if (segment == "..") {
      if (parts.empty()) return std::nullopt;
      parts.pop_back();
    } else parts.push_back(segment);
  }
  std::string clean_path;
  for (std::size_t i = 0; i < parts.size(); ++i) {
    if (i > 0) clean_path.push_back('/');
    clean_path.append(parts[i]);
  }
  return clean_path;
}

std::string TarFilesystemProvider::join(const std::string &path, const std::string &parent) const {
  const bool rooted = !path.empty() && (path.front() == '/' || path.front() == '\\');
  const std::string raw_path = (rooted || parent.empty()) ? path : fmt::format("{}/{}", parent, path);
  const auto clean_path = normalize_path(raw_path);
  return clean_path.value_or("..");
}

std::string TarFilesystemProvider::dir_of(const std::string &path) const {
  const auto clean_path = normalize_path(path);
  if (!clean_path || clean_path->empty()) return {};
  else if (_index->dirs.contains(*clean_path)) return *clean_path;
  const auto slash = clean_path->rfind('/');
  return (slash == std::string::npos) ? std::string{} : clean_path->substr(0, slash);
}

std::optional<std::string> TarFilesystemProvider::read_file(const std::string &path) const {
  const auto clean_path = normalize_path(path);
  if (!clean_path) {
    SPDLOG_WARN("Failed to open TAR resource {}", path);
    return std::nullopt;
  }
  const auto it = _index->files.find(*clean_path);
  if (it == _index->files.end()) {
    SPDLOG_WARN("Failed to open TAR resource {}", path);
    return std::nullopt;
  }
  return std::string{bits::as_string_view(it->second)};
}

std::vector<std::string> TarFilesystemProvider::enumerate_files(const std::string &directory) const {
  const auto clean_path = normalize_path(directory);
  if (!clean_path) return {};
  const auto it = _index->dirs.find(*clean_path);
  if (it == _index->dirs.end()) return {};
  return it->second;
}

bool TarFilesystemProvider::using_external_figures() const { return _external; }

std::unique_ptr<BuiltinRegistry::FilesystemProvider> make_figure_filesystem(const std::filesystem::path &external_path) {
  if (external_path.empty()) return TarFilesystemProvider::embedded();
  std::error_code ec;
  if (std::filesystem::is_regular_file(external_path, ec)) return TarFilesystemProvider::from_file(external_path);
  return std::make_unique<DiskFilesystemProvider>(external_path);
}

} // namespace pepp

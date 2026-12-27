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

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "core/formats/tar/packed_tar.hpp"
#include "core/integers.h"
#include "core/math/bitmanip/span.hpp"
#include "core/resources/figures/builtin_registry.hpp"

namespace pepp {

// BuiltinRegistry filesystem backed by a POSIX ustar/PAX TAR archive in memory or on disk.
class TarFilesystemProvider : public BuiltinRegistry::FilesystemProvider {
public:
  // Shared indexed view over a TAR archive's entries, keeping the backing bytes alive.
  struct ArchiveIndex {
    std::shared_ptr<const std::vector<u8>> buffer;
    std::shared_ptr<const bts::PackedInputTar> tar;
    std::map<std::string, bits::span<const u8>, std::less<>> files;
    std::map<std::string, std::vector<std::string>, std::less<>> dirs;
  };

  explicit TarFilesystemProvider(std::shared_ptr<const ArchiveIndex> index, bool external = false);

  // Return a provider backed by the compiled-in zstd-compressed books archive.
  static std::unique_ptr<TarFilesystemProvider> embedded();
  // Index an open TAR archive. Caller-owned bytes backing the archive must outlive the provider.
  static std::unique_ptr<TarFilesystemProvider> from_tar(bts::PackedInputTar tar, bool external = true);
  // Return a provider by decompressing a zstd-compressed TAR archive in memory.
  static std::unique_ptr<TarFilesystemProvider> from_zstd(bits::span<const u8> compressed, bool external = true);
  // Return a provider from a .tar or .tar.zst file on disk.
  static std::unique_ptr<TarFilesystemProvider> from_file(const std::filesystem::path &path);

  std::string join(const std::string &path, const std::string &parent) const override;
  std::string dir_of(const std::string &path) const override;
  std::optional<std::string> read_file(const std::string &path) const override;
  std::vector<std::string> enumerate_files(const std::string &directory) const override;
  bool using_external_figures() const override;

  // Collapse '.', '..', and slashes into a root-relative path, or return std::nullopt above the root.
  static std::optional<std::string> normalize_path(std::string_view path);

private:
  std::shared_ptr<const ArchiveIndex> _index;
  bool _external = false;
};

// Open the compiled-in books archive, or an external directory / .tar / .tar.zst when a path is given.
std::unique_ptr<BuiltinRegistry::FilesystemProvider>
make_figure_filesystem(const std::filesystem::path &external_path = {});

} // namespace pepp

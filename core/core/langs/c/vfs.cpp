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

#include "core/langs/c/vfs.hpp"
#include <algorithm>
#include <filesystem>

namespace pepp::tc::c {

void VirtualFS::add_file(std::string_view path, std::string contents) {
  add_file(path, std::make_shared<const std::string>(std::move(contents)));
}

void VirtualFS::add_file(std::string_view path, std::shared_ptr<const std::string> contents) {
  _files[normalize_path(path)] = std::move(contents);
}

void VirtualFS::set_fallback(FallbackFn fn) { _fallback = std::move(fn); }

bool VirtualFS::exists(std::string_view path) const { return read(path) != nullptr; }

std::shared_ptr<const std::string> VirtualFS::read(std::string_view path) const {
  auto key = normalize_path(path);
  if (auto it = _files.find(key); it != _files.end()) return it->second;
  if (_fallback) {
    if (auto data = _fallback(key)) return std::make_shared<const std::string>(std::move(*data));
  }
  return nullptr;
}

std::optional<VirtualFS::IncludeMatch>
VirtualFS::resolve_include(std::string_view header, std::string_view includer_path,
                           std::span<const std::string> quote_dirs, std::span<const std::string> system_dirs,
                           bool is_angled, std::optional<std::size_t> first_search_index) const {
  if (header.empty()) return std::nullopt;
  const std::filesystem::path header_path(normalize_path(header));
  if (header_path.is_absolute()) {
    auto normalized = header_path.generic_string();
    if (!exists(normalized)) return std::nullopt;
    return IncludeMatch{std::move(normalized), std::nullopt};
  }

  auto try_dir = [&](const std::filesystem::path &dir) -> std::optional<std::string> {
    auto candidate = (dir / header_path).lexically_normal().generic_string();
    return exists(candidate) ? std::optional<std::string>(std::move(candidate)) : std::nullopt;
  };

  if (!is_angled && !first_search_index) {
    const auto includer_dir = std::filesystem::path(normalize_path(includer_path)).parent_path();
    if (auto found = try_dir(includer_dir)) return IncludeMatch{std::move(*found), std::nullopt};
  }
  const std::size_t start = first_search_index.value_or(is_angled ? quote_dirs.size() : 0);
  for (std::size_t i = start; i < quote_dirs.size() + system_dirs.size(); ++i) {
    const auto &dir = i < quote_dirs.size() ? quote_dirs[i] : system_dirs[i - quote_dirs.size()];
    if (auto found = try_dir(normalize_path(dir))) return IncludeMatch{std::move(*found), i};
  }
  return std::nullopt;
}

std::string VirtualFS::normalize_path(std::string_view path) {
  if (path.empty()) return {};
  std::string posix(path);
  std::replace(posix.begin(), posix.end(), '\\', '/');
  return std::filesystem::path(std::move(posix)).lexically_normal().generic_string();
}

} // namespace pepp::tc::c

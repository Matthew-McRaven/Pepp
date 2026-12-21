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

#include "core/resources/about/about.hpp"
#include <cstddef>
#include <fmt/format.h>
#include <memory>
#include <spdlog/spdlog.h>
#include "core/math/bitmanip/strings.hpp"
#include "core/resources/figures/tar_filesystem_provider.hpp"

extern "C" {
extern const u8 *const pepp_about_tar_zst_data;
extern const std::size_t pepp_about_tar_zst_size;
}

namespace pepp::about {
namespace {

// Return the cached TarFilesystemProvider backing the embedded about archive.
const TarFilesystemProvider &about_fs() {
  static const auto instance = TarFilesystemProvider::from_zstd(embedded_about_tar_zst(), false);
  return *instance;
}

// Normalize a resource path into an "about/..." archive path.
std::string archive_path(std::string_view path) {
  if (path.starts_with(":/about/")) path.remove_prefix(8);
  else if (path.starts_with("/about/")) path.remove_prefix(7);
  else if (path.starts_with("about/")) path.remove_prefix(6);
  else if (path.starts_with('/')) path.remove_prefix(1);
  return fmt::format("about/{}", path);
}

// Trim leading and trailing ASCII whitespace.
std::string_view trim_space(std::string_view text) noexcept {
  while (!text.empty() && bits::is_ascii_space(text.front())) text.remove_prefix(1);
  while (!text.empty() && bits::is_ascii_space(text.back())) text.remove_suffix(1);
  return text;
}

// Split a string_view on a single delimiter character.
std::vector<std::string_view> split_char(std::string_view text, char delimiter) {
  std::vector<std::string_view> parts;
  std::size_t start = 0;
  while (start <= text.size()) {
    const auto next = text.find(delimiter, start);
    if (next == std::string_view::npos) {
      parts.push_back(text.substr(start));
      break;
    }
    parts.push_back(text.substr(start, next - start));
    start = next + 1;
  }
  return parts;
}

} // namespace

bits::span<const u8> embedded_about_tar_zst() noexcept {
  if (pepp_about_tar_zst_data == nullptr || pepp_about_tar_zst_size == 0) return {};
  return {pepp_about_tar_zst_data, pepp_about_tar_zst_size};
}

std::optional<std::string> read_resource(std::string_view path) {
  const auto key = archive_path(path);
  const auto text = about_fs().read_file(key);
  if (text.empty()) return std::nullopt;
  return text;
}

std::vector<Dependency> dependencies() {
  const auto dep_text = read_resource("dependencies.csv");
  if (!dep_text) return {};
  std::vector<Dependency> ret;
  bool first = true;
  for (const auto line : split_char(*dep_text, '\n')) {
    if (first) {
      first = false;
      continue;
    } else if (line.empty()) continue;

    const auto parts = split_char(line, ',');
    if (parts.size() != 6) {
      SPDLOG_WARN("Failed to parse dependency row: {}", line);
      return {};
    }
    const auto dev_flag = bits::from_chars_exact<int>(trim_space(parts[5]), 10);
    if (!dev_flag) SPDLOG_WARN("Failed to parse devDependency as int: {}", parts[5]);
    const auto license_text = read_resource(trim_space(parts[4]));
    if (!license_text) return {};
    ret.push_back(Dependency{
        .name = std::string(parts[0]),
        .url = std::string(parts[1]),
        .license_name = std::string(parts[2]),
        .license_spdx_id = std::string(parts[3]),
        .license_text = *license_text,
        .dev_dependency = dev_flag.has_value() && *dev_flag != 0,
    });
  }
  return ret;
}

std::vector<Maintainer> maintainers() {
  const auto text = read_resource("maintainers.csv");
  if (!text) return {};
  std::vector<Maintainer> ret;
  for (const auto line : split_char(*text, '\n')) {
    if (line.empty()) continue;
    const auto parts = split_char(line, ',');
    if (parts.size() != 2) {
      SPDLOG_WARN("Failed to parse maintainers row: {}", line);
      return {};
    }
    ret.push_back(Maintainer{.name = std::string(parts[0]), .email = std::string(parts[1])});
  }
  return ret;
}

std::vector<std::string> contributors() {
  const auto text = read_resource("contributors.csv");
  if (!text) return {};
  std::vector<std::string> ret;
  for (const auto line : split_char(*text, '\n')) {
    if (!line.empty()) ret.emplace_back(line);
  }
  return ret;
}

std::string project_repo_url() { return read_resource("repo.url").value_or(""); }

std::string license_full() { return read_resource("LICENSE_FULL").value_or(""); }

std::string license_notice() { return read_resource("LICENSE_NOTICE").value_or(""); }

} // namespace pepp::about

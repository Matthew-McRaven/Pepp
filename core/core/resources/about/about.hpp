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

#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "core/integers.h"
#include "core/math/bitmanip/span.hpp"

namespace pepp::about {

// License and attribution metadata for one third-party dependency.
struct Dependency {
  std::string name;
  std::string url;
  std::string license_name;
  std::string license_spdx_id;
  std::string license_text;
  bool dev_dependency = false;
};

// Name and contact email of one project maintainer.
struct Maintainer {
  std::string name;
  std::string email;
};

// Return the compiled-in zstd-compressed about archive, or empty if unavailable.
bits::span<const u8> embedded_about_tar_zst() noexcept;

// Read a file from the embedded about archive, accepting bare, "about/", or ":/about/" paths.
std::optional<std::string> read_resource(std::string_view path);

std::vector<Dependency> dependencies();
std::vector<Maintainer> maintainers();
std::vector<std::string> contributors();
std::string project_repo_url();
std::string license_full();
std::string license_notice();

} // namespace pepp::about

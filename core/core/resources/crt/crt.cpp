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

#include "core/resources/crt/crt.hpp"
#include <cstddef>
#include "core/integers.h"

extern "C" {
extern const u8 *const pepp_crt_tar_zst_data;
extern const std::size_t pepp_crt_tar_zst_size;
}

const pepp::TarFilesystemProvider &pepp::crt::sources() {
  static const auto instance =
      TarFilesystemProvider::from_zstd({pepp_crt_tar_zst_data, pepp_crt_tar_zst_size}, false);
  return *instance;
}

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
#include <expected>
#include <string>
#include <vector>
#include "core/formats/elf/packed_access_headers.hpp"
#include "core/integers.h"

namespace pepp::tc {
// Re-link an executable Pep/10 OS against a reloctable user progra, into a format readable by sim3's loader.
// OS sections gain the prefix "os.", and all user sections are flattened into a "usr.text". segment[0] contains the
// user's program.
// TODO: remove when lib/sim3 loads the OS and user program as separate ELFs.
std::expected<std::vector<u8>, std::string> sim3_image(bts::AnyInputElf os, bts::AnyInputElf user);
} // namespace pepp::tc

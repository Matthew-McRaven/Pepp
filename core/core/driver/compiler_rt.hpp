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
#include "core/formats/ar/packed_archive.hpp"
#include "core/io/filesystem_provider.hpp"
#include "core/link/link_options.hpp"

namespace pepp::tc {
struct LinkedOS;
struct Subtarget;

// Builds compiler-rt from files laid out like core/crt. For Pep/10, a .pep file replaces the C file with its stem.
std::expected<bts::PackedInputArchive, std::string> build_compiler_rt(const bts::FilesystemProvider &files,
                                                                      const Subtarget &target, bool debug_info = false);
// Like build_compiler_rt, for libc.
std::expected<bts::PackedInputArchive, std::string> build_libc(const bts::FilesystemProvider &files,
                                                               const Subtarget &target, bool debug_info = false);
// Each returns an archive of compiled-in sources without debugging information, built on the first call. Throws
// std::logic_error on a source error.
const bts::PackedInputArchive &pep10_compiler_rt();
const bts::PackedInputArchive &pep10_libc();
// Returns crt1.o, assembled from the target's crt1 in files laid out like core/crt. Its _start calls main.
std::expected<link::LinkInput, std::string> build_crt1(const bts::FilesystemProvider &files, const Subtarget &target,
                                                       bool debug_info = false);
// The parts of the runtime added by add_standard_libraries, and how to build them. The startup file is crt1.o.
struct StandardLibraries {
  bool libc = false, compiler_rt = false, os_symbols = false, start_files = false;
  // If true, build the libraries and crt1.o with debugging information.
  bool debug_info = false;
};
// Returns the link inputs with the selected parts of the runtime added. A null file provider selects the
// compiled-in runtime. Adding the OS's symbols requires an ok() executable.
std::expected<std::vector<link::LinkInput>, std::string>
add_standard_libraries(std::vector<link::LinkInput> inputs, const Subtarget &target, const LinkedOS &os,
                       const bts::FilesystemProvider *files, StandardLibraries libraries);

} // namespace pepp::tc

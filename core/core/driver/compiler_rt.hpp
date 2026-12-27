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
#include "core/link/link_config.hpp"

namespace pepp::tc {
struct LinkedOS;

// Returns the archive of Pep/10 objects built from the files of compiler-rt, which must be laid out like core/crt. An
// assembly file in compiler-rt/pep10 replaces the C file with the same stem. Returns an error if a source does not
// compile or assemble, or if there are no sources.
std::expected<bts::PackedInputArchive, std::string> build_pep10_compiler_rt(const bts::FilesystemProvider &files);
// Like build_pep10_compiler_rt, for libc.
std::expected<bts::PackedInputArchive, std::string> build_pep10_libc(const bts::FilesystemProvider &files);
// Each returns an archive of compiled-in sources, built on the first call. Throws std::logic_error on a source error.
const bts::PackedInputArchive &pep10_compiler_rt();
const bts::PackedInputArchive &pep10_libc();
// Returns crt1.o, assembled from pep10/crt1.pep in a runtime laid out like core/crt. Its _start calls main.
std::expected<link::LinkInput, std::string> build_pep10_crt1(const bts::FilesystemProvider &files);
// The runtime parts added by add_standard_libraries. The startup file is crt1.o.
struct StandardLibraries {
  bool libc = false, compiler_rt = false, os_symbols = false, start_files = false;
};
// Returns the link inputs with the selected parts of the runtime added. A null file provider selects the compiled-in
// runtime. Adding the OS's symbols requires an ok() executable.
std::expected<std::vector<link::LinkInput>, std::string>
add_standard_libraries(std::vector<link::LinkInput> inputs, const LinkedOS &os, const bts::FilesystemProvider *files,
                       StandardLibraries libraries);

} // namespace pepp::tc

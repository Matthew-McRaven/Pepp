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
#include "core/formats/ar/packed_archive.hpp"
#include "core/link/link_config.hpp"
#include "core/resources/figures/builtin_registry.hpp"

namespace pepp::tc {

// Returns the archive of Pep/10 objects built from the files of compiler-rt, which must be laid out like core/crt. An
// assembly file in compiler-rt/pep10 replaces the C file with the same stem. Returns an error if a source does not
// compile or assemble, or if there are no sources.
std::expected<bts::PackedInputArchive, std::string>
build_pep10_compiler_rt(const BuiltinRegistry::FilesystemProvider &files);
// Returns the archive for the compiled-in sources. The first call builds it, and throws std::logic_error if a source
// has an error.
const bts::PackedInputArchive &pep10_compiler_rt();
// Returns crt1.o, assembled from pep10/crt1.pep in a runtime laid out like core/crt. Its _start calls main.
std::expected<link::LinkInput, std::string> build_pep10_crt1(const BuiltinRegistry::FilesystemProvider &files);

} // namespace pepp::tc

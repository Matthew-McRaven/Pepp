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

#include <string>
#include <string_view>
#include <vector>
#include "core/arch/riscv/isa/rv_extensions.hpp"
#include "core/integers.h"

namespace pepp::tc::c {

enum class LangStandard : u8 {
  C89,
  C99,
  C11,
  C17,
  C23,
};

// A directory searched for #include files.
struct IncludeDir {
  std::string path;
  // Restrict the directory to quoted #include directives when set.
  bool quote_only = false;
  // Set by -isystem. Treat the files found in the directory, and those they include, as system headers.
  bool is_system = false;
};

// A VirtualFS directory with no copy on disk.
inline constexpr std::string_view builtin_include_dir = "<built-in>";

struct CompileOptions {
  LangStandard std = LangStandard::C23;
  // Set by -w. report() still records warnings, so a printer must drop them.
  bool suppress_warnings = false;
  bool warnings_as_errors = false;
  bool gnu_keywords = true;
  // Search directories in order. The index identifies the directory for #include_next.
  std::vector<IncludeDir> include_dirs;
  // The Pep targets ignore the extensions.
  riscv::Extensions extensions = riscv::Extensions::I;
};

} // namespace pepp::tc::c

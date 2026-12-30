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

#include <CLI11.hpp>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include "../shared.hpp"
#include "../task.hpp"
#include "core/compile/backend/codegen_options.hpp"
#include "frontend.hpp"
#include "pass_options.hpp"
#include "preprocessor_options.hpp"

class CcTask : public Task {
public:
  struct Options {
    // The files and -l<name> libraries in command-line order. "-" reads C from stdin.
    std::vector<std::string> input_files;
    // Set by -E, -S and -c. Like GCC, stop at the earliest step requested.
    bool stop_after_preprocessing = false;
    bool stop_after_compiling = false;
    bool stop_after_assembling = false;
    // Set by --version, -dumpversion, -dumpmachine and -v.
    bool print_version = false;
    bool dump_version = false;
    bool dump_machine = false;
    bool verbose = false;
    // The -o file. With -E, -S or -c, "-" means stdout. If empty, use GCC's default name.
    std::string output_file;
    // Set by -nostdlib. Omit the startup file, libc, compiler-rt and the symbols of the OS.
    bool no_standard_libraries = false;
    // Set by -nostartfiles.
    bool no_start_files = false;
    // Set by -nodefaultlibs. Omit libc, compiler-rt and the symbols of the OS.
    bool no_default_libraries = false;
    // The -L directories, in command-line order.
    std::vector<std::filesystem::path> library_path;
    // The -T file. If empty, link with pep_user_script().
    std::string linker_script;
    // The --emit-ast, --emit-tac and --emit-asm files. Empty means not requested, and "-" means stdout.
    std::string ast_file;
    std::string tac_file;
    std::string asm_file;
    term::TargetOptions target;
    term::PreprocessorOptions preprocessor;
    // Set by --max-allocs-per-node. If unset, the optimization level chooses the limit.
    std::optional<std::size_t> max_assignments;
    // Set by -f<name> and -fno-<name>. A flag in neither set takes the optimization level's default.
    pepp::tc::backend::CodeGenOptimizations enabled_optimizations{};
    pepp::tc::backend::CodeGenOptimizations disabled_optimizations{};
    term::PipelineOptions pipeline;
    // Set by the -g options. Level 0 clears it.
    bool debug_info = false;
  };

  explicit CcTask(Options opts);
  int run() override;

private:
  Options _opts;
};

void registerCc(CLI::App &app, task_factory_t &task, detail::SharedFlags &flags);

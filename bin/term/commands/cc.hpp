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
#include <optional>
#include <string>
#include <vector>
#include "../shared.hpp"
#include "../task.hpp"
#include "pass_options.hpp"
#include "preprocessor_options.hpp"

class CcTask : public Task {
public:
  struct Options {
    // C, assembly, object, archive and linker script files in command-line order. "-" reads C from stdin.
    std::vector<std::string> input_files;
    // Set by -E, -S and -c. Like GCC, stop at the earliest step requested.
    bool stop_after_preprocessing = false;
    bool stop_after_compiling = false;
    bool stop_after_assembling = false;
    // The -o file. With -E, -S or -c, "-" means stdout. If empty, use GCC's default name.
    std::string output_file;
    // Set by -nostdlib. Omit the startup file, compiler-rt and the symbols of the OS.
    bool no_standard_libraries = false;
    // Set by -nostartfiles.
    bool no_start_files = false;
    // Set by -resource-dir to files laid out like core/crt. If empty, use the embedded runtime.
    std::string resource_dir;
    // The --emit-il and --emit-asm files. Empty means not requested, and "-" means stdout.
    std::string il_file;
    std::string asm_file;
    std::string march = "pep10";
    term::PreprocessorOptions preprocessor;
    // Set by --max-allocs-per-node. If unset, the optimization level chooses the limit.
    std::optional<std::size_t> max_assignments;
    // Set by -freorder-blocks and -fno-reorder-blocks. If unset, -O1 and above rotate loops.
    std::optional<bool> reorder_blocks;
    // Set by -fgcse-after-reload and -fno-gcse-after-reload. If unset, -O1 and above run the pass.
    std::optional<bool> remove_redundant_loads;
    // Set by -fpeephole2 and -fno-peephole2. If unset, -O1 and above run the pass.
    std::optional<bool> peephole;
    term::PipelineOptions pipeline;
  };

  explicit CcTask(Options opts);
  int run() override;

private:
  Options _opts;
};

void registerCc(CLI::App &app, task_factory_t &task, detail::SharedFlags &flags);

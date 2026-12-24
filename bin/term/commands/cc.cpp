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
#include "cc.hpp"
#include <exception>
#include <expected>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "core/compile/backend/pep10/lower_module.hpp"
#include "core/compile/observe/pass_log.hpp"
#include "core/compile/pass.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ir_ssa/pass_manager.hpp"
#include "core/compile/ir_ssa/pass_pipeline.hpp"
#include "core/driver/asmb_driver.hpp"
#include "core/driver/c_driver.hpp"
#include "core/driver/compiler_rt.hpp"
#include "core/formats/elf/packed_input_group.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/langs/ssa/printer.hpp"
#include "core/link/linker_passes.hpp"
#include "core/math/bitmanip/strings.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/builtin_registry.hpp"
#include "core/resources/figures/tar_filesystem_provider.hpp"
#include "frontend.hpp"
#include "link_os.hpp"
#include "spdlog/logger.h"
#include "spdlog/sinks/stdout_sinks.h"

namespace {

using namespace pepp::tc;
using namespace pepp::tc::c;

std::optional<CStd> parse_std(std::string_view name) {
  if (name == "c89" || name == "c90") return CStd::C89;
  if (name == "c99") return CStd::C99;
  if (name == "c11") return CStd::C11;
  if (name == "c17" || name == "c18") return CStd::C17;
  if (name == "c23") return CStd::C23;
  return std::nullopt;
}

// Returns an ELF object assembled from the text, or nullopt after printing the errors. The object's line table uses the
// file name.
std::optional<ElfResult> assemble_object(std::string assembly, std::string asm_file) {
  DebugLineFiles debug_files{.source = std::move(asm_file), .directory = term::current_directory()};
  auto assembled = assemble_pep10({.debug_files = std::move(debug_files)}, {}, std::move(assembly));
  if (auto *elf = assembled.elf()) return std::move(*elf);
  term::print_diagnostics(assembled.diagnostics, assembled.context->sources());
  return std::nullopt;
}

// Adds compiler-rt and the symbols of the Pep/10 OS to the inputs. If the OS does not build, logs the errors and
// returns false.
bool add_standard_libraries(spdlog::logger &log, std::vector<pepp::link::LinkInput> &inputs) {
  const pepp::BuiltinRegistry books(pepp::TarFilesystemProvider::embedded());
  const auto book = books.find_book(pepp::edition_name(6));
  if (!book) {
    log.error("Failed to find the book with the Pep/10 OS");
    return false;
  }
  const auto os = term::link_os(log, *book, OSKind::Full, std::nullopt);
  if (!os.executable) return false;
  inputs.push_back({pep10_compiler_rt()});
  inputs.push_back({.source = os.executable->open(), .just_symbols = true});
  return true;
}

// Links the inputs with the user linker script into a program at the path. Logs the linker's messages, and returns
// false if the link has an error.
bool link_program(spdlog::logger &log, std::vector<pepp::link::LinkInput> inputs, const std::string &path) {
  inputs.push_back({pepp::link::LinkInput::Script{pepp::link::pep_user_script()}});
  const auto context = pepp::link::do_link({.inputs = std::move(inputs), .output = path});
  term::log_link_diagnostics(log, context);
  return context.ok();
}

} // namespace

CcTask::CcTask(Options opts) : _opts(std::move(opts)) {}

int CcTask::run() {
  if (_opts.input_file != "-" &&
      !term::check_reproducer_destination(_opts.pass_options.reproducer_file, _opts.input_file))
    return 1;
  const auto layout = term::parse_march(_opts.march);
  if (!layout) return 1;

  const auto cstd = parse_std(_opts.std_name);
  if (!cstd) {
    std::cerr << "error: unsupported C standard '" << _opts.std_name << "' (expected c89, c99, c11, c17, or c23)\n";
    return 1;
  }

  const bool compiles = _opts.stop_after_compiling;
  const bool assembles = _opts.stop_after_assembling && !compiles;
  const bool emits = !_opts.il_file.empty() || !_opts.asm_file.empty();
  // Without -c, -S or -o, --emit-il and --emit-asm stop cc from linking.
  const bool links = !compiles && !assembles && !(emits && _opts.output_file.empty());
  const bool needs_assembly = compiles || assembles || links || !_opts.asm_file.empty();

  const auto &pass_options = _opts.pass_options;
  // The backend needs legalized IL in TAC form, so the limit skips neither the legalization of a derived list nor
  // codegen preparation for assembly.
  std::vector<Pass> optional_passes = pass_options.passes;
  std::vector<Pass> required_passes;
  if (optional_passes.empty()) {
    optional_passes = ssa::optimization_passes(pass_options.level.value_or(ssa::OptimizationLevel::O0));
    required_passes = ssa::legalization_passes(*layout);
  }
  if (needs_assembly) {
    const std::vector<Pass> prepare = ssa::codegen_prepare_passes(*layout);
    required_passes.insert(required_passes.end(), prepare.begin(), prepare.end());
  }
  const auto passes = term::limit_passes(optional_passes, required_passes, pass_options);
  if (pass_options.print_pipeline) {
    term::print_pass_list(passes);
    return 0;
  }

  CompileOptions compile_opts;
  compile_opts.std = *cstd;
  for (const auto &dir : _opts.include_dirs) compile_opts.include_dirs.push_back({dir});

  CompileContext ctx(*layout, std::move(compile_opts));
  ctx.vfs().set_fallback(term::read_text);

  Preprocessor pp(ctx);
  for (const auto &def : _opts.defines) pp.define_cli(def);

  std::expected<void, PPError> opened;
  if (_opts.input_file == "-") {
    std::string stdin_text{std::istreambuf_iterator<char>(std::cin), std::istreambuf_iterator<char>()};
    opened = pp.open_string("<stdin>", std::move(stdin_text));
  } else {
    opened = pp.open_file(_opts.input_file);
  }

  ssa::Module module;
  compile_to_ssa(ctx, pp, opened, module);
  term::print_diagnostics(ctx.diagnostics(), ctx.sources());
  if (ctx.has_errors()) return 1;

  if (needs_assembly && _opts.march != "pep10") {
    std::cerr << "error: code generation supports only -march pep10\n";
    return 1;
  }

  // GCC writes default outputs to the current directory, so drop the input's directory.
  const std::string stem = std::filesystem::path(_opts.input_file).stem().string();
  std::string output_file = _opts.output_file;
  if (output_file.empty() && compiles) output_file = stem + ".s";
  else if (output_file.empty() && assembles) output_file = stem + ".o";
  else if (output_file.empty() && links) output_file = "a.out";
  for (const auto &file : {output_file, _opts.il_file, _opts.asm_file})
    if (!term::check_log_destination(pass_options.log_file, file)) return 1;

  const auto snapshots = pass_options.snapshots();
  ssa::PassContext context(ctx.sources(), pass_options.remarks);
  observe::PassLog log;
  std::string il;
  std::string assembly;
  try {
    term::run_pass_pipeline(module, passes, log, context, pass_options, snapshots);
    if (!_opts.il_file.empty()) il = ssa::to_string(module, ctx.sources());
    if (needs_assembly) assembly = backend::pep10::lower_to_assembly(module, _opts.max_assignments);
  } catch (const std::exception &error) {
    std::cerr << "error: " << error.what() << '\n';
    return 1;
  }

  std::optional<ElfResult> object;
  if (assembles || links) {
    object = assemble_object(assembly, stem + ".s");
    if (!object) return 1;
  }

  if (!term::write_pass_reports(log, pass_options, snapshots)) return 1;
  if (!_opts.il_file.empty() && !term::write_output(_opts.il_file, il)) return 1;
  if (!_opts.asm_file.empty() && !term::write_output(_opts.asm_file, assembly)) return 1;
  if (compiles && !term::write_output(output_file, assembly)) return 1;
  if (assembles && !term::write_output(output_file, bits::as_string_view(elf_bytes(*object)))) return 1;
  if (!links) return 0;

  spdlog::logger logger("cc", std::make_shared<spdlog::sinks::stderr_sink_mt>());
  logger.set_pattern("%l: %v");
  std::vector<pepp::link::LinkInput> inputs;
  inputs.push_back({pepp::link::LinkInput::Opened{stem + ".o", pepp::bts::OpenedInput{to_input_elf(*object)}}});
  if (!_opts.no_standard_libraries && !add_standard_libraries(logger, inputs)) return 1;
  return link_program(logger, std::move(inputs), output_file) ? 0 : 1;
}

void registerCc(CLI::App &app, task_factory_t &task, ::detail::SharedFlags &flags) {
  static CcTask::Options opts;
  static auto *cmd = app.add_subcommand("cc", "Compile and link a C source file");
  cmd->alias("pcc");
  cmd->allow_non_standard_option_names();

  cmd->add_option("file", opts.input_file, "C source file to compile ('-' for stdin)")->required();
  cmd->add_flag("-c,--compile", opts.stop_after_assembling, "Compile and assemble, but do not link");
  cmd->add_flag("-S,--assemble", opts.stop_after_compiling, "Compile to assembly, but do not assemble or link");
  cmd->add_option("-o,--output", opts.output_file, "Output file name ('-' for stdout with -c or -S)")
      ->option_text("<file>");
  cmd->add_flag("-nostdlib", opts.no_standard_libraries, "Do not link compiler-rt or the symbols of the OS");
  cmd->add_option("--emit-il", opts.il_file, "Write SSA IL to the file ('-' for stdout)")->option_text("<file>");
  cmd->add_option("--emit-asm", opts.asm_file, "Write assembly to the file ('-' for stdout)")->option_text("<file>");
  cmd->add_option("-march", opts.march, "Target architecture (rv32 or pep10)")
      ->default_val("pep10")
      ->option_text("<arch>");
  cmd->add_option("-std", opts.std_name, "C language standard (c89, c99, c11, c17, c23)")
      ->default_val("c23")
      ->option_text("<std>");
  cmd->add_option("-I", opts.include_dirs, "Add directory to include search path")
      ->option_text("<dir>")
      ->allow_extra_args(false);
  cmd->add_option("-D", opts.defines, "Define a macro (NAME or NAME=VALUE)")
      ->option_text("<macro>")
      ->allow_extra_args(false);
  cmd->add_option("--max-allocs-per-node", opts.max_assignments,
                  "Limit the register assignments kept at each node of the tree decomposition")
      ->capture_default_str()
      ->option_text("<count>");
  term::add_pass_options(*cmd, opts.pass_options);

  cmd->callback([&]() {
    flags.kind = ::detail::SharedFlags::Kind::TERM;
    task = [&]() { return std::make_unique<CcTask>(opts); };
  });
}

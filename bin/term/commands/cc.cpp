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
#include <algorithm>
#include <exception>
#include <expected>
#include <filesystem>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>
#include "core/compile/ir_tac/module.hpp"
#include "core/compile/ir_tac/pass_pipeline.hpp"
#include "core/driver/asmb_driver.hpp"
#include "core/driver/c_driver.hpp"
#include "core/driver/compiler_rt.hpp"
#include "core/driver/figure_build.hpp"
#include "core/formats/elf/packed_input_group.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/link/linker_passes.hpp"
#include "core/math/bitmanip/strings.hpp"
#include "core/resources/tar_filesystem_provider.hpp"
#include "core/version.hpp"
#include "frontend.hpp"
#include "link_os.hpp"

namespace {

using namespace pepp::tc;
using namespace pepp::tc::c;

// The language of an input file, chosen by its extension as in GCC.
enum class InputLanguage : u8 {
  C,
  Assembly,
  // Preprocess, then assemble. GCC names this language assembler-with-cpp.
  AssemblerWithCpp,
  TAC,
  // Any other input (e.g., an object, archive, linker script or -l<name> library).
  None,
};

InputLanguage language_of(const std::string &file) {
  const auto extension = std::filesystem::path(file).extension();
  // Even a -l input ending like a source file (e.g., -l:start.c) goes to the linker.
  if (file.starts_with("-l")) return InputLanguage::None;
  else if (file == "-" || extension == ".c") return InputLanguage::C;
  else if (extension == ".s" || extension == ".pep") return InputLanguage::Assembly;
  else if (extension == ".S") return InputLanguage::AssemblerWithCpp;
  else if (extension == ".pept") return InputLanguage::TAC;
  return InputLanguage::None;
}

// Returns GCC's name for a target without an operating system.
std::string_view target_machine(const DataLayout &layout) {
  return layout.arch == pepp::Architecture::RISCV ? "riscv32-elf" : "pep10-elf";
}

enum class LastStep : u8 { Preprocess, Compile, Assemble, Link };

LastStep last_step(const CcTask::Options &opts) {
  if (opts.stop_after_preprocessing || opts.preprocessor.dependencies.replaces_output()) return LastStep::Preprocess;
  else if (opts.stop_after_compiling) return LastStep::Compile;
  else if (opts.stop_after_assembling) return LastStep::Assemble;
  // Without -o, --emit-ast, --emit-tac and --emit-asm stop cc from linking.
  else if (opts.output_file.empty() && !(opts.ast_file.empty() && opts.tac_file.empty() && opts.asm_file.empty()))
    return LastStep::Compile;
  return LastStep::Link;
}

// Returns the -o file, GCC's default for the step, or "" if only the --emit options request output.
std::string output_name(const CcTask::Options &opts, LastStep step, const std::string &input_file) {
  if (!opts.output_file.empty()) return opts.output_file;
  else if (step == LastStep::Preprocess) return "-";
  else if (step == LastStep::Link) return "a.out";
  else if (step == LastStep::Assemble) return term::default_name(input_file, ".o");
  return opts.stop_after_compiling ? term::default_name(input_file, ".s") : "";
}

// Returns false after printing an error if an option giving one output file does not apply to exactly one input.
bool check_single_outputs(const CcTask::Options &opts, LastStep step) {
  const auto count = [&](InputLanguage language) {
    return std::ranges::count(opts.input_files, language, language_of);
  };
  const auto c_and_tac_files = count(InputLanguage::C) + count(InputLanguage::TAC);
  const auto source_files = c_and_tac_files + count(InputLanguage::Assembly) + count(InputLanguage::AssemblerWithCpp);
  if (step != LastStep::Link && !opts.output_file.empty() && source_files > 1) {
    std::cerr << "fatal error: cannot specify '-o' with '-c', '-S' or '-E' with multiple files\n"
                 "compilation terminated.\n";
    return false;
  } else if (!opts.ast_file.empty() && count(InputLanguage::C) != 1) {
    std::cerr << "error: '--emit-ast' requires exactly one C file\n";
    return false;
  } else if (c_and_tac_files == 1) return true;

  const std::pair<const char *, const std::string &> outputs[] = {{"--emit-tac", opts.tac_file},
                                                                  {"--emit-asm", opts.asm_file}};
  for (const auto &[option, file] : outputs)
    if (!file.empty()) {
      std::cerr << fmt::format("error: '{}' requires exactly one C or IL file\n", option);
      return false;
    }
  return true;
}

// GCC's -f options matching how cc already compiles, or leaving a program's behavior unchanged.
constexpr std::string_view ignored_f_options[] = {
    "data-sections", "diagnostics-color", "freestanding", "function-sections", "no-asynchronous-unwind-tables",
    "no-builtin", "no-common", "no-diagnostics-color", "no-exceptions", "no-pic", "no-pie", "no-stack-protector",
    "no-strict-aliasing", "no-strict-overflow", "no-unwind-tables", "omit-frame-pointer", "wrapv"};

// A GCC -f option turning a pass on. Its "no-" form turns the pass off.
struct PassFOption {
  std::string_view name;
  backend::CodeGenOptimizations flag;
};
constexpr PassFOption pass_f_options[] = {{"gcse-after-reload", backend::CodeGenOptimizations::RemoveRedundantLoads},
                                          {"peephole2", backend::CodeGenOptimizations::Peephole},
                                          {"reorder-blocks", backend::CodeGenOptimizations::ReorderBlocks}};

// Returns nullopt for a -g option that leaves debug info as it was (e.g., -gcolumn-info).
std::optional<bool> debug_info_setting(std::string_view name) {
  const auto level = name.starts_with("gdb") ? name.substr(3) : name;
  if (level == "0") return false;
  else if (level.empty() || level == "1" || level == "2" || level == "3") return true;
  else if (name == "dwarf" || name.starts_with("dwarf-")) return true;
  else return std::nullopt;
}

void add_gcc_options(CLI::App &command, CcTask::Options &opts) {
  command
      .add_option_function<std::vector<std::string>>(
          "-f",
          [&opts](const std::vector<std::string> &names) {
            for (const auto &name : names) {
              std::string_view positive_name = name;
              const bool enable = !positive_name.starts_with("no-");
              if (!enable) positive_name.remove_prefix(3);
              const auto option = std::ranges::find(pass_f_options, positive_name, &PassFOption::name);
              if (option != std::end(pass_f_options)) {
                using namespace bits;
                // A later -f<name> or -fno-<name> overrides an earlier one.
                opts.enabled_optimizations &= ~option->flag;
                opts.disabled_optimizations &= ~option->flag;
                if (enable) opts.enabled_optimizations |= option->flag;
                else opts.disabled_optimizations |= option->flag;
              } else if (!std::ranges::contains(ignored_f_options, std::string_view(name).substr(0, name.find('='))))
                throw CLI::ValidationError("-f" + name, "not supported");
            }
          },
          "'gcse-after-reload' enables redundant load removal, 'peephole2' enables the peephole pass, and "
          "'reorder-blocks' enables loop rotation. Add 'no-' to disable a pass. Ignore other options that leave "
          "programs unchanged, and reject the rest")
      ->option_text("<name>")
      ->allow_extra_args(false);
  command
      .add_option_function<std::vector<std::string>>(
          "-g",
          [&opts](const std::vector<std::string> &names) {
            for (const auto &name : names) opts.debug_info = debug_info_setting(name).value_or(opts.debug_info);
          },
          "Write debug info, unless the level is 0. Ignore other -g options (e.g., -gcolumn-info)")
      ->option_text("<level>")
      ->allow_extra_args(false);
  command.add_flag_callback("-pipe", [] {}, "Ignored");
}

// Writes the make rule of -MD or -MMD for a source file. Returns false after printing an error.
bool write_compile_dependencies(const CcTask::Options &opts, const CompileContext &ctx, const Preprocessor &pp,
                                const std::string &input_file) {
  const std::string object_file = term::default_name(input_file, ".o");
  const auto &dependencies = opts.preprocessor.dependencies;
  if (!opts.output_file.empty() && opts.output_file != "-")
    return term::write_dependencies(ctx, pp, dependencies, opts.output_file, opts.output_file);
  // Like GCC, a link without -o names the .d file a-<source>.d.
  const std::string prefix = last_step(opts) == LastStep::Link ? "a-" : "";
  return term::write_dependencies(ctx, pp, dependencies, object_file, prefix + object_file);
}

// Reads an IL file of a form that the passes accept. Returns false after printing an error.
bool read_tac(tac::Module &module, support::SourceFileTable &sources, const std::string &input_file,
              const std::string &march) {
  if (!term::parse_tac(module, sources, input_file, march)) return false;
  // The passes throw std::logic_error on IL in out-of-SSA or non-strict SSA form.
  else if (module.form != tac::TACForm::NonSSA && module.form != tac::TACForm::SSA) {
    std::cerr << fmt::format("{}: error: cannot compile IL in {} form\n", input_file, to_string(module.form));
    return false;
  }
  return true;
}

// Returns nullopt after printing an error. Also writes every syntax tree, IL and assembly file.
std::optional<DriverResult> compile_file(const CcTask::Options &opts, const Subtarget &subtarget,
                                         const CompileOptions &compile_options, CDriverOptions driver_options,
                                         const std::string &input_file, const std::string &output_file) {
  const bool is_tac = language_of(input_file) == InputLanguage::TAC;
  CompileContext ctx(subtarget, compile_options);
  Preprocessor pp(ctx);
  tac::Module module;
  std::expected<void, PPError> opened;
  if (!is_tac) opened = term::open_source(ctx, pp, opts.preprocessor, input_file);
  else if (!read_tac(module, ctx.sources(), input_file, opts.target.march)) return std::nullopt;
  const std::string source_name = term::display_name(input_file);
  driver_options.debug_files = {.source = source_name,
                                .directory = term::current_directory(),
                                .loc_directives = opts.debug_info,
                                .debug_info = opts.debug_info};
  std::string ast, tac;
  if (!is_tac && !opts.ast_file.empty()) driver_options.ast = &ast;
  if (!opts.tac_file.empty()) driver_options.tac = &tac;
  // An IL input keeps its locations without -g.
  driver_options.tac_options.debug_info = is_tac || opts.debug_info;
  std::optional<DriverResult> result;
  std::optional<std::string> exception_message;
  try {
    if (is_tac) result.emplace(compile_module(ctx.sources(), module, driver_options));
    else result.emplace(compile(ctx, pp, opened, driver_options));
  } catch (const std::logic_error &) {
    // Like GCC, print the diagnostics before run() reports the internal compiler error.
    term::print_diagnostics(ctx, ctx.diagnostics(), source_name);
    throw;
  } catch (const std::exception &error) {
    exception_message = error.what();
  }
  // Like GCC, report no assembler messages if cc does not assemble.
  const bool front_end_only = !result || (last_step(opts) == LastStep::Compile && result->formatted_source);
  term::print_diagnostics(ctx, front_end_only ? ctx.diagnostics() : result->diagnostics, source_name);
  if (!is_tac && !ctx.has_errors() && !write_compile_dependencies(opts, ctx, pp, input_file)) return std::nullopt;
  else if (exception_message) {
    std::cerr << "error: " << *exception_message << '\n';
    return std::nullopt;
  } else if (ctx.has_errors()) return std::nullopt;

  if (driver_options.ast && !term::write_output(opts.ast_file, ast)) return std::nullopt;
  if (!opts.tac_file.empty() && !term::write_output(opts.tac_file, tac)) return std::nullopt;
  if (result->formatted_source) {
    const std::string assembly = fmt::format("{}\n", fmt::join(*result->formatted_source, "\n"));
    if (!opts.asm_file.empty() && !term::write_output(opts.asm_file, assembly)) return std::nullopt;
    if (opts.stop_after_compiling && !term::write_output(output_file, assembly)) return std::nullopt;
  } else if (!result->ok()) return std::nullopt;
  return result;
}

// Returns the options with __ASSEMBLER__ defined ahead of -D and -U, so that -U can remove it.
term::PreprocessorOptions assembly_preprocessor_options(term::PreprocessorOptions options) {
  options.macros.insert(options.macros.begin(), {.text = "__ASSEMBLER__=1"});
  return options;
}

// Returns the text to assemble, after writing the make rule of a .S file. Returns nullopt after printing an error.
std::optional<std::string> assembly_text(const CcTask::Options &opts, const Subtarget &subtarget,
                                         const CompileOptions &compile_options, const std::string &file) {
  if (language_of(file) != InputLanguage::AssemblerWithCpp) {
    auto text = term::read_text(file);
    if (!text) std::cerr << fmt::format("error: cannot open source file '{}'\n", file);
    return text;
  }
  CompileContext ctx(subtarget, compile_options);
  Preprocessor pp(ctx);
  auto text = term::preprocess_source(ctx, pp, assembly_preprocessor_options(opts.preprocessor), file);
  if (text && !write_compile_dependencies(opts, ctx, pp, file)) return std::nullopt;
  return text;
}

// Returns nullopt after printing an error.
std::optional<DriverOptions> assembler_options(const Subtarget &subtarget, const asmb::DebugLineFiles &debug_files) {
  if (subtarget.layout.arch == pepp::Architecture::RISCV)
    return RISCVDriverOptions{.debug_files = debug_files, .extensions = subtarget.extensions};
  // Assembly files may call the book's macros, which `as` also defines.
  auto macros = pep10_book_macros(term::pep10_book());
  if (macros) return Pep10DriverOptions{.macros = std::move(*macros), .debug_files = debug_files};
  std::cerr << "error: " << macros.error() << '\n';
  return std::nullopt;
}

// Assembles a file and prints its messages. Returns nullopt if the assembler never runs.
std::optional<DriverResult> assemble_file(const CcTask::Options &opts, const Subtarget &subtarget,
                                          const CompileOptions &compile_options, const std::string &file) {
  auto text = assembly_text(opts, subtarget, compile_options, file);
  if (!text) return std::nullopt;
  const bool preprocessed = language_of(file) == InputLanguage::AssemblerWithCpp;
  const auto options = assembler_options(
      subtarget, {.source = file,
                  .directory = term::current_directory(),
                  .origin = preprocessed ? asmb::AssemblyOrigin::Preprocessor : asmb::AssemblyOrigin::File,
                  .debug_info = opts.debug_info});
  if (!options) return std::nullopt;
  auto result = assemble(*options, {}, std::move(*text));
  const auto presumed_location = [&result](const support::SourceLocation &where) {
    return result.context->line_directives().presumed_location(where.file, where.physical_line());
  };
  term::print_diagnostics(result.diagnostics, result.context->sources(), term::display_name(file),
                          term::least_severity(compile_options), presumed_location);
  return result;
}

// Returns the files of the resource directory. If opening it fails, logs an error and returns null.
std::unique_ptr<pepp::bts::FilesystemProvider> open_resource_dir(spdlog::logger &log, const std::string &path) {
  std::error_code error;
  if (!std::filesystem::exists(path, error)) {
    log.error("cannot find the resource directory '{}'", path);
    return nullptr;
  }
  auto files = pepp::open_figure_filesystem(path);
  if (files) return std::move(*files);
  log.error("cannot open the archive '{}': {}", path, pepp::bts::TarError::to_string(files.error().code));
  return nullptr;
}

// Returns false after logging an error.
bool add_standard_libraries(spdlog::logger &log, const CcTask::Options &opts, const Subtarget &subtarget,
                            StandardLibraries libraries, std::vector<pepp::link::LinkInput> &inputs) {
  std::unique_ptr<pepp::bts::FilesystemProvider> external;
  const std::string &resource_dir = opts.preprocessor.resource_dir;
  if (!resource_dir.empty()) {
    external = open_resource_dir(log, resource_dir);
    if (!external) return false;
  }
  LinkedOS os;
  if (libraries.os_symbols) {
    os = term::link_os(log, term::pep10_book(), OSKind::Full, std::nullopt);
    if (!os.executable) return false;
  }
  auto result = pepp::tc::add_standard_libraries(std::move(inputs), subtarget, os, external.get(), libraries);
  if (!result) {
    const std::string prefix = resource_dir.empty() ? "" : resource_dir + ": ";
    log.error("{}{}", prefix, result.error());
    return false;
  }
  inputs = std::move(*result);
  return true;
}

// Links the inputs into a program at the path. Logs the linker's messages and returns false if the link has an error.
bool link_program(spdlog::logger &log, const CcTask::Options &opts, const Subtarget &subtarget,
                  std::vector<pepp::link::LinkInput> inputs, const std::string &path) {
  using Script = pepp::link::LinkInput::Script;
  // Without -T, a RISC-V link uses the linker's default script.
  if (!opts.linker_script.empty()) inputs.push_back({Script{std::filesystem::path(opts.linker_script)}});
  else if (subtarget.layout.arch == pepp::Architecture::PEP10)
    inputs.push_back({Script{pepp::link::pep_user_script()}});
  const auto context =
      pepp::link::do_link({.inputs = std::move(inputs), .library_path = opts.library_path, .output = path});
  term::log_link_diagnostics(log, context);
  return context.ok();
}

} // namespace

CcTask::CcTask(Options opts) : _opts(std::move(opts)) {}

int CcTask::run() try {
  const auto target = term::parse_target(_opts.target);
  if (!target) return 1;

  const std::string version =
      fmt::format("{}.{}.{}", about::g_MAJOR_VERSION(), about::g_MINOR_VERSION(), about::g_PATCH_VERSION());
  std::string answer;
  if (_opts.dump_version) answer = version;
  else if (_opts.dump_machine) answer = target_machine(target->layout);
  else if (_opts.print_version) answer = "cc (Pepp) " + version;
  if (!answer.empty()) {
    std::cout << answer << '\n';
    return 0;
  }
  if (_opts.verbose) std::cerr << fmt::format("Target: {}\nPepp version {}\n", target_machine(target->layout), version);
  if (_opts.input_files.empty()) {
    if (_opts.verbose) return 0;
    std::cerr << "fatal error: no input files\ncompilation terminated.\n";
    return 1;
  }

  const auto compile_options = _opts.preprocessor.compile_options();
  if (!compile_options) return 1;

  const LastStep step = last_step(_opts);
  const bool writes_assembly = _opts.stop_after_compiling || !_opts.asm_file.empty();
  const tac::OptimizationLevel level = _opts.pipeline.level.value_or(tac::OptimizationLevel::O0);
  CDriverOptions driver_options{.level = level,
                                .opt_bisect = _opts.pipeline.opt_bisect,
                                .formatting = {.source = writes_assembly},
                                .needs_tac = writes_assembly || !_opts.tac_file.empty() || step > LastStep::Compile,
                                .needs_object =
                                    step > LastStep::Compile || (step == LastStep::Compile && writes_assembly),
                                .verify_each = _opts.pipeline.verify_each};
  using namespace bits;
  auto &codegen_options = driver_options.codegen_options;
  codegen_options.max_assignments = _opts.max_assignments.value_or(codegen_options.max_assignments);
  codegen_options.optimizations &= ~_opts.disabled_optimizations;
  codegen_options.optimizations |= _opts.enabled_optimizations;
  if (level >= tac::OptimizationLevel::O1) term::print_pass_messages(tac::optimization_passes(level), _opts.pipeline);
  // --opt-bisect and --opt-disable can leave out a required pass. Fail before compiling any file.
  std::vector<Pass> passes;
  try {
    passes = driver_options.needs_object ? tac::default_passes(level, target->layout, driver_options.opt_bisect)
                                         : tac::build_module_optimization_pipeline(level, driver_options.opt_bisect);
    tac::check_pass_pipeline(passes);
  } catch (const std::invalid_argument &error) {
    std::cerr << fmt::format("error: {}\n", error.what());
    return 1;
  }
  if (_opts.pipeline.print_pipeline) {
    term::print_pass_list(passes);
    return 0;
  } else if (!check_single_outputs(_opts, step)) return 1;

  // Like GCC, process the remaining files after one fails, but do not link.
  bool ok = true;
  std::vector<pepp::link::LinkInput> inputs;
  const bool default_libraries = !_opts.no_standard_libraries && !_opts.no_default_libraries;
  const bool is_pep10 = target->layout.arch == pepp::Architecture::PEP10;
  StandardLibraries libraries{.libc = default_libraries,
                              .compiler_rt = default_libraries,
                              .os_symbols = default_libraries && is_pep10,
                              .start_files = !_opts.no_standard_libraries && !_opts.no_start_files,
                              .debug_info = _opts.debug_info};
  for (const auto &file : _opts.input_files) {
    const auto language = language_of(file);
    if (language == InputLanguage::None) {
      if (step != LastStep::Link) {
        // Like GCC, warn only about unused files.
        if (!file.starts_with("-l"))
          std::cerr << fmt::format("warning: {}: linker input file unused because linking not done\n", file);
      } else if (file == "-lc") libraries.libc = true;
      else if (file == "-lgcc" || file == "-lpepp") libraries.compiler_rt = true;
      // Pepp has no math library, so -lm adds nothing.
      else if (file != "-lm") inputs.push_back({std::filesystem::path(file)});
      continue;
    } else if (language == InputLanguage::Assembly && step <= LastStep::Compile) continue;
    else if (language == InputLanguage::TAC && step == LastStep::Preprocess) continue;
    // Only C and IL inputs use the --emit options, so without -S skip a .S file.
    else if (language == InputLanguage::AssemblerWithCpp && step == LastStep::Compile && !_opts.stop_after_compiling)
      continue;

    const bool with_cpp = language == InputLanguage::AssemblerWithCpp;
    const LastStep file_step = with_cpp && step == LastStep::Compile ? LastStep::Preprocess : step;
    const std::string output_file = output_name(_opts, file_step, file);
    if (file_step == LastStep::Preprocess) {
      const auto options = with_cpp ? assembly_preprocessor_options(_opts.preprocessor) : _opts.preprocessor;
      ok = term::preprocess_file(*target, *compile_options, options, file, output_file) && ok;
      continue;
    }
    auto result = language == InputLanguage::C || language == InputLanguage::TAC
                      ? compile_file(_opts, *target, *compile_options, driver_options, file, output_file)
                      : assemble_file(_opts, *target, *compile_options, file);
    if (!result) {
      ok = false;
      continue;
    } else if (step == LastStep::Compile) continue;

    auto *elf = result->elf();
    if (!elf) ok = false;
    else if (step == LastStep::Assemble)
      ok = term::write_output(output_file, bits::as_string_view(elf_bytes(*elf))) && ok;
    else
      inputs.push_back(
          {pepp::link::LinkInput::Opened{term::default_name(file, ".o"), pepp::bts::OpenedInput{to_input_elf(*elf)}}});
  }
  if (!ok) return 1;
  else if (step != LastStep::Link) return 0;

  auto logger = term::stderr_logger("cc");
  if (!add_standard_libraries(logger, _opts, *target, libraries, inputs)) return 1;
  return link_program(logger, _opts, *target, std::move(inputs), output_name(_opts, step, "")) ? 0 : 1;
} catch (const std::logic_error &error) {
  std::cerr << fmt::format("internal compiler error: {}\n", error.what());
  return 4; // GCC's ICE_EXIT_CODE.
}

void registerCc(CLI::App &app, task_factory_t &task, ::detail::SharedFlags &flags) {
  static CcTask::Options opts;
  static auto *cmd = app.add_subcommand("cc", "Compile and link C and assembly files");
  cmd->alias("pcc");
  cmd->allow_non_standard_option_names();

  // cc links files and -l libraries in command-line order, so run both callbacks during parsing.
  const auto append_inputs = [](std::string prefix) {
    return [prefix](const std::vector<std::string> &names) {
      for (const auto &name : names) opts.input_files.push_back(prefix + name);
    };
  };
  cmd->add_option_function<std::vector<std::string>>(
         "files", append_inputs(""),
         "C (.c or '-' for stdin) and assembly (.s or .pep) sources. Other files go to the linker")
      ->option_text("<file>...")
      ->trigger_on_parse();
  cmd->add_flag("-E,--preprocess", opts.stop_after_preprocessing, "Preprocess, but do not compile");
  cmd->add_flag("-c,--compile", opts.stop_after_assembling, "Compile and assemble, but do not link");
  cmd->add_flag("-S,--assemble", opts.stop_after_compiling, "Compile to assembly, but do not assemble or link");
  cmd->add_option("-o,--output", opts.output_file, "Output file name ('-' for stdout with -E, -S or -c)")
      ->option_text("<file>");
  cmd->add_flag("-nostdlib", opts.no_standard_libraries,
                "Do not link the startup file, libc, compiler-rt or the symbols of the OS");
  cmd->add_flag("-nostartfiles", opts.no_start_files, "Do not link the startup file");
  cmd->add_flag("-nodefaultlibs", opts.no_default_libraries, "Do not link libc, compiler-rt or the symbols of the OS");
  cmd->add_option("-L", opts.library_path, "Add directory to library search path")
      ->option_text("<dir>")
      ->allow_extra_args(false);
  cmd->add_option_function<std::vector<std::string>>("-l", append_inputs("-l"),
                                                     "Link lib<name>.a from the -L directories. Link Pepp's libc for c "
                                                     "and its compiler-rt for gcc or pepp. Ignore m")
      ->option_text("<name>")
      ->allow_extra_args(false)
      ->trigger_on_parse();
  cmd->add_option("-T", opts.linker_script, "Link with this linker script instead of the default one")
      ->option_text("<file>");
  cmd->add_option("--emit-ast", opts.ast_file, "Write the C syntax tree to the file ('-' for stdout)")
      ->option_text("<file>");
  cmd->add_option("--emit-tac", opts.tac_file,
                  "Write IL to the file ('-' for stdout) after the optimization passes. To inspect the passes, "
                  "write IL at -O0 and run them with tac")
      ->option_text("<file>");
  cmd->add_option("--emit-asm", opts.asm_file, "Write assembly to the file ('-' for stdout)")->option_text("<file>");
  term::add_target_options(*cmd, opts.target);
  term::add_preprocessor_options(*cmd, opts.preprocessor);
  cmd->add_option("--max-allocs-per-node", opts.max_assignments,
                  fmt::format("Limit the register assignments kept at each node of the tree decomposition (default: "
                              "{} at -O0, {} at -O1, {} at -O2)",
                              backend::default_codegen_options(tac::OptimizationLevel::O0).max_assignments,
                              backend::default_codegen_options(tac::OptimizationLevel::O1).max_assignments,
                              backend::default_codegen_options(tac::OptimizationLevel::O2).max_assignments))
      ->option_text("<count>");
  term::add_pipeline_options(*cmd, opts.pipeline);
  add_gcc_options(*cmd, opts);
  cmd->add_flag("--version", opts.print_version, "Print the version and exit");
  cmd->add_flag("-dumpversion", opts.dump_version, "Print the version number and exit");
  cmd->add_flag("-dumpmachine", opts.dump_machine, "Print the target machine and exit");
  cmd->add_flag("-v", opts.verbose, "Print the target and version to stderr");

  cmd->callback([&]() {
    flags.kind = ::detail::SharedFlags::Kind::TERM;
    task = [&]() { return std::make_unique<CcTask>(opts); };
  });
}

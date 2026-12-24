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
#include "core/compile/diagnostic/severity.hpp"
#include "core/compile/observe/pass_log.hpp"
#include "core/compile/pass.hpp"
#include "core/compile/ir_ssa/il_form.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ir_ssa/pass_manager.hpp"
#include "core/compile/ir_ssa/pass_pipeline.hpp"
#include "core/compile/ralloc/register_assignment.hpp"
#include "core/driver/asmb_driver.hpp"
#include "core/driver/c_driver.hpp"
#include "core/driver/compiler_rt.hpp"
#include "core/driver/figure_build.hpp"
#include "core/formats/ar/packed_archive.hpp"
#include "core/formats/elf/packed_input_group.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/langs/ssa/printer.hpp"
#include "core/link/linker_passes.hpp"
#include "core/math/bitmanip/strings.hpp"
#include "core/resources/crt/crt.hpp"
#include "core/resources/figures/tar_filesystem_provider.hpp"
#include "frontend.hpp"
#include "link_os.hpp"

namespace {

using namespace pepp::tc;
using namespace pepp::tc::c;

// The language of an input file, chosen by its extension as in GCC.
enum class InputLanguage : u8 {
  C,
  Assembly,
  // Any other file (e.g., an object, archive or linker script). The linker reads it unchanged.
  None,
};

InputLanguage language_of(const std::string &file) {
  const auto extension = std::filesystem::path(file).extension();
  if (file == "-" || extension == ".c") return InputLanguage::C;
  else if (extension == ".s" || extension == ".pep") return InputLanguage::Assembly;
  return InputLanguage::None;
}

enum class LastStep : u8 { Preprocess, Compile, Assemble, Link };

LastStep last_step(const CcTask::Options &opts) {
  if (opts.stop_after_preprocessing || opts.preprocessor.dependencies.replaces_output()) return LastStep::Preprocess;
  else if (opts.stop_after_compiling) return LastStep::Compile;
  else if (opts.stop_after_assembling) return LastStep::Assemble;
  // Without -o, --emit-il and --emit-asm stop cc from linking.
  else if (opts.output_file.empty() && !(opts.il_file.empty() && opts.asm_file.empty())) return LastStep::Compile;
  return LastStep::Link;
}

// Returns the -o file, or GCC's default for the step. If only --emit-il and --emit-asm request output, returns an empty
// string.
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
  const auto c_files = count(InputLanguage::C);
  if (step != LastStep::Link && !opts.output_file.empty() && c_files + count(InputLanguage::Assembly) > 1) {
    std::cerr << "error: cannot specify '-o' with '-c', '-S' or '-E' with multiple files\n";
    return false;
  } else if (c_files == 1) return true;

  const std::pair<const char *, const std::string &> outputs[] = {{"--emit-il", opts.il_file},
                                                                  {"--emit-asm", opts.asm_file},
                                                                  {"--save-log", opts.pass_options.log_file},
                                                                  {"--reproducer", opts.pass_options.reproducer_file}};
  for (const auto &[option, file] : outputs)
    if (!file.empty()) {
      std::cerr << fmt::format("error: '{}' requires exactly one C file\n", option);
      return false;
    }
  return true;
}

Severity least_severity(const CompileOptions &options) {
  return options.suppress_warnings ? Severity::Error : Severity::Note;
}

// GCC's -f options matching how cc already compiles, or leaving a program's behavior unchanged.
constexpr std::string_view ignored_f_options[] = {
    "data-sections", "diagnostics-color", "freestanding", "function-sections", "no-asynchronous-unwind-tables",
    "no-builtin", "no-common", "no-diagnostics-color", "no-exceptions", "no-pic", "no-pie", "no-stack-protector",
    "no-strict-aliasing", "no-strict-overflow", "no-unwind-tables", "omit-frame-pointer", "wrapv"};

// A GCC -f option turning a pass on. Its "no-" form turns the pass off.
struct PassFOption {
  std::string_view name;
  std::optional<bool> CcTask::Options::*member;
};
constexpr PassFOption pass_f_options[] = {{"gcse-after-reload", &CcTask::Options::remove_redundant_loads},
                                          {"peephole2", &CcTask::Options::peephole},
                                          {"reorder-blocks", &CcTask::Options::reorder_blocks}};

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
              if (option != std::end(pass_f_options)) opts.*(option->member) = enable;
              else if (!std::ranges::contains(ignored_f_options, std::string_view(name).substr(0, name.find('='))))
                throw CLI::ValidationError("-f" + name, "not supported");
            }
          },
          "'gcse-after-reload' enables redundant load removal, 'peephole2' enables the peephole pass, and "
          "'reorder-blocks' enables loop rotation. Add 'no-' to disable a pass. Ignore other options that leave "
          "programs unchanged, and reject the rest")
      ->option_text("<name>")
      ->allow_extra_args(false);
  command.add_option_function<std::vector<std::string>>(
             "-g", [](const auto &) {}, "Ignored")
      ->option_text("<level>")
      ->allow_extra_args(false);
  command.add_flag_callback("-pipe", [] {}, "Ignored");
}

// The settings for compiling each C file.
struct CompileSettings {
  DataLayout layout;
  CompileOptions options;
  std::vector<Pass> passes;
  backend::pep10::CodeGenOptions codegen_options;
  bool needs_object = false;
};

// Returns the limit on register assignments for an optimization level. A lower limit compiles faster to larger code.
std::size_t default_max_assignments(ssa::OptimizationLevel level) {
  switch (level) {
  case ssa::OptimizationLevel::O0: return 100;
  case ssa::OptimizationLevel::O1: return 1000;
  case ssa::OptimizationLevel::O2: break;
  }
  return ralloc::default_max_assignments;
}

// Writes the make rule of -MD or -MMD for a compiled file. Returns false after printing an error.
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

// Returns nullopt after printing an error. Also writes the pass reports and every IL and assembly file.
std::optional<DriverResult> compile_file(const CcTask::Options &opts, const CompileSettings &settings,
                                         const std::string &input_file, const std::string &output_file) {
  const auto &pass_options = opts.pass_options;
  for (const auto &file : {output_file, opts.il_file, opts.asm_file})
    if (!term::check_log_destination(pass_options.log_file, file)) return std::nullopt;

  CompileContext ctx(settings.layout, settings.options);
  Preprocessor pp(ctx);
  const auto opened = term::open_source(ctx, pp, opts.preprocessor, input_file);
  const std::string source_name = term::display_name(input_file);
  const auto snapshots = pass_options.snapshots();
  ssa::PassContext context(ctx.sources(), pass_options.remarks);
  observe::PassLog log;
  std::string il;
  DriverResult result;
  try {
    ssa::Module module;
    compile_to_ssa(ctx, pp, opened, module);
    term::print_diagnostics(ctx.diagnostics(), ctx.sources());
    if (ctx.has_errors() || !write_compile_dependencies(opts, ctx, pp, input_file)) return std::nullopt;
    term::run_pass_pipeline(module, settings.passes, log, context, pass_options, snapshots);
    if (!opts.il_file.empty()) il = ssa::to_string(module, ctx.sources());
    if (settings.needs_object) {
      auto object =
          lower_to_object(module, {.source = source_name, .directory = term::current_directory()},
                          {.source = opts.stop_after_compiling || !opts.asm_file.empty()}, settings.codegen_options);
      if (!object) {
        term::print_diagnostics(object.error(), ctx.sources(), source_name, least_severity(settings.options));
        return std::nullopt;
      }
      result = std::move(*object);
    }
  } catch (const std::exception &error) {
    std::cerr << "error: " << error.what() << '\n';
    return std::nullopt;
  }

  if (!term::write_pass_reports(log, pass_options, snapshots)) return std::nullopt;
  if (!opts.il_file.empty() && !term::write_output(opts.il_file, il)) return std::nullopt;
  if (result.formatted_source) {
    const std::string assembly = fmt::format("{}\n", fmt::join(*result.formatted_source, "\n"));
    if (!opts.asm_file.empty() && !term::write_output(opts.asm_file, assembly)) return std::nullopt;
    if (opts.stop_after_compiling && !term::write_output(output_file, assembly)) return std::nullopt;
  }
  return result;
}

// Returns nullopt after printing an error if the source or the book's macros cannot be read.
std::optional<DriverResult> assemble_file(const std::string &file) {
  auto text = term::read_text(file);
  if (!text) {
    std::cerr << fmt::format("error: cannot open source file '{}'\n", file);
    return std::nullopt;
  }
  // Assembly files may call the book's macros, which `as` also defines.
  auto macros = pep10_book_macros(term::pep10_book());
  if (!macros) {
    std::cerr << "error: " << macros.error() << '\n';
    return std::nullopt;
  }
  const Pep10DriverConfig config{.macros = std::move(*macros),
                                 .debug_files = {.source = file, .directory = term::current_directory()}};
  return assemble_pep10(config, {}, std::move(*text));
}

// Returns the files of the resource directory. If the path does not exist, logs an error and returns null.
std::unique_ptr<pepp::BuiltinRegistry::FilesystemProvider> open_resource_dir(spdlog::logger &log,
                                                                             const std::string &path) {
  std::error_code error;
  if (std::filesystem::exists(path, error)) return pepp::make_figure_filesystem(path);
  log.error("cannot find the resource directory '{}'", path);
  return nullptr;
}

// Adds compiler-rt, the OS's symbols and, without -nostartfiles, crt1.o to the inputs. Returns false if one fails.
bool add_standard_libraries(spdlog::logger &log, const CcTask::Options &opts,
                            std::vector<pepp::link::LinkInput> &inputs) {
  std::unique_ptr<pepp::BuiltinRegistry::FilesystemProvider> external;
  if (!opts.resource_dir.empty()) {
    external = open_resource_dir(log, opts.resource_dir);
    if (!external) return false;
  }
  if (!external) inputs.push_back({pep10_compiler_rt()});
  else if (auto archive = build_pep10_compiler_rt(*external)) inputs.push_back({std::move(*archive)});
  else {
    log.error("cannot build compiler-rt from '{}': {}", opts.resource_dir, archive.error());
    return false;
  }
  const auto os = term::link_os(log, term::pep10_book(), OSKind::Full, std::nullopt);
  if (!os.executable) return false;
  inputs.push_back({.source = os.executable->open(), .just_symbols = true});
  if (opts.no_start_files) return true;
  const auto *files = external ? external.get() : &pepp::crt::sources();
  auto crt1 = build_pep10_crt1(*files);
  if (!crt1) {
    log.error("cannot build crt1: {}", crt1.error());
    return false;
  }
  // Link crt1.o first, since the OS calls address 0.
  inputs.insert(inputs.begin(), std::move(*crt1));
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
  const auto layout = term::parse_march(_opts.march);
  if (!layout) return 1;

  const auto compile_options = _opts.preprocessor.compile_options();
  if (!compile_options) return 1;

  const LastStep step = last_step(_opts);
  CompileSettings settings{.layout = *layout, .options = *compile_options};
  const bool writes_assembly = _opts.stop_after_compiling || !_opts.asm_file.empty();
  settings.needs_object = step > LastStep::Compile || (step == LastStep::Compile && writes_assembly);

  const auto &pass_options = _opts.pass_options;
  const ssa::OptimizationLevel level = pass_options.level.value_or(ssa::OptimizationLevel::O0);
  const bool optimizes = level >= ssa::OptimizationLevel::O1;
  settings.codegen_options = {.max_assignments = _opts.max_assignments.value_or(default_max_assignments(level)),
                              .reorder_blocks = _opts.reorder_blocks.value_or(optimizes),
                              .remove_redundant_loads = _opts.remove_redundant_loads.value_or(optimizes),
                              .peephole = _opts.peephole.value_or(optimizes)};
  // --pass-limit must not skip the passes that give the backend legal IL in TAC form.
  std::vector<Pass> optional_passes = pass_options.passes;
  std::vector<Pass> required_passes;
  if (optional_passes.empty()) {
    optional_passes = ssa::optimization_passes(level);
    required_passes = ssa::legalization_passes(*layout);
  }
  if (settings.needs_object) {
    const std::vector<Pass> prepare = ssa::codegen_prepare_passes(level, *layout);
    required_passes.insert(required_passes.end(), prepare.begin(), prepare.end());
  }
  settings.passes = term::limit_passes(optional_passes, pass_options);
  // --pass-limit can end the list outside SSA form, which the required passes reject.
  if (settings.passes.size() < optional_passes.size()) {
    std::vector<ssa::IlForm> forms;
    try {
      forms = ssa::check_pass_pipeline(settings.passes);
    } catch (const std::invalid_argument &error) {
      std::cerr << "error: " << error.what() << '\n';
      return 1;
    }
    const auto repair = ssa::ssa_repair_passes(forms.empty() ? ssa::IlForm::General : forms.back());
    settings.passes.insert(settings.passes.end(), repair.begin(), repair.end());
  }
  settings.passes.insert(settings.passes.end(), required_passes.begin(), required_passes.end());
  if (pass_options.print_pipeline) {
    term::print_pass_list(settings.passes);
    return 0;
  } else if (settings.needs_object && _opts.march != "pep10") {
    std::cerr << "error: code generation supports only -march pep10\n";
    return 1;
  } else if (!check_single_outputs(_opts, step)) return 1;
  for (const auto &file : _opts.input_files)
    if (file != "-" && !term::check_reproducer_destination(pass_options.reproducer_file, file)) return 1;

  // Like GCC, process the remaining files after one fails, but do not link.
  bool ok = true;
  std::vector<pepp::link::LinkInput> inputs;
  for (const auto &file : _opts.input_files) {
    const auto language = language_of(file);
    if (language == InputLanguage::None) {
      if (step == LastStep::Link) inputs.push_back({std::filesystem::path(file)});
      else std::cerr << fmt::format("warning: {}: linker input file unused because linking not done\n", file);
      continue;
    } else if (language == InputLanguage::Assembly && step <= LastStep::Compile) continue;

    const std::string output_file = output_name(_opts, step, file);
    if (step == LastStep::Preprocess) {
      ok = term::preprocess_file(settings.layout, settings.options, _opts.preprocessor, file, output_file) && ok;
      continue;
    }
    auto result = language == InputLanguage::C ? compile_file(_opts, settings, file, output_file) : assemble_file(file);
    if (!result) {
      ok = false;
      continue;
    } else if (step == LastStep::Compile) continue;

    term::print_diagnostics(result->diagnostics, result->context->sources(), term::display_name(file),
                            least_severity(settings.options));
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
  if (!_opts.no_standard_libraries && !add_standard_libraries(logger, _opts, inputs)) return 1;
  return link_program(logger, std::move(inputs), output_name(_opts, step, "")) ? 0 : 1;
}

void registerCc(CLI::App &app, task_factory_t &task, ::detail::SharedFlags &flags) {
  static CcTask::Options opts;
  static auto *cmd = app.add_subcommand("cc", "Compile and link C and assembly files");
  cmd->alias("pcc");
  cmd->allow_non_standard_option_names();

  cmd->add_option("files", opts.input_files,
                  "C (.c or '-' for stdin) and assembly (.s or .pep) sources. Other files go to the linker")
      ->required()
      ->option_text("<file>...");
  cmd->add_flag("-E,--preprocess", opts.stop_after_preprocessing, "Preprocess, but do not compile");
  cmd->add_flag("-c,--compile", opts.stop_after_assembling, "Compile and assemble, but do not link");
  cmd->add_flag("-S,--assemble", opts.stop_after_compiling, "Compile to assembly, but do not assemble or link");
  cmd->add_option("-o,--output", opts.output_file, "Output file name ('-' for stdout with -E, -S or -c)")
      ->option_text("<file>");
  cmd->add_flag("-nostdlib", opts.no_standard_libraries,
                "Do not link the startup file, compiler-rt or the symbols of the OS");
  cmd->add_flag("-nostartfiles", opts.no_start_files, "Do not link the startup file");
  cmd->add_option("-resource-dir", opts.resource_dir,
                  "Build the runtime from a directory, .tar or .tar.zst with the layout of Pepp's core/crt")
      ->option_text("<path>");
  cmd->add_option("--emit-il", opts.il_file, "Write SSA IL to the file ('-' for stdout)")->option_text("<file>");
  cmd->add_option("--emit-asm", opts.asm_file, "Write assembly to the file ('-' for stdout)")->option_text("<file>");
  cmd->add_option("-march", opts.march, "Target architecture (rv32 or pep10)")
      ->default_val("pep10")
      ->option_text("<arch>");
  term::add_preprocessor_options(*cmd, opts.preprocessor);
  cmd->add_option("--max-allocs-per-node", opts.max_assignments,
                  fmt::format("Limit the register assignments kept at each node of the tree decomposition (default: "
                              "{} at -O0, {} at -O1, {} at -O2)",
                              default_max_assignments(ssa::OptimizationLevel::O0),
                              default_max_assignments(ssa::OptimizationLevel::O1),
                              default_max_assignments(ssa::OptimizationLevel::O2)))
      ->option_text("<count>");
  term::add_pass_options(*cmd, opts.pass_options);
  add_gcc_options(*cmd, opts);

  cmd->callback([&]() {
    flags.kind = ::detail::SharedFlags::Kind::TERM;
    task = [&]() { return std::make_unique<CcTask>(opts); };
  });
}

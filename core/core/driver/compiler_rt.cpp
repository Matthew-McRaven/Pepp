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

#include "core/driver/compiler_rt.hpp"
#include <algorithm>
#include <filesystem>
#include <fmt/format.h>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/diagnostic/format.hpp"
#include "core/compile/ir_tac/pass_pipeline.hpp"
#include "core/compile/target/subtarget.hpp"
#include "core/driver/asmb_driver.hpp"
#include "core/driver/c_driver.hpp"
#include "core/driver/figure_build.hpp"
#include "core/formats/ar/extract_symbols.hpp"
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_io.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/resources/crt/crt.hpp"

namespace pepp::tc {
namespace {

using Files = bts::FilesystemProvider;

// TODO: build all of compiler-rt once the back end supports 64-bit integers.
bool is_supported_by_riscv(std::string_view library, std::string_view stem) {
  return library != "compiler-rt" || stem.ends_with("si3") || stem.ends_with("si4");
}

// Returns the path of the source file for each stem.
std::map<std::string, std::string> source_paths(const Files &files, const std::string &library, Architecture arch) {
  std::map<std::string, std::string> ret;
  const auto add = [&](const std::string &directory, std::string_view extension) {
    for (const auto &path : files.enumerate_files(directory))
      if (const std::filesystem::path file(path); file.extension() == extension)
        ret.insert_or_assign(file.stem().string(), path);
  };
  add(library, ".c");
  // A file for the target replaces the generic one of the same name.
  if (arch == Architecture::PEP10) add(library + "/pep10", ".pep");
  else {
    add(library + "/riscv", ".c");
    std::erase_if(ret, [&](const auto &source) { return !is_supported_by_riscv(library, source.first); });
  }
  return ret;
}

std::string first_error(const DiagnosticTable &diagnostics, const support::SourceFileTable &sources,
                        const std::string &path) {
  const auto text = format_diagnostics(diagnostics, sources, path, Severity::Error);
  return text.substr(0, text.find('\n'));
}

std::expected<DriverResult, std::string> compile_to_object(const Files &files, const std::string &path,
                                                           const Subtarget &target, bool debug_info) {
  c::CompileContext ctx(target);
  ctx.vfs().set_fallback(files);

  c::Preprocessor pp(ctx);
  // A std::logic_error marks a bug in the compiler, so let it propagate.
  try {
    return compile(ctx, pp, pp.open_file(path),
                   {.level = tac::OptimizationLevel::O2, .debug_files = {.source = path, .debug_info = debug_info}});
  } catch (const std::runtime_error &error) {
    return std::unexpected(fmt::format("{}: {}", path, error.what()));
  }
}

std::expected<DriverResult, std::string> assemble_file(const Files &files, const std::string &path,
                                                       const Subtarget &target, bool debug_info) {
  auto source = files.read_file(path);
  if (!source) return std::unexpected(fmt::format("{} is missing", path));
  const asmb::DebugLineFiles debug_files{.source = path, .debug_info = debug_info};
  if (target.layout.arch == Architecture::PEP10)
    return assemble_pep10({.debug_files = debug_files}, {}, std::move(*source));
  return assemble_riscv({.debug_files = debug_files, .extensions = target.extensions}, {}, std::move(*source));
}

// Returns an ELF object built from C or assembly source.
std::expected<asmb::ElfResult, std::string> build_object(const Files &files, const std::string &path,
                                                         const Subtarget &target, bool debug_info) {
  auto result = path.ends_with(".c") ? compile_to_object(files, path, target, debug_info)
                                     : assemble_file(files, path, target, debug_info);
  if (!result) return std::unexpected(result.error());
  else if (auto *elf = result->elf()) return std::move(*elf);
  return std::unexpected(first_error(result->diagnostics, result->context->sources(), path));
}

// Routines whose Pep/10 assembly takes other arguments than int_lib.h declares.
constexpr std::string_view assembly_only_stems[] = {"udivmodhi4", "udivmodsi4"};

// Returns the stem of a routine used by the object but callable only from assembly, or nullopt if there is none.
std::optional<std::string_view> find_assembly_only_use(const bts::AnyInputElf &elf,
                                                       const std::map<std::string, std::string> &paths) {
  const auto used = bts::undefined_globals(elf);
  const auto is_used = [&](std::string_view stem) {
    const auto path = paths.find(std::string(stem));
    return path != paths.end() && path->second.ends_with(".pep") &&
           std::ranges::contains(used, fmt::format("__{}", stem));
  };
  const auto found = std::ranges::find_if(assembly_only_stems, is_used);
  return found == std::end(assembly_only_stems) ? std::nullopt : std::optional(*found);
}

// Returns an archive of the target's objects built from a library's sources.
std::expected<bts::PackedInputArchive, std::string> build_archive(const Files &files, const std::string &library,
                                                                  const Subtarget &target, bool debug_info) {
  const auto paths = source_paths(files, library, target.layout.arch);
  if (paths.empty()) return std::unexpected(fmt::format("{} has no source files", library));
  const auto describe = [](const bts::ArchiveError &error) {
    return std::string(bts::ArchiveError::to_string(error.code));
  };

  bts::PackedGrowableArchive archive;
  for (const auto &[stem, path] : paths) {
    auto object = build_object(files, path, target, debug_info);
    if (!object) return std::unexpected(object.error());
    const auto bytes = elf_bytes(*object);
    const auto source = std::make_shared<bts::BufferSource>(std::vector<char>(bytes.begin(), bytes.end()));
    const auto elf = bts::open_input_elf(source);
    if (path.ends_with(".c"))
      if (const auto used = find_assembly_only_use(elf, paths))
        return std::unexpected(fmt::format("{}: C cannot call the assembly version of __{}", path, *used));
    const auto symbols = bts::defined_globals(elf);
    if (const auto added = archive.add_member(stem + ".o", source->slice(0, source->size()), symbols); !added)
      return std::unexpected(describe(added.error()));
  }
  return bts::to_input_archive(archive).transform_error(describe);
}

bts::PackedInputArchive build_pep10_archive(const std::string &library) {
  auto ret = build_archive(crt::sources(), library, {.layout = pep10_data_layout()}, false);
  if (!ret) throw std::logic_error(fmt::format("{}: {}", library, ret.error()));
  return std::move(*ret);
}

} // namespace

std::expected<bts::PackedInputArchive, std::string> build_compiler_rt(const Files &files, const Subtarget &target,
                                                                      bool debug_info) {
  return build_archive(files, "compiler-rt", target, debug_info);
}

std::expected<bts::PackedInputArchive, std::string> build_libc(const Files &files, const Subtarget &target,
                                                               bool debug_info) {
  return build_archive(files, "libc", target, debug_info);
}

std::expected<link::LinkInput, std::string> build_crt1(const Files &files, const Subtarget &target, bool debug_info) {
  const bool is_pep10 = target.layout.arch == Architecture::PEP10;
  auto object = build_object(files, is_pep10 ? "pep10/crt1.pep" : "riscv/crt1.s", target, debug_info);
  if (!object) return std::unexpected(object.error());
  return link::LinkInput{link::LinkInput::Opened{"crt1.o", bts::OpenedInput{to_input_elf(*object)}}};
}

std::expected<std::vector<link::LinkInput>, std::string> add_standard_libraries(std::vector<link::LinkInput> inputs,
                                                                                const Subtarget &target,
                                                                                const LinkedOS &os, const Files *files,
                                                                                StandardLibraries libraries) {
  const auto &sources = files ? *files : crt::sources();
  const bool use_cached = !files && !libraries.debug_info && target.layout.arch == Architecture::PEP10;
  if (libraries.compiler_rt) {
    if (use_cached) inputs.push_back({pep10_compiler_rt()});
    else if (auto built = build_compiler_rt(sources, target, libraries.debug_info))
      inputs.push_back({std::move(*built)});
    else return std::unexpected(fmt::format("cannot build compiler-rt: {}", built.error()));
  }
  if (libraries.libc) {
    if (use_cached) inputs.push_back({pep10_libc()});
    else if (auto built = build_libc(sources, target, libraries.debug_info)) inputs.push_back({std::move(*built)});
    else return std::unexpected(fmt::format("cannot build libc: {}", built.error()));
  }
  if (libraries.os_symbols) inputs.push_back({.source = os.executable->open(), .just_symbols = true});
  if (!libraries.start_files) return inputs;
  auto crt1 = build_crt1(sources, target, libraries.debug_info);
  if (!crt1) return std::unexpected(fmt::format("cannot build crt1: {}", crt1.error()));
  // Link crt1.o first, since Pep/10's OS calls address 0.
  inputs.insert(inputs.begin(), std::move(*crt1));
  return inputs;
}

const bts::PackedInputArchive &pep10_compiler_rt() {
  static const auto instance = build_pep10_archive("compiler-rt");
  return instance;
}

const bts::PackedInputArchive &pep10_libc() {
  static const auto instance = build_pep10_archive("libc");
  return instance;
}

} // namespace pepp::tc

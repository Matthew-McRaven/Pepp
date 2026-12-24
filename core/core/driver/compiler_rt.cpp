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
#include <exception>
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
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/pass_manager.hpp"
#include "core/compile/ir_ssa/pass_pipeline.hpp"
#include "core/compile/observe/pass_log.hpp"
#include "core/driver/asmb_driver.hpp"
#include "core/driver/c_driver.hpp"
#include "core/formats/ar/extract_symbols.hpp"
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_io.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/resources/crt/crt.hpp"

namespace pepp::tc {
namespace {

using Files = BuiltinRegistry::FilesystemProvider;

// Returns the path of the source file for each stem.
std::map<std::string, std::string> source_paths(const Files &files) {
  std::map<std::string, std::string> ret;
  const auto add = [&](const std::string &directory, std::string_view extension) {
    for (const auto &path : files.enumerate_files(directory))
      if (const std::filesystem::path file(path); file.extension() == extension)
        ret.insert_or_assign(file.stem().string(), path);
  };
  add("compiler-rt", ".c");
  add("compiler-rt/pep10", ".pep");
  return ret;
}

std::string first_error(const DiagnosticTable &diagnostics, const support::SourceFileTable &sources,
                        const std::string &path) {
  for (const auto &[where, diagnostic] : diagnostics) {
    if (diagnostic.severity < Severity::Error) continue;
    else if (!where.file) return fmt::format("{}: {}", path, diagnostic.message);
    return fmt::format("{}:{}: {}", sources.name(where.file), where.physical_line(), diagnostic.message);
  }
  return "unknown error";
}

std::expected<DriverResult, std::string> compile_to_object(const Files &files, const std::string &path) {
  const auto layout = pep10();
  c::CompileContext ctx(layout);
  ctx.vfs().set_fallback([&](std::string_view file) -> std::optional<std::string> {
    auto text = files.read_file(std::string(file));
    if (text.empty()) return std::nullopt;
    return text;
  });

  c::Preprocessor pp(ctx);
  ssa::Module module;
  const auto passes = ssa::default_passes(ssa::OptimizationLevel::O2, layout);
  observe::PassLog log;
  ssa::PassContext context(ctx.sources());
  // The passes throw on unsupported input, and every stage on a broken invariant.
  try {
    c::compile_to_ssa(ctx, pp, pp.open_file(path), module);
    if (ctx.has_errors()) return std::unexpected(first_error(ctx.diagnostics(), ctx.sources(), path));
    ssa::run_passes(module, passes, log, context, {.records_il = false});
    auto object = c::lower_to_object(module, {.source = path}, {},
                                     {.reorder_blocks = true, .remove_redundant_loads = true, .peephole = true});
    if (!object) return std::unexpected(first_error(object.error(), ctx.sources(), path));
    return std::move(*object);
  } catch (const std::exception &error) {
    return std::unexpected(fmt::format("{}: {}", path, error.what()));
  }
}

std::expected<DriverResult, std::string> assemble_file(const Files &files, const std::string &path) {
  auto source = files.read_file(path);
  // read_file() returns an empty string for a missing file, and an empty source assembles without errors.
  if (source.empty()) return std::unexpected(fmt::format("{} is missing or empty", path));
  return assemble_pep10({.debug_files = {.source = path}}, {}, std::move(source));
}

// Returns an ELF object built from C or assembly source.
std::expected<ElfResult, std::string> build_object(const Files &files, const std::string &path) {
  auto result = path.ends_with(".c") ? compile_to_object(files, path) : assemble_file(files, path);
  if (!result) return std::unexpected(result.error());
  else if (auto *elf = result->elf()) return std::move(*elf);
  return std::unexpected(first_error(result->diagnostics, result->context->sources(), path));
}

} // namespace

std::expected<bts::PackedInputArchive, std::string> build_pep10_compiler_rt(const Files &files) {
  const auto paths = source_paths(files);
  if (paths.empty()) return std::unexpected("compiler-rt has no source files");
  const auto describe = [](const bts::ArchiveError &error) {
    return std::string(bts::ArchiveError::to_string(error.code));
  };

  bts::PackedGrowableArchive archive;
  for (const auto &[stem, path] : paths) {
    auto object = build_object(files, path);
    if (!object) return std::unexpected(object.error());
    const auto bytes = elf_bytes(*object);
    const auto source = std::make_shared<bts::BufferSource>(std::vector<char>(bytes.begin(), bytes.end()));
    const auto elf = bts::open_input_elf(source);
    const auto symbols = bts::defined_globals(elf);
    if (const auto added = archive.add_member(stem + ".o", source->slice(0, source->size()), symbols); !added)
      return std::unexpected(describe(added.error()));
  }
  return bts::to_input_archive(archive).transform_error(describe);
}

std::expected<link::LinkInput, std::string> build_pep10_crt1(const Files &files) {
  auto object = build_object(files, "pep10/crt1.pep");
  if (!object) return std::unexpected(object.error());
  return link::LinkInput{link::LinkInput::Opened{"crt1.o", bts::OpenedInput{to_input_elf(*object)}}};
}

const bts::PackedInputArchive &pep10_compiler_rt() {
  static const auto instance = [] {
    auto ret = build_pep10_compiler_rt(crt::sources());
    if (!ret) throw std::logic_error(fmt::format("pep10_compiler_rt: {}", ret.error()));
    return std::move(*ret);
  }();
  return instance;
}

} // namespace pepp::tc

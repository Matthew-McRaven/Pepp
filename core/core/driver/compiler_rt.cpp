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
#include "core/compile/ir_ssa/pass_pipeline.hpp"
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

using Files = BuiltinRegistry::FilesystemProvider;

// Returns the path of the source file for each stem.
std::map<std::string, std::string> source_paths(const Files &files, const std::string &library) {
  std::map<std::string, std::string> ret;
  const auto add = [&](const std::string &directory, std::string_view extension) {
    for (const auto &path : files.enumerate_files(directory))
      if (const std::filesystem::path file(path); file.extension() == extension)
        ret.insert_or_assign(file.stem().string(), path);
  };
  add(library, ".c");
  add(library + "/pep10", ".pep");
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
  c::CompileContext ctx(pep10());
  ctx.vfs().set_fallback([&](std::string_view file) -> std::optional<std::string> {
    auto text = files.read_file(std::string(file));
    if (text.empty()) return std::nullopt;
    return text;
  });

  c::Preprocessor pp(ctx);
  // compile() throws on unsupported input or a broken invariant.
  try {
    return c::compile(ctx, pp, pp.open_file(path),
                      {.level = ssa::OptimizationLevel::O2, .debug_files = {.source = path}});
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

// Returns an archive of Pep/10 objects built from a library's sources.
std::expected<bts::PackedInputArchive, std::string> build_archive(const Files &files, const std::string &library) {
  const auto paths = source_paths(files, library);
  if (paths.empty()) return std::unexpected(fmt::format("{} has no source files", library));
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

// Returns the archive of a library's compiled-in sources.
bts::PackedInputArchive build_archive(const std::string &library) {
  auto ret = build_archive(crt::sources(), library);
  if (!ret) throw std::logic_error(fmt::format("{}: {}", library, ret.error()));
  return std::move(*ret);
}

} // namespace

std::expected<bts::PackedInputArchive, std::string> build_pep10_compiler_rt(const Files &files) {
  return build_archive(files, "compiler-rt");
}

std::expected<bts::PackedInputArchive, std::string> build_pep10_libc(const Files &files) {
  return build_archive(files, "libc");
}

std::expected<link::LinkInput, std::string> build_pep10_crt1(const Files &files) {
  auto object = build_object(files, "pep10/crt1.pep");
  if (!object) return std::unexpected(object.error());
  return link::LinkInput{link::LinkInput::Opened{"crt1.o", bts::OpenedInput{to_input_elf(*object)}}};
}

std::expected<std::vector<link::LinkInput>, std::string>
add_standard_libraries(std::vector<link::LinkInput> inputs, const LinkedOS &os, const Files *files, bool start_files) {
  if (!files) {
    inputs.push_back({pep10_libc()});
    inputs.push_back({pep10_compiler_rt()});
  } else {
    auto compiler_rt = build_pep10_compiler_rt(*files);
    if (!compiler_rt) return std::unexpected(fmt::format("cannot build compiler-rt: {}", compiler_rt.error()));
    auto libc = build_pep10_libc(*files);
    if (!libc) return std::unexpected(fmt::format("cannot build libc: {}", libc.error()));
    inputs.push_back({std::move(*libc)});
    inputs.push_back({std::move(*compiler_rt)});
  }
  inputs.push_back({.source = os.executable->open(), .just_symbols = true});
  if (!start_files) return inputs;
  auto crt1 = build_pep10_crt1(files ? *files : crt::sources());
  if (!crt1) return std::unexpected(fmt::format("cannot build crt1: {}", crt1.error()));
  // Link crt1.o first, since the OS calls address 0.
  inputs.insert(inputs.begin(), std::move(*crt1));
  return inputs;
}

const bts::PackedInputArchive &pep10_compiler_rt() {
  static const auto instance = build_archive("compiler-rt");
  return instance;
}

const bts::PackedInputArchive &pep10_libc() {
  static const auto instance = build_archive("libc");
  return instance;
}

} // namespace pepp::tc

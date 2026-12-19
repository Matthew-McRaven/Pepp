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

#include "cpp.hpp"
#include <expected>
#include <iostream>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/output.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "frontend.hpp"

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

} // namespace

CppTask::CppTask(Options opts, QObject *parent) : Task(parent), _opts(std::move(opts)) {}

void CppTask::run() {
  const auto layout = term::parse_march(_opts.march);
  if (!layout) return emit finished(1);

  const auto cstd = parse_std(_opts.std_name);
  if (!cstd) {
    std::cerr << "error: unsupported C standard '" << _opts.std_name << "' (expected c89, c99, c11, c17, or c23)\n";
    return emit finished(1);
  }

  CompileOptions compile_opts;
  compile_opts.std = *cstd;
  for (const auto &dir : _opts.quote_dirs) compile_opts.include_dirs.push_back({dir, true});
  for (const auto &dir : _opts.include_dirs) compile_opts.include_dirs.push_back({dir});
  for (const auto &dir : _opts.system_dirs) compile_opts.include_dirs.push_back({dir});

  CompileContext ctx(*layout, std::move(compile_opts));
  ctx.vfs().set_fallback(term::read_text);

  Preprocessor pp(ctx);
  for (const auto &def : _opts.defines) pp.define_cli(def);
  for (const auto &name : _opts.undefines) pp.undef(name);

  std::expected<void, PPError> opened;
  if (_opts.input_file == "-") {
    std::string stdin_text{std::istreambuf_iterator<char>(std::cin), std::istreambuf_iterator<char>()};
    opened = pp.open_string("<stdin>", std::move(stdin_text));
  } else {
    opened = pp.open_file(_opts.input_file);
  }

  PreprocessedWriter writer(ctx, !_opts.suppress_line_markers);
  if (!opened) {
    report_error(ctx, opened.error());
  } else {
    for (const Token *tok = pp.next_token(); !tok->is_eof(); tok = pp.next_token())
      writer.add(*tok);
  }

  term::print_diagnostics(ctx.diagnostics(), ctx.sources());
  if (ctx.has_errors()) {
    return emit finished(1);
  }

  if (!term::write_output(_opts.output_file, writer.finish())) return emit finished(1);

  return emit finished(0);
}

void registerCpp(CLI::App &app, task_factory_t &task, detail::SharedFlags &flags) {
  static CppTask::Options opts;
  static auto *cmd = app.add_subcommand("cpp", "Preprocess a C source file");
  cmd->allow_non_standard_option_names();

  cmd->add_option("file", opts.input_file, "C source file to preprocess ('-' for stdin)")->required();
  cmd->add_option("-o,--output", opts.output_file, "Output file name ('-' for stdout)")
      ->default_val("-")
      ->option_text("<file>");
  cmd->add_option("-march", opts.march, "Target architecture (rv32 or pep10)")
      ->default_val("rv32")
      ->option_text("<arch>");
  cmd->add_option("-std", opts.std_name, "C language standard (c89, c99, c11, c17, c23)")
      ->default_val("c17")
      ->option_text("<std>");
  cmd->add_option("-I", opts.include_dirs, "Add directory to include search path")
      ->option_text("<dir>")
      ->allow_extra_args(false);
  cmd->add_option("-iquote", opts.quote_dirs, "Add directory to quoted include search path")
      ->option_text("<dir>")
      ->allow_extra_args(false);
  cmd->add_option("-isystem", opts.system_dirs, "Add directory to system include search path")
      ->option_text("<dir>")
      ->allow_extra_args(false);
  cmd->add_option("-D", opts.defines, "Define a macro (NAME or NAME=VALUE)")
      ->option_text("<macro>")
      ->allow_extra_args(false);
  cmd->add_option("-U", opts.undefines, "Undefine a macro")
      ->option_text("<macro>")
      ->allow_extra_args(false);
  cmd->add_flag("-P", opts.suppress_line_markers, "Inhibit generation of #line markers");

  cmd->callback([&]() {
    flags.kind = detail::SharedFlags::Kind::TERM;
    task = [&](QObject *parent) { return new CppTask(opts, parent); };
  });
}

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
#include "ccompiler.hpp"
#include <exception>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <string>
#include <utility>
#include "core/compile/backend/pep10/codegen_options.hpp"
#include "core/compile/diagnostic/format.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/pass_manager.hpp"
#include "core/compile/ir_ssa/pass_pipeline.hpp"
#include "core/compile/observe/pass_log.hpp"
#include "core/driver/c_driver.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/langs/ssa/printer.hpp"

namespace {
using namespace pepp::tc;

constexpr const char *source_name = "main.c";

// Writes each result as soon as its stage finishes, because a later stage may throw.
void compile_module(std::string source, ssa::OptimizationLevel level, observe::PassLog &log,
                    CCompiler::Output &output) {
  const auto layout = pep10();
  c::CompileContext ctx(layout);
  c::Preprocessor pp(ctx);
  ssa::Module module;
  c::compile_to_ssa(ctx, pp, pp.open_string(source_name, std::move(source)), module);
  output.diagnostics = QString::fromStdString(format_diagnostics(ctx.diagnostics(), ctx.sources()));
  if (ctx.has_errors()) return;

  // List every pass, since the context rejects remarks from the others.
  ssa::PassContext pass_context(ctx.sources(), ssa::default_passes(level, layout));
  ssa::run_passes(module, ssa::optimization_passes(level), log, pass_context);
  output.il = QString::fromStdString(ssa::to_string(module, ctx.sources()));
  ssa::run_passes(module, ssa::legalization_passes(layout), log, pass_context);
  ssa::run_passes(module, ssa::codegen_prepare_passes(level, layout), log, pass_context);

  const auto object = c::lower_to_object(module, {.source = source_name}, {.source = true},
                                         backend::pep10::default_codegen_options(level));
  if (!object) {
    output.diagnostics += QString::fromStdString(format_diagnostics(object.error(), ctx.sources(), source_name));
    return;
  }
  output.diagnostics +=
      QString::fromStdString(format_diagnostics(object->diagnostics, object->context->sources(), source_name));
  if (object->formatted_source)
    output.assembly = QString::fromStdString(fmt::format("{}\n", fmt::join(*object->formatted_source, "\n")));
}

} // namespace

CCompiler::CCompiler(QObject *parent) : QObject(parent) {}

void CCompiler::compile(const QString &source, int level) {
  _output = {};
  observe::PassLog log;
  // Passes throw on unsupported input, and any stage throws on a broken invariant.
  try {
    compile_module(source.toStdString(), static_cast<ssa::OptimizationLevel>(level), log, _output);
  } catch (const std::exception &error) {
    _output.diagnostics += QString::fromStdString(fmt::format("error: {}\n", error.what()));
  }
  _output.statistics = QString::fromStdString(observe::print_pass_log(log, ssa::counter_name));
  emit compiled();
}

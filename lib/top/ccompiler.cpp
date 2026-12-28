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
#include "core/compile/diagnostic/format.hpp"
#include "core/compile/ir_ssa/pass_pipeline.hpp"
#include "core/compile/observe/pass_log.hpp"
#include "core/driver/c_driver.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/preproc.hpp"

namespace {
using namespace pepp::tc;

constexpr const char *source_name = "main.c";

} // namespace

CCompiler::CCompiler(QObject *parent) : QObject(parent) {}

void CCompiler::compile(const QString &source, int level) {
  _output = {};
  observe::PassLog log;
  std::string il;
  const c::CDriverOptions options{.level = static_cast<ssa::OptimizationLevel>(level),
                                  .debug_files = {.source = source_name},
                                  .formatting = {.source = true},
                                  .il = &il,
                                  .log = &log};
  c::CompileContext ctx(pep10_data_layout());
  c::Preprocessor pp(ctx);
  // Passes throw on unsupported input, and any stage throws on a broken invariant.
  try {
    const auto result = c::compile(ctx, pp, pp.open_string(source_name, source.toStdString()), options);
    _output.diagnostics =
        QString::fromStdString(format_diagnostics(result.diagnostics, result.context->sources(), source_name));
    if (result.formatted_source)
      _output.assembly = QString::fromStdString(fmt::format("{}\n", fmt::join(*result.formatted_source, "\n")));
  } catch (const std::exception &error) {
    // A throw discards the driver's result, so print the front end's diagnostics from the context.
    _output.diagnostics = QString::fromStdString(format_diagnostics(ctx.diagnostics(), ctx.sources(), source_name) +
                                                 fmt::format("error: {}\n", error.what()));
  }
  _output.il = QString::fromStdString(il);
  _passLog.setLog(log);
  emit compiled();
}

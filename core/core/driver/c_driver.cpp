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

#include "core/driver/c_driver.hpp"
#include <memory>
#include <utility>
#include "core/compile/backend/pep10/lower_module.hpp"
#include "core/langs/c/lower/lower.hpp"
#include "core/langs/c/parse/parser.hpp"
#include "core/langs/c/pp/preproc.hpp"

namespace pepp::tc::c {

void compile_to_ssa(CompileContext &ctx, Preprocessor &pp, const std::expected<void, PPError> &opened,
                    ssa::Module &module) {
  if (!opened) return report_error(ctx, opened.error());
  const auto unit = Parser(ctx, pp).parse_translation_unit();
  if (!ctx.has_errors()) lower_to_ssa(ctx, unit, module);
}

std::expected<DriverResult, DiagnosticTable> lower_to_object(const ssa::Module &module,
                                                             const DebugLineFiles &debug_files,
                                                             const FormattingConfig &fmtcfg,
                                                             const backend::pep10::CodeGenOptions &options) {
  auto context = std::make_unique<AsmbContext>();
  Streamer<PepInstruction> streamer{*context};
  DiagnosticTable diagnostics;
  backend::pep10::lower_module(diagnostics, module, streamer, options);
  if (diagnostics.count(Severity::Error) > 0) return std::unexpected(std::move(diagnostics));
  return assemble_pep10(debug_files, fmtcfg, std::move(context));
}

} // namespace pepp::tc::c

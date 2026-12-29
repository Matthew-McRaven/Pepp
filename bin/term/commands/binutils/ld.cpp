/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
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

#include "ld.hpp"
#include <cstdio>
#include <fmt/format.h>
#include "core/link/diagnostics_describe.hpp"
#include "core/link/linker_passes.hpp"

LdTask::LdTask(pepp::link::LinkOptions &options) : _options(options) {}

int LdTask::run() {
  using pepp::link::Severity;
  if (!_options.output) _options.output = "a.out";
  const bool noinhibit_exec = _options.noinhibit_exec;
  const auto context = pepp::link::do_link(std::move(_options));
  for (const auto &diagnostic : context.diagnostics)
    fmt::print(stderr, "ld: {}{}\n", diagnostic.severity == Severity::Warning ? "warning: " : "",
               pepp::link::describe(context, diagnostic));
  // As in GNU ld, --noinhibit-exec exits with 0 if the output was written despite errors.
  const bool written = noinhibit_exec && context.output;
  return context.ok() || written ? 0 : 1;
}

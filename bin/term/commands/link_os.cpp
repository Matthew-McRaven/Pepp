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

#include "link_os.hpp"
#include <fmt/format.h>
#include <memory>
#include <stdexcept>
#include "core/link/diagnostics_describe.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/builtin_registry.hpp"
#include "core/resources/figures/figure.hpp"
#include "core/resources/figures/tar_filesystem_provider.hpp"
#include "frontend.hpp"
#include "spdlog/sinks/stdout_sinks.h"

namespace {
void log_at(spdlog::logger &log, pepp::tc::Severity severity, const std::string &message) {
  if (severity == pepp::tc::Severity::Warning) log.warn("{}", message);
  else log.error("{}", message);
}
} // namespace

const pepp::Book &term::pep10_book() {
  static const pepp::BuiltinRegistry books(pepp::TarFilesystemProvider::embedded());
  static const auto book = books.find_book(pepp::edition_name(6));
  if (!book) throw std::logic_error("pep10_book: the book is not embedded");
  return *book;
}

spdlog::logger term::stderr_logger(const std::string &name) {
  spdlog::logger ret(name, std::make_shared<spdlog::sinks::stderr_sink_mt>());
  ret.set_pattern("%l: %v");
  return ret;
}

void term::log_diagnostics(spdlog::logger &log, const std::string &name, const pepp::tc::ExecutableResult &result) {
  for (const auto &assembly : result.assemblies)
    for (const auto &[where, diagnostic] : assembly.diagnostics) {
      const auto line = where.span.lower().valid() ? fmt::format(":{}", where.span.lower().row + 1) : "";
      log_at(log, diagnostic.severity, fmt::format("{}{}: {}", name, line, diagnostic.message));
      for (const auto &note : diagnostic.notes)
        log_at(log, diagnostic.severity, fmt::format("{}: note: {}", name, note.message));
    }
  if (result.link) log_link_diagnostics(log, *result.link);
}

void term::log_link_diagnostics(spdlog::logger &log, const pepp::link::LinkContext &context) {
  for (const auto &diagnostic : context.diagnostics)
    log_at(log, diagnostic.severity, pepp::link::describe(context, diagnostic));
}

pepp::tc::LinkedOS term::link_os(spdlog::logger &log, const pepp::Book &book, pepp::tc::OSKind kind,
                                      const std::optional<std::string> &os_path) {
  const auto os_figure = pepp::tc::find_standard_os(book, pepp::Architecture::PEP10, kind);
  if (os_figure == nullptr || !os_figure->has_fragment("ld")) {
    log.error("Book {} has no OS to link against", book.name());
    return {};
  }
  pepp::tc::LinkedOS os;
  if (!os_path || os_path->empty()) {
    os = pepp::tc::link_pep_os(*os_figure, book);
  } else {
    auto os_source = read_text(*os_path);
    if (!os_source) {
      log.error("Failed to open OS file for reading: {}", *os_path);
      return {};
    }
    // A custom OS links with the default OS's linker script.
    if (auto script = pepp::tc::parse_os_script(*os_figure))
      os = pepp::tc::link_pep_os(pepp::Architecture::PEP10, *os_path, std::move(*os_source), std::move(*script), book);
  }
  const auto os_name = os_path && !os_path->empty() ? *os_path : os_figure->name_full();
  if (os.executable == nullptr) {
    log.error("Could not parse the linker script of {}", os_figure->name_full());
    return {};
  }
  log_diagnostics(log, os_name, *os.executable);
  if (!os.executable->ok()) {
    log.error("Assembly failed for OS {}", os_name);
    return {};
  }
  return os;
}

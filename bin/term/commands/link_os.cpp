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
#include <fstream>
#include <iterator>
#include "core/link/diagnostics_describe.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/figure.hpp"

std::optional<std::string> term::read_text(const std::string &path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void term::log_diagnostics(spdlog::logger &log, const std::string &name, const pepp::tc::ExecutableResult &result) {
  using pepp::tc::Severity;
  const auto log_at = [&](Severity severity, const std::string &message) {
    if (severity == Severity::Warning) log.warn("{}", message);
    else log.error("{}", message);
  };
  for (const auto &assembly : result.assemblies)
    for (const auto &[where, diagnostic] : assembly.diagnostics) {
      const auto line = where.span.lower().valid() ? fmt::format(":{}", where.span.lower().row + 1) : "";
      log_at(diagnostic.severity, fmt::format("{}{}: {}", name, line, diagnostic.message));
      for (const auto &note : diagnostic.notes) log_at(diagnostic.severity, fmt::format("{}: note: {}", name, note.message));
    }
  if (result.link)
    for (const auto &diagnostic : result.link->diagnostics)
      log_at(diagnostic.severity, pepp::link::describe(*result.link, diagnostic));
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

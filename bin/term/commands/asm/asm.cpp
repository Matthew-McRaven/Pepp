/*
 * Copyright (c) 2024-2026 J. Stanley Warford, Matthew McRaven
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
#include "asm.hpp"
#include <QFileInfo>
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <iterator>
#include <utility>
#include "core/driver/figure_build.hpp"
#include "core/formats/elf/packed_storage.hpp"
#include "core/langs/asmb/diagnostic_table.hpp"
#include "core/langs/ldscript/parser.hpp"
#include "core/link/diagnostics_describe.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/builtin_registry.hpp"
#include "core/resources/figures/figure.hpp"
#include "core/resources/figures/fragment.hpp"
#include "../../basic_lazy_sink.hpp"
#include "../../shared.hpp"
#include "help/builtins/figure_wrappers.hpp"
#include "spdlog/sinks/stdout_sinks.h"

namespace {
std::optional<std::string> read_text(const std::string &path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

bool write_lines(const std::filesystem::path &path, const std::vector<std::string> &lines) {
  std::ofstream out(path, std::ios::binary);
  for (const auto &line : lines) out << line << "\n";
  return static_cast<bool>(out.flush());
}

// Log every assembler and linker diagnostic of result.
void report(spdlog::logger &log, const std::string &name, const pepp::tc::ExecutableResult &result) {
  using pepp::tc::Severity;
  const auto log_at = [&](Severity severity, const std::string &message) {
    if (severity == Severity::Warning) log.warn("{}", message);
    else log.error("{}", message);
  };
  for (const auto &assembly : result.assemblies)
    for (const auto &[where, diagnostic] : assembly.diagnostics) {
      const auto line = where.lower().valid() ? fmt::format(":{}", where.lower().row + 1) : "";
      log_at(diagnostic.severity, fmt::format("{}{}: {}", name, line, diagnostic.message));
    }
  if (result.link)
    for (const auto &diagnostic : result.link->diagnostics)
      log_at(diagnostic.severity, pepp::link::describe(*result.link, diagnostic));
}
} // namespace

AsmTask::AsmTask(int ed, std::string userFname, QObject *parent) : Task(parent), ed(ed), userIn(userFname) {
  auto console_sink = std::make_shared<spdlog::sinks::stderr_sink_mt>();
  console_sink->set_level(spdlog::level::warn);
  console_sink->set_pattern("%v%");

  QString fname = QString::fromStdString(userFname);
  if (errOut) fname = QString::fromStdString(*errOut);
  else if (pepoOut) fname = QString::fromStdString(*pepoOut);
  QFileInfo base(fname);
  QString errFName = base.path() + "/" + base.completeBaseName() + ".err.txt";
  auto file_sink = std::make_shared<spdlog::sinks::basic_lazy_file_sink_mt>(errFName.toStdString(), true);
  file_sink->set_level(spdlog::level::warn);
  file_sink->set_pattern("%v");
  _log.sinks() = {console_sink, file_sink};
  _log.flush_on(spdlog::level::warn);
}

void AsmTask::setBm(bool forceBm) { this->forceBm = forceBm; }

void AsmTask::setOsFname(std::string fname) { osIn = fname; }

void AsmTask::setErrName(std::string fname) { errOut = fname; }

void AsmTask::setPepoName(std::string fname) { pepoOut = fname; }

void AsmTask::setOsListingFname(std::string fname) { osListOut = fname; }

void AsmTask::emitElfTo(std::string fname) { elfOut = fname; }

void AsmTask::run() {
  if (ed != 6) {
    _log.error("asm only supports Pep/10 (--ed 6). Use as and ld for other architectures.");
    return emit finished(2);
  }
  pepp::BuiltinRegistry books(builtins::QtFilesystemProvider::create());
  auto book = books.find_book(pepp::edition_name(ed));
  if (book == nullptr) return emit finished(2);

  const auto user_source = read_text(userIn);
  if (!user_source) {
    _log.error("Failed to open source file for reading: {}", userIn);
    return emit finished(3);
  }

  const auto os_figure = book->find_figure("os", forceBm ? "nubm" : "nuos");
  if (os_figure == nullptr || !os_figure->has_fragment("ld")) {
    _log.error("Book {} has no OS to link against", book->name());
    return emit finished(4);
  }
  pepp::tc::LinkedPep10OS os;
  if (!osIn || osIn->empty()) {
    os = pepp::tc::link_pep10_os(*os_figure, *book);
  } else {
    auto os_source = read_text(*osIn);
    if (!os_source) {
      _log.error("Failed to open OS file for reading: {}", *osIn);
      return emit finished(5);
    }
    // A custom OS links with the default OS's linker script.
    pepp::tc::DiagnosticTable script_diagnostics;
    auto script = pepp::tc::ldscript::parse(script_diagnostics, os_figure->find_fragment("ld")->contents());
    if (script_diagnostics.count() == 0)
      os = pepp::tc::link_pep10_os(*osIn, std::move(*os_source), std::move(script), *book);
  }
  const auto os_name = osIn && !osIn->empty() ? *osIn : os_figure->name_full();
  if (os.executable == nullptr) {
    _log.error("Could not parse the linker script of {}", os_figure->name_full());
    return emit finished(6);
  }
  report(_log, os_name, *os.executable);
  if (!os.executable->ok()) {
    _log.error("Assembly failed for OS {}", os_name);
    return emit finished(6);
  }
  if (osListOut) {
    const auto listing = os.executable->listing(0);
    if (!listing) _log.error("Failed to list the OS: {}", listing.error());
    else if (!write_lines(*osListOut, *listing)) _log.error("Failed to open OS listing for writing: {}", *osListOut);
  }

  auto user = pepp::tc::link_pep10_user(userIn, *user_source, os);
  report(_log, userIn, user);
  if (!user.ok()) {
    _log.error("Assembly failed for {}", userIn);
    return emit finished(6);
  }

  if (elfOut) {
    const auto source = user.executable();
    const auto image = source->slice(0, source->size());
    const auto bytes = std::as_const(*image).get(0, image->size());
    std::ofstream out(*elfOut, std::ios::binary);
    out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (bytes.size() != source->size() || !out.flush()) _log.error("Failed to write ELF file: {}", *elfOut);
  }

  const auto pepo_path =
      pepoOut ? std::filesystem::path(*pepoOut) : std::filesystem::path(userIn).replace_extension(".pepo");
  // Earlier versions of asm terminated object code with zz.
  if (const auto object_code = pepp::tc::pep10_object_code(user, true); !object_code)
    _log.error("Failed to format object code: {}", object_code.error());
  else if (!write_lines(pepo_path, {*object_code}))
    _log.error("Failed to open object code for writing: {}", pepo_path.string());

  const auto pepl_path = std::filesystem::path(pepo_path).replace_extension(".pepl");
  if (const auto listing = user.listing(0); !listing) _log.error("Failed to list {}: {}", userIn, listing.error());
  else if (!write_lines(pepl_path, *listing))
    _log.error("Failed to open listing for writing: {}", pepl_path.string());

  return emit finished(0);
}

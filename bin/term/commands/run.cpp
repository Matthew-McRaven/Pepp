/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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

#include "run.hpp"
#include <QtCore>
#include <sstream>
#include "../basic_lazy_sink.hpp"
#include "../shared.hpp"
#include "core/driver/figure_build.hpp"
#include "core/driver/sim3_image.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/builtin_registry.hpp"
#include "core/resources/tar_filesystem_provider.hpp"
#include "core/text/ascii.hpp"
#include "core/text/hex_dump.hpp"
#include "frontend.hpp"
#include "link_os.hpp"
#include "sim3/cores/pep/traced_helpers.hpp"
#include "sim3/cores/pep/traced_pep10_isa3.hpp"
#include "sim3/subsystems/bus/simple.hpp"
#include "sim3/subsystems/ram/broadcast/mmi.hpp"
#include "sim3/subsystems/ram/broadcast/mmo.hpp"
#include "sim3/systems/traced_pep_isa3_system.hpp"
#include "spdlog/sinks/basic_file_sink.h"
#include "spdlog/sinks/stdout_sinks.h"
#include "spdlog/spdlog.h"

auto gs = sim::api2::memory::Operation{
    .type = sim::api2::memory::Operation::Type::Application,
    .kind = sim::api2::memory::Operation::Kind::data,
};

RunTask::RunTask(int ed, std::string fname) : _ed(ed), _objIn(fname) {
  auto console_sink = std::make_shared<spdlog::sinks::stderr_sink_mt>();
  console_sink->set_level(spdlog::level::warn);
  console_sink->set_pattern("%v%");

  QFileInfo pepo(QString::fromStdString(fname));
  QString errFName = pepo.path() + "/" + pepo.completeBaseName() + ".err.txt";
  auto file_sink = std::make_shared<spdlog::sinks::basic_lazy_file_sink_mt>(errFName.toStdString(), true);
  file_sink->set_level(spdlog::level::warn);
  file_sink->set_pattern("%v");
  _log.sinks() = {console_sink, file_sink};
  _log.flush_on(spdlog::level::warn);
}

bool RunTask::loadToElf() {
  // An ELF input must already hold the OS.
  auto ret = QSharedPointer<ELFIO::elfio>::create();
  if (ret->load(_objIn)) {
    _elf = ret;
    return true;
  }
  if (_ed != 6) {
    _log.error("run only supports Pep/10 object code (--ed 6)");
    return false;
  }
  pepp::BuiltinRegistry books(pepp::TarFilesystemProvider::embedded());
  auto book = books.find_book(pepp::edition_name(_ed));
  if (book == nullptr) return false;
  using pepp::tc::OSKind;
  const auto kind = _forceBm ? OSKind::BareMetal : OSKind::Full;
  const auto os = term::link_os(_log, *book, kind, _osIn);
  if (os.executable == nullptr) return false;
  // A custom OS links with the default OS's scripts, so it relinks with them too.
  const auto default_os = pepp::tc::find_standard_os(*book, pepp::Architecture::PEP10, kind);
  auto relink = pepp::tc::parse_os_script(*default_os, "relink");
  if (!relink) {
    _log.error("The default OS has no relink script for the old simulator");
    return false;
  }

  const auto object_code = term::read_text(_objIn);
  if (!object_code) {
    _log.error("Failed to open object code: {}", _objIn);
    return false;
  }
  // `asm` ends object code with the sentinel zz.
  auto hex = bits::trimmed_view(*object_code);
  if (bits::to_lower(hex).ends_with("zz")) hex.remove_suffix(2);
  const auto bytes = bits::ascii_hex_to_byte({hex.data(), hex.size()});
  if (!bytes) {
    _log.error("Failed to parse object code: {}", _objIn);
    return false;
  }
  auto user = pepp::tc::pep_object_elf(pepp::Architecture::PEP10, *bytes);
  const auto image = pepp::tc::sim3_image(os.executable->open(), std::move(user), std::move(*relink));
  if (!image) {
    _log.error("Failed to load {} with the OS: {}", _objIn, image.error());
    return false;
  }
  std::istringstream stream(std::string(image->begin(), image->end()), std::ios::binary);
  if (!ret->load(stream)) {
    _log.error("Failed to read the linked image of {}", _objIn);
    return false;
  }
  _elf = ret;
  return true;
}

int RunTask::run() {
  using namespace Qt::StringLiterals;
  if (!loadToElf())
    return 1;
  auto system = targets::isa::systemFromElf(*_elf, true);
  system->init();

  // Perform any requested register overrides.
  for (auto [reg, val] : _regOverrides.asKeyValueRange()) {
    int reg_val = 0;
    switch (_ed) {
    case 6: {
      auto regEnu = ::isa::Pep10::parseRegister(reg);
      if (regEnu == isa::Pep10::Register::INVALID) {
        static const char *const e = "Invalid register";
        _log.critical(e);
        throw std::logic_error(e);
      }
      auto cpu = static_cast<targets::pep10::isa::CPU *>(system->cpu());
      targets::isa::writeRegister<isa::Pep10>(cpu->regs(), regEnu, val, gs);
      break;
    }
    default:
      static const char *const e = "Unhandled book";
      _log.critical(e);
      throw std::logic_error(e);
    }
  }

  auto pwrOff = system->output("pwrOff");
  auto endpoint = pwrOff->endpoint();
  bool fail = false;
  if (auto charIn = system->input("charIn"); !_charIn.empty() && charIn) {
    auto charInEndpoint = charIn->endpoint();

    if (_charIn == "-") {
      QTextStream in(stdin, QIODevice::ReadOnly | QIODevice::Text);
      while (!in.atEnd())
        charInEndpoint->append_value(in.read(1).toUtf8()[0]);
    } else {
      QFile f(QString::fromStdString(_charIn));
      (void)f.open(QIODevice::ReadOnly | QIODevice::Text);
      QByteArray buffer = f.readAll();
      for (int it = 0; it < buffer.size(); it++)
        charInEndpoint->append_value(buffer[it]);
    }
  }

  auto printReg = [&](isa::Pep10::Register reg) {
    quint16 tmp;
    auto cpu = static_cast<targets::pep10::isa::CPU *>(system->cpu());
    targets::isa::readRegister<isa::Pep10>(cpu->regs(), reg, tmp, gs);
    auto regName = isa::Pep10::string(reg);
    std::cout << u"%1=%2"_s.arg(regName).arg(QString::number(tmp, 16), 4, '0').toStdString() << " ";
  };
  bool noMMI = false;

  try {
    while (system->currentTick() < _maxSteps && !endpoint->next_value().has_value())
      system->tick(sim::api2::Scheduler::Mode::Jump);
  } catch (const sim::api2::memory::Error &e) {
    if (e.type() == sim::api2::memory::Error::Type::NeedsMMI) {
      noMMI = true;
    } else _log.error("Memory error: {}", e.what());
  } catch (const targets::isa::IllegalOpcode &e) {
    _log.error("Program attempted to execute an illegal opcode.\nTerminating");
    return 12;
  }

  if (noMMI) _log.error("Program requested data from charIn, but no data is present.");
  if (system->currentTick() >= _maxSteps) {
    _log.error("Exceeded max number of instructions. Possible infinite loop");
  }
  if (auto charOut = system->output("charOut"); !_charOut.empty() && charOut) {
    auto charOutEndpoint = charOut->endpoint();
    charOutEndpoint->set_to_head();
    auto writeOut = [&](QTextStream &outF) {
      for (auto next = charOutEndpoint->next_value(); next.has_value(); next = charOutEndpoint->next_value()) {
        outF << char(*next);
      }
    };

    if (_charOut == "-") {
      QTextStream out(stdout, QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text);
      writeOut(out);
      // If writing to terminal, ensure that there exists a \n.
      out << "\n";
      out.flush();

    } else {
      QFile f(QString::fromStdString(_charOut));
      (void)f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text);
      QTextStream out(&f);
      writeOut(out);
      out.flush();
    }
  }

  if (!_memDump.empty()) {
    QVector<quint8> dump(0x1'00'00);
    system->bus()->dump({dump.data(), std::size_t(dump.size())});
    QFile memDump(QString::fromStdString(_memDump));
    if (memDump.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
      memDump.write(reinterpret_cast<const char *>(dump.constData()), dump.size());
      memDump.close();
    }
  }
  return 0;
}

void RunTask::setCharOut(std::string fname) { this->_charOut = fname; }

void RunTask::setCharIn(std::string fname) { this->_charIn = fname; }

void RunTask::setMemDump(std::string fname) { _memDump = fname; }

void RunTask::setMaxSteps(quint64 maxSteps) { this->_maxSteps = maxSteps; }

void RunTask::setBm(bool forceBm) { _forceBm = forceBm; }

void RunTask::setOsIn(std::string fname) { _osIn = fname; }

void RunTask::addRegisterOverride(std::string name, quint16 value) { _regOverrides[name] = value; }

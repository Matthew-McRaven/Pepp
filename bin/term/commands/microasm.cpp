/*
 * Copyright (c) 2025-2026 J. Stanley Warford, Matthew McRaven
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
#include "microasm.hpp"
#include "core/arch/pepx/uarch/pep9.hpp"
#include "core/langs/ucode/pep_parser.hpp"
#include "core/langs/ucode/pep_str.hpp"

MicroAsmTask::MicroAsmTask(int ed, std::string in, int busWidth, QObject *parent)
    : Task(parent), ed(ed), busWidth(busWidth), in(in) {}

void MicroAsmTask::setErrName(std::string fname) { errOut = fname; }

void MicroAsmTask::setOutCPUName(std::string fname) { pepcpuOut = fname; }

void MicroAsmTask::run() {
  QString source;
  {
    QFile sIn(QString::fromStdString(this->in)); // auto-closes
    if (!sIn.exists()) {
      std::cerr << "Source file does not exist.\n";
      return emit finished(3);
    }
    (void)sIn.open(QIODevice::ReadOnly | QIODevice::Text);
    source = sIn.readAll();
    sIn.close();
  }

  const pep::uarch::Description *datapath = nullptr;
  if (busWidth == 1) datapath = &pep::pep9::one_byte_datapath;
  else if (busWidth == 2) datapath = &pep::pep9::two_byte_datapath;
  else {
    std::cerr << "Invalid bus width :" << busWidth << std::endl;
    return emit finished(4);
  }
  const auto result = pep::ucode::parse(source.toStdString(), *datapath);
  const auto &errors = result.errors;
  std::vector<std::string> formatted;
  if (errors.empty())
    for (const auto &line : result.lines) formatted.emplace_back(pep::ucode::format(line, *datapath));

  if (!errors.empty()) {
    std::cerr << "Assembly failed, check error log" << std::endl;
    QString errFName;
    if (errOut) {
      errFName = QString::fromStdString(*errOut);
    } else {
      QFileInfo err(QString::fromStdString(this->in));
      errFName = err.path() + "/" + err.completeBaseName() + ".err.txt";
    }
    QFile errF(errFName);
    if (errF.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
      auto ts = QTextStream(&errF);
      for (auto const &[line, message] : errors)
        ts << line << ": " << QString::fromStdString(message).trimmed() << "\n";
    } else {
      std::cerr << "Failed to open error log for writing: " << errFName.toStdString() << std::endl;
      for (auto const &[line, message] : errors)
        qWarning().noquote().nospace() << line << ": " << QString::fromStdString(message).trimmed();
    }

    return emit finished(6);
  }

  QString pepcpuFName;
  if (pepcpuOut) {
    pepcpuFName = QString::fromStdString(*pepcpuOut);
    QFile pepcpuF(pepcpuFName);
    if (pepcpuF.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
      for (const auto &line : std::as_const(formatted)) QTextStream(&pepcpuF) << QString::fromStdString(line) << "\n";
    } else std::cerr << "Failed to open microcode for writing: " << pepcpuFName.toStdString() << std::endl;
  }

  return emit finished(0);
}

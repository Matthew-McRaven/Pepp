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
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <spdlog/spdlog.h>
#include <system_error>
#include "core/arch/pepx/uarch/pep9.hpp"
#include "core/langs/ucode/pep_parser.hpp"
#include "core/langs/ucode/pep_str.hpp"
#include "core/math/bitmanip/strings.hpp"

MicroAsmTask::MicroAsmTask(int ed, std::string in, int busWidth) : ed(ed), busWidth(busWidth), in(in) {}

void MicroAsmTask::setErrName(std::string fname) { errOut = fname; }

void MicroAsmTask::setOutCPUName(std::string fname) { pepcpuOut = fname; }

int MicroAsmTask::run() {
  std::error_code ec;
  if (!std::filesystem::exists(this->in, ec)) {
    std::cerr << "Source file does not exist.\n";
    return 3;
  }
  std::ifstream sIn(this->in);
  std::string source{std::istreambuf_iterator<char>(sIn), {}};

  const pep::uarch::Description *datapath = nullptr;
  if (busWidth == 1) datapath = &pep::pep9::one_byte_datapath;
  else if (busWidth == 2) datapath = &pep::pep9::two_byte_datapath;
  else {
    std::cerr << "Invalid bus width :" << busWidth << std::endl;
    return 4;
  }
  const auto result = pep::ucode::parse(source, *datapath);
  const auto &errors = result.errors;
  std::vector<std::string> formatted;
  if (errors.empty())
    for (const auto &line : result.lines) formatted.emplace_back(pep::ucode::format(line, *datapath));

  if (!errors.empty()) {
    std::cerr << "Assembly failed, check error log" << std::endl;
    std::filesystem::path errFName = errOut ? std::filesystem::path(*errOut)
                                            : std::filesystem::path(this->in).replace_extension(".err.txt");
    std::ofstream errF(errFName, std::ios::trunc);
    if (errF) {
      for (auto const &[line, message] : errors) errF << line << ": " << bits::trimmed_view(message) << "\n";
    } else {
      std::cerr << "Failed to open error log for writing: " << errFName.string() << std::endl;
      for (auto const &[line, message] : errors) SPDLOG_WARN("{}: {}", line, bits::trimmed_view(message));
    }

    return 6;
  }

  if (pepcpuOut) {
    std::ofstream pepcpuF(*pepcpuOut, std::ios::trunc);
    if (pepcpuF) {
      for (const auto &line : formatted) pepcpuF << line << "\n";
    } else std::cerr << "Failed to open microcode for writing: " << *pepcpuOut << std::endl;
  }

  return 0;
}

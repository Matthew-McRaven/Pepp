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

#pragma once
#include <CLI11.hpp>
#include "../../shared.hpp"
#include "../../task.hpp"
#include "core/formats/elf/packed_io.hpp"

class ReadElfTask : public Task {
public:
  struct Options {
    bool file_header = false;
    bool program_headers = false;
    bool section_headers = false;
    bool symbols = false;
    bool notes = false;
    bool relocs = false;
    bool debug_line = false;
    std::vector<std::string> debug_dump;
    std::string elffile;
    std::vector<std::string> dump_strs;
    std::vector<std::string> dump_hex;
  };
  ReadElfTask(Options &opts);
  int run() override;

private:
  void fileHeader(const pepp::bts::AnyInputElf &) const;
  void programHeaders(const pepp::bts::AnyInputElf &) const;
  void sectionHeaders(const pepp::bts::AnyInputElf &) const;
  bool symbols(const pepp::bts::AnyInputElf &) const;
  bool notes(const pepp::bts::AnyInputElf &) const;
  bool relocs(const pepp::bts::AnyInputElf &) const;
  bool debug_line(const pepp::bts::AnyInputElf &) const;
  bool debug_abbrev(const pepp::bts::AnyInputElf &) const;
  bool debug_info(const pepp::bts::AnyInputElf &) const;
  bool debug_frames(const pepp::bts::AnyInputElf &) const;
  bool dump_strs(const pepp::bts::AnyInputElf &) const;
  bool dump_hex(const pepp::bts::AnyInputElf &) const;
  Options &_opts;
};

void registerReadelf(auto &app, task_factory_t &task, detail::SharedFlags &flags) {
  static ReadElfTask::Options opts;
  static auto readelf = app.add_subcommand("readelf", "Display information about ELF files.");
  readelf->set_help_flag("-H,--help", "Display this help message and exit.");
  static auto file_header = readelf->add_flag("-h,--file-header", opts.file_header, "Display the ELF file header.");
  static auto program_headers =
      readelf->add_flag("-l,--program-headers", opts.program_headers, "Display the program headers.");
  static auto dump_strs = readelf->add_option("-p,--string-dump", opts.dump_strs,
                                              "Displays the contents of the indicated section as printable strings.\n\
A number identifies a particular section by index in the section table; any other string identifies all sections\n\
with that name in the object file. This option can be repeated multiple times on the command line in order to\n\
request multiple string dumps.");
  static auto dump_hex = readelf->add_option("-x,--hex-dump", opts.dump_hex,
                                             "Displays the contents of the indicated section as hexadecimal bytes.\n\
A number identifies a particular section by index in the section table; any other string identifies all sections\n\
with that name in the object file. This option can be repeated multiple times on the command line in order to\n\
request multiple hex dumps.");
  static auto section_headers =
      readelf->add_flag("-S,--section-headers", opts.section_headers, "Display the section headers.");
  static auto symbols = readelf->add_flag("-s,--symbols", opts.symbols, "Display the symbol tables.");
  static auto notes = readelf->add_flag("-n,--notes", opts.notes, "Display the notes.");
  static auto relocs = readelf->add_flag("-r,--relocs", opts.relocs, "Display the relocations.");
  // GNU uses -wl, which CLI11 would parse as -w -l.
  static auto debug_line = readelf->add_flag("--wl", opts.debug_line, "Display debugger line numbers.");
  static auto debug_dump = readelf->add_option("--debug-dump", opts.debug_dump, "Display the listed DWARF sections.")
                               ->delimiter(',')
                               ->allow_extra_args(false)
                               ->check(CLI::IsMember({"abbrev", "frames", "info"}));
  static auto headers =
      readelf->add_flag("-e,--headers", "Display all the headers in the file.  Equivalent to -h -l -S");
  static auto all = readelf->add_flag("-a,--all", "Equivalent to specifying --file-header, --program-headers,\
--sections, --symbols, --relocs, --dynamic, --notes.");
  static auto file =
      readelf->add_option("elffile", opts.elffile, "The object file to be examined.")->expected(1)->required(true);
  readelf->callback([&]() {
    if (*all) {
      opts.file_header = opts.program_headers = opts.section_headers = opts.symbols = opts.notes = opts.relocs = true;
    }
    if (*headers) {
      opts.file_header = opts.program_headers = opts.section_headers = true;
    }
    flags.kind = detail::SharedFlags::Kind::TERM;
    task = [&]() { return std::make_unique<ReadElfTask>(opts); };
  });
}

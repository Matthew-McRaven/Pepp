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
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include "../../shared.hpp"
#include "../../task.hpp"
#include "../frontend.hpp"
#include "../name_value.hpp"
#include "core/architectures.hpp"
#include "core/driver/asmb_driver.hpp"
namespace ELFIO {
class elfio;
}

class AsTask : public Task {
public:
  struct Options {
    // At least one file_sources entry is required.
    std::vector<std::string> file_sources;
    std::string file_elf = "a.out", file_listing = "-", file_fmt_source = "", file_errs = "-";
    bool listing_enable = false;
    bool format_source_enable = false;
    pepp::tc::ListingOptions listing_options = {};
    pepp::Architecture arch = pepp::Architecture::NO_ARCH;
    // Symbols defined with --symdef, in command-line order.
    std::vector<std::pair<std::string, u32>> symdefs;
  };
  struct RISCVOptions {
    riscv::Extensions extensions;
  };
  struct PEP10Options {
    bool default_macros = true;
    // ELF files whose .debug_macro definitions are inserted, in command-line order. A later file's definitions shadow
    // an earlier file's.
    std::vector<std::string> macro_files;
  };
  struct PEP9Options {};
  using ArchOptions = std::variant<RISCVOptions, PEP10Options, PEP9Options>;

  AsTask(Options &opts, ArchOptions arch_opts);
  int run() override;

private:
  // Returns an error message if the options' inputs cannot be read.
  std::expected<pepp::tc::DriverOptions, std::string> prepare(const RISCVOptions &);
  std::expected<pepp::tc::DriverOptions, std::string> prepare(const PEP10Options &);
  std::expected<pepp::tc::DriverOptions, std::string> prepare(const PEP9Options &);
  Options &_opts;
  ArchOptions _arch_opts;
};

void registerAs(auto &app, task_factory_t &task, detail::SharedFlags &flags) {
  static AsTask::Options opts;
  static AsTask::RISCVOptions rv_opts;
  static AsTask::PEP10Options pep_opts;
  static AsTask::PEP9Options pep9_opts;
  static AsTask::ArchOptions arch_opts;
  static std::string a_text;
  static std::string march_text, mabi_text;
  static std::vector<std::string> symdef_text;
  static auto as_clone = app.add_subcommand("as", "GNU as-compatible assembler")->alias("pas");
  as_clone->allow_non_standard_option_names();
  static const auto march_opt =
      as_clone->add_option("-march", march_text, "Target architecture (e.g., rv32i, pep10, pep9)")
          ->option_text("<arch>")
          ->take_last();
  term::add_mabi_option(*as_clone, mabi_text);
  static const auto a_opts = as_clone
                                 ->add_option("-a", a_text,
                                              "Turn on listings, sub-options:\n"
                                              "c      omit false conditionals\n"
                                              "d      omit debugging directives\n"
                                              "m      include macro expansions\n"
                                              "=file  set listing file name (must be last sub-option)")
                                 ->expected(0, 1)
                                 ->default_val("")
                                 ->option_text("[suboption...]");
  as_clone->add_option("files", opts.file_sources, "Source file(s) to assemble")->required();
  as_clone->add_option("-o", opts.file_elf, "Output ELF file name")->option_text("<file>");
  static const auto fmt_opts =
      as_clone->add_option("--format", opts.file_fmt_source, "Output formatted source file name")
          ->option_text("<file>");

  as_clone->add_option("-e,--errors", opts.file_errs, "Output errors file name. Defaults to cerr")
      ->option_text("<file>");
  // One value per occurrence, so a following source file is not taken as a second definition.
  as_clone
      ->add_option("--defsym", symdef_text,
                   "Define a symbol, with a signed decimal, unsigned decimal, or 0x-prefixed hex value.")
      ->option_text("<name>=<value>")
      ->allow_extra_args(false)
      ->take_all()
      ->check(CLI::Validator(
          [](std::string &arg) -> std::string {
            return parse_name_value<u32>(arg) ? "" : "expected <name>=<integer value>";
          },
          ""));
  as_clone
      ->add_flag("--default-macros,!--no-default-macros", pep_opts.default_macros,
                 "Insert the default macros (Pep/10 only)")
      ->default_val(true);
  // One file per occurrence, so a following source file is not taken as a second ELF.
  as_clone
      ->add_option("--macros-of", pep_opts.macro_files,
                   "Insert the macros defined in an ELF file's .debug_macro section")
      ->option_text("<file>")
      ->allow_extra_args(false);

  as_clone->callback([&]() {
    opts.symdefs.clear();
    for (const auto &arg : symdef_text) opts.symdefs.push_back(*parse_name_value<u32>(arg));
    opts.format_source_enable = fmt_opts->count() > 0;
    // Use count() rather than a_text.empty(), since a bare "-a"  and an absent "-a" both leave a_text == "".
    opts.listing_enable = a_opts->count() > 0;
    // Handle -march
    using PA = pepp::Architecture;
    if (march_text.starts_with("rv")) {
      const auto extensions = term::parse_riscv_march(march_text);
      if (!extensions) throw CLI::ValidationError("error: " + extensions.error());
      rv_opts.extensions = *extensions;
      opts.arch = PA::RISCV;
    } else if (march_text.rfind("pep10", 0) == 0) opts.arch = PA::PEP10;
    else if (march_text.rfind("pep9", 0) == 0) opts.arch = PA::PEP9;
    else if (march_text.rfind("pep8", 0) == 0) opts.arch = PA::PEP8;
    if (const auto checked = term::check_mabi(opts.arch, mabi_text); !checked)
      throw CLI::ValidationError("error: " + checked.error());
    if (opts.arch == PA::RISCV) arch_opts = rv_opts;
    else if (opts.arch == PA::PEP9) arch_opts = pep9_opts;
    else arch_opts = pep_opts;

    // -a flags adjust the architecture's default listing.
    opts.listing_options = pepp::tc::default_formatting(opts.arch).listing_options;
    // Handle listing options.
    if (!a_text.empty()) {
      const auto eq_pos = a_text.find('=');
      const std::string sub_flags = a_text.substr(0, eq_pos);
      if (sub_flags.find('c') != std::string::npos) opts.listing_options.omit_false_conditionals = true;
      if (sub_flags.find('d') != std::string::npos) opts.listing_options.omit_debugging_directives = true;
      if (sub_flags.find('m') != std::string::npos) opts.listing_options.include_macro_expansions = true;
      if (eq_pos != std::string::npos) opts.file_listing = a_text.substr(eq_pos + 1);
    }

    flags.kind = detail::SharedFlags::Kind::TERM;
    task = [&]() { return std::make_unique<AsTask>(opts, arch_opts); };
  });
}

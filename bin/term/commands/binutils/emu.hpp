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
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include "../../shared.hpp"
#include "../../task.hpp"
#include "../name_value.hpp"
#include "core/integers.h"
#include "core/sim/cores/cpu/pep/flat_profile.hpp"

class System;

class PeppEmulator : public Task {
public:
  enum class SystemEnu { RV32I, Pep10 };
  // A file, and the path of the device it belongs to. An ELF file with no device targets the system's default
  // Loadable; the memory-mapped IO options always name theirs.
  struct DeviceFile {
    std::string device, file;
  };
  struct Options {
    // If a string, treat it as a path to a JSON file which should be parsed to create the system.
    std::variant<SystemEnu, std::string> system = SystemEnu::Pep10;
    // Named registers/fields set initialization and their values. Negative values stored as two's complement.
    std::vector<std::pair<std::string, u64>> set_registers;
    // Named registers/fields printed to stdout at the end of execution.
    std::vector<std::string> print_registers;
    // Print instructions before the execute.
    bool echo_instructions = false;
    // Print the number of executed instructions to stderr.
    bool print_steps = false;
    // Print the user program's maximum stack usage in bytes to stderr.
    bool print_stack_usage = false;
    // Record the run into a trace buffer and report its footprint afterwards.
    bool trace_stats = false;
    // The length of the longest opcode sequence to count. 0 means no histogram.
    u32 histogram_max_length = 0;
    // Print the number of instructions executed by each function to stderr.
    bool flat_profile = false;
    // Fail after this many system ticks. 0 means no limit.
    u64 max_steps = 0;
    // Input object code files and the device into which they should be loaded.
    std::vector<DeviceFile> elf_files;
    // Files buffered behind memory-mapped input devices, and the files output devices are written to. File - indicates
    // stdin/stdout.
    std::vector<DeviceFile> mmi, mmo;
  };
  PeppEmulator(Options &opts);
  int run() override;

private:
  // Create the loader's trace program from the input object code, the standard OS if no input replaces it, each core's
  // reset program, and --set-reg. Non-0 return should terminate this process.
  int do_load(System &system);
  int do_input(System &system);
  int do_output(System &system);
  // Execute the system until it halts or max_steps ticks have elapsed.
  // Non-0 return should terminate this process.
  int do_run(System &system);
  // Print the registers and fields of --print-reg as well as copying memory-mapped output to the correct files.
  int do_print(System &system);

  Options &_opts;
  // Set under --flat-profile. do_load() adds the functions of each object file.
  std::optional<FlatProfile> _flat_profile;
};

// Splits [<device>=]<file> on its first '='.
inline PeppEmulator::DeviceFile parse_device_file(std::string_view arg) {
  const auto eq = arg.find('=');
  if (eq == std::string_view::npos) return {.device = "", .file = std::string(arg)};
  return {.device = std::string(arg.substr(0, eq)), .file = std::string(arg.substr(eq + 1))};
}

void registerEmu(auto &app, task_factory_t &task, detail::SharedFlags &flags) {
  static PeppEmulator::Options opts;
  using SystemEnu = PeppEmulator::SystemEnu;
  static SystemEnu system = SystemEnu::Pep10;
  static std::string system_json;
  static auto pemu = app.add_subcommand("emu", "new simulator")->alias("pemu");
  static auto system_group = pemu->add_option_group("System", "Select the simulated system")->require_option(0, 1);
  system_group->add_option("--system", system, "Use a built-in system")
      ->transform(CLI::CheckedTransformer(
          std::map<std::string, SystemEnu>{
              {"rv32i", SystemEnu::RV32I},
              {"pep10", SystemEnu::Pep10},
          },
          CLI::ignore_case));
  static auto system_json_opt =
      system_group->add_option("--system-json", system_json, "Use a custom system")->option_text("<name>");
  static std::vector<std::string> set_reg_text;
  // One value per occurrence, so a following positional argument is not taken as a second register.
  pemu->add_option("--set-reg", set_reg_text,
                   "Set a register or field after the system is initialized, with a signed decimal, unsigned "
                   "decimal, or 0x-prefixed hex value. May be repeated.")
      ->option_text("<name>=<value>")
      ->allow_extra_args(false)
      ->take_all()
      ->check(CLI::Validator(
          [](std::string &arg) -> std::string {
            return parse_name_value<u64>(arg) ? "" : "expected <name>=<integer value>";
          },
          ""));
  pemu->add_option(
          "--print-reg", opts.print_registers,
          "Print a register or field as <name>=<hex value> after the simulated program terminates. May be repeated.")
      ->option_text("<name>")
      ->allow_extra_args(false)
      ->take_all();
  pemu->add_flag("--echo-instructions", opts.echo_instructions,
                 "Print each instruction to stdout as a listing line before it executes.");
  pemu->add_flag("--print-steps", opts.print_steps, "Print the number of executed instructions to stderr.");
  pemu->add_flag("--print-stack-usage", opts.print_stack_usage,
                 "Print the user program's maximum stack usage in bytes to stderr.");
  auto *trace_stats =
      pemu->add_flag("--trace-stats", opts.trace_stats,
                     "Record the program into a trace buffer while it runs, then report the trace's size per "
                     "instruction to stderr. Tracing slows the simulation so it is off by default.");
  pemu->add_option("--histogram", opts.histogram_max_length,
                   "Print the most frequent opcode sequences of each length to stderr. <count> is the length of the "
                   "longest sequence.")
      ->option_text("<count>")
      ->check(CLI::PositiveNumber)
      ->needs(trace_stats);
  pemu->add_flag("--flat-profile", opts.flat_profile,
                 "Print the number of instructions executed in each function to stderr, without those of its callees. "
                 "Requires debugging information, so pass -g to cc when compiling and when linking. "
                 "Lists an assembly function only if it has a .SIZE directive. Outside the operating system, steps in "
                 "other code count as <unknown>.")
      ->needs(trace_stats);
  pemu->add_option(
          "--max-steps", opts.max_steps,
          "Stop with an error if the program has not halted after this many instructions. Use 0 to run forever it.")
      ->option_text("<ticks>");
  static std::vector<std::string> file_text;
  pemu->add_option("objects", file_text,
                   "Object file(s) to load into the simulation. Prefix a file with <device>= to choose the device it "
                   "loads into; otherwise it loads into the system's only loadable device. On Pep/10, the standard OS "
                   "is also loaded unless a file loads the dispatcher vector at 0xFFF9.")
      ->option_text("[<device>=]<file>")
      ->required()
      ->check(CLI::Validator(
          [](std::string &arg) -> std::string {
            auto input = parse_device_file(arg);
            if (input.file.empty()) return "expected [<device>=]<file>";
            else if (arg.find('=') == 0) return "expected a device name before '='";
            return CLI::ExistingFile(input.file);
          },
          ""));

  // Both name a device, since a system can have any number of memory-mapped FIFOs.
  static std::vector<std::string> mmi_text, mmo_text;
  pemu->add_option("--mmi", mmi_text,
                   "Buffer a file behind a memory-mapped input device, which must be a FIFO. The value `-` takes the "
                   "bytes from stdin. May be repeated.")
      ->option_text("<device>=<file>")
      ->allow_extra_args(false)
      ->take_all()
      ->check(CLI::Validator(
          [](std::string &arg) -> std::string {
            auto input = parse_device_file(arg);
            if (input.device.empty() || input.file.empty()) return "expected <device>=<file>";
            else if (input.file == "-") return "";
            return CLI::ExistingFile(input.file);
          },
          ""));
  pemu->add_option("--mmo", mmo_text,
                   "Write a memory-mapped output device's bytes to a file once the program stops. The device must be "
                   "a FIFO, and the value `-` writes to stdout. May be repeated.")
      ->option_text("<device>=<file>")
      ->allow_extra_args(false)
      ->take_all()
      ->check(CLI::Validator(
          [](std::string &arg) -> std::string {
            auto output = parse_device_file(arg);
            return output.device.empty() || output.file.empty() ? "expected <device>=<file>" : "";
          },
          ""));

  pemu->callback([&]() {
    opts.set_registers.clear();
    for (const auto &arg : set_reg_text) opts.set_registers.push_back(*parse_name_value<u64>(arg));
    opts.elf_files.clear();
    for (const auto &arg : file_text) opts.elf_files.push_back(parse_device_file(arg));
    opts.mmi.clear(), opts.mmo.clear();
    for (const auto &arg : mmi_text) opts.mmi.push_back(parse_device_file(arg));
    for (const auto &arg : mmo_text) opts.mmo.push_back(parse_device_file(arg));
    if (system_json_opt->count() > 0) opts.system = system_json;
    else opts.system = system;
    flags.kind = detail::SharedFlags::Kind::TERM;
    task = [&]() { return std::make_unique<PeppEmulator>(opts); };
  });
}

#include "emu.hpp"
#include <algorithm>
#include <filesystem>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <sstream>
#include <vector>
#include "../link_os.hpp"
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/arch/pepx/isa/pep_description.hpp"
#include "core/formats/elf/packed_input_group.hpp"
#include "core/formats/elf/packed_io.hpp"
#include "core/math/geom/interval.hpp"
#include "core/sim/api/loadable.hpp"
#include "core/sim/cores/cpu/pep/pep_instruction_histogram.hpp"
#include "core/sim/cores/cpu/pep/pep_isa.hpp"
#include "core/sim/cores/cpu/pep/pep_pc_histogram.hpp"
#include "core/sim/debugger/register_scanner.hpp"
#include "core/sim/debugger/trace_device.hpp"
#include "core/sim/debugger/tvm_tracebuffer.hpp"
#include "core/sim/devicetree.hpp"
#include "core/sim/loader.hpp"
#include "core/sim/memory/io/fifo.hpp"
#include "core/sim/system.hpp"
#include "core/sim/systemparser.hpp"

namespace {
// True if value, possibly a negative number in two's complement, can be stored in width bits without losing
// information.
bool fits(u64 value, u8 width) {
  if (width == 0) return value == 0;
  else if (width >= 64 || value >> width == 0) return true;
  const auto as_signed = static_cast<i64>(value);
  return as_signed < 0 && as_signed >= -(i64(1) << (width - 1));
}

// Returns true if a loadable segment of the group contains the address.
bool loads_address(const pepp::bts::AnyElfGroup &group, u16 address) {
  const auto holds = [address](const auto &segment) {
    return pepp::core::contains(segment.second, static_cast<decltype(segment.second.lower())>(address));
  };
  return std::visit([&](const auto &files) { return std::ranges::any_of(loadable_segments(*files), holds); }, group);
}

// Resolve a potentially ambiguous device name, returning nullptr if there is not exactly 1 match.
Device *find_device(System &system, const std::string &name) {
  const auto matches = system.find_all(name);
  if (matches.size() == 1) return matches.front();
  else if (matches.empty()) std::cerr << "Error: No device named " << name << "\n";
  else {
    std::cerr << "Error: More than one device is named " << name << ". Choose from:";
    for (const auto *dev : matches) std::cerr << " " << dev->config().fullname;
    std::cerr << "\n";
  }
  return nullptr;
}

FIFORegister *find_fifo(System &system, const std::string &name) {
  auto *dev = find_device(system, name);
  if (dev == nullptr) return nullptr;
  auto *fifo = dynamic_cast<FIFORegister *>(dev);
  if (fifo == nullptr) std::cerr << "Error: " << name << " is not a memory-mapped FIFO\n";
  return fifo;
}

// Look up a register or field by name, reporting an error unless there is exactly one match.
std::optional<RegisterScan::RegisterRef> lookup(RegisterScan &scan, const std::string &name) {
  const auto ref = scan.find(name);
  if (!ref) std::cerr << "Error: No unique register or field named " << name << "\n";
  return ref;
}

// Returns the system's last Pep CPU, or nullptr if it has none.
const PepISA3CPU *find_pep_cpu(System &system) {
  const PepISA3CPU *cpu = nullptr;
  for (auto *dev : *system.root())
    if (const auto *found = dynamic_cast<const PepISA3CPU *>(dev); found != nullptr) cpu = found;
  return cpu;
}

// The maximum stack usage of the user program. The OS calls it at address 0.
class StackUsage {
public:
  StackUsage(RegisterScan &scan, RegisterScan::RegisterRef sp, RegisterScan::RegisterRef pc)
      : _scan(scan), _sp(sp), _pc(pc) {}

  // Call before every tick.
  void sample() {
    const auto sp = _scan.read<u16>(_sp, RegisterScan::Level::Host);
    if (!_entry_sp) {
      if (_scan.read<u16>(_pc, RegisterScan::Level::Host) == 0) _entry_sp = _lowest_sp = sp;
    } else if (sp == static_cast<u16>(*_entry_sp + sizeof(u16))) _returned = true;
    else if (!_returned) _lowest_sp = std::min(_lowest_sp, sp);
  }

  // Returns the maximum stack usage in bytes, or nullopt if the PC was never 0.
  std::optional<u16> bytes() const {
    if (!_entry_sp) return std::nullopt;
    return static_cast<u16>(*_entry_sp - _lowest_sp);
  }

private:
  RegisterScan &_scan;
  RegisterScan::RegisterRef _sp, _pc;
  std::optional<u16> _entry_sp;
  u16 _lowest_sp = 0;
  // True after the program returns, since the OS then pushes below the entry SP to report a nonzero result of main.
  bool _returned = false;
};

// The most sequences printed by --histogram for each length.
constexpr int max_printed_sequences = 10;

// Returns the mnemonic and any addressing mode of an opcode (e.g., `ASLA` or `LDWA,s`), or `<illegal>`.
std::string stringize_opcode(const pep::ISADescription &isa, u8 opcode) {
  const auto *row = pep::row_of(isa.instructions, opcode);
  if (row == nullptr) return "<illegal>";
  const auto mode = pep::low_bit_mode(row->low_bits, static_cast<u8>(opcode - row->base));
  if (mode == pep::AddrMode::Unary) return std::string(row->mnemonic);
  return fmt::format("{},{}", row->mnemonic, pep::pep10::dialect().name(mode));
}

// Prints the most frequent opcode sequences of each length to stderr.
void print_histogram(const PepInstructionHistogram &histogram, const pep::ISADescription &isa, u32 max_length) {
  using Sequence = pepp::bts::PrefixHistogram<u32>::Sequence;
  const auto &prefixes = histogram.histogram();
  const auto to_name = [&isa](u32 opcode) { return stringize_opcode(isa, static_cast<u8>(opcode)); };
  for (u32 length = 1; length <= max_length; ++length) {
    const auto total = prefixes.total_count(length);
    if (total == 0) continue;
    std::vector<Sequence> sorted;
    std::ranges::copy(prefixes.sequences(length), std::back_inserter(sorted));
    std::ranges::stable_sort(sorted, std::ranges::greater{}, &Sequence::count);
    std::cerr << "length " << length << ":\n";
    for (const auto &sequence : sorted | std::views::take(max_printed_sequences)) {
      auto names = sequence.elements() | std::views::transform(to_name);
      std::cerr << fmt::format("{:8.2f}%{:>11}  {}\n", 100.0 * sequence.count() / total, sequence.count(),
                               fmt::join(names, " ; "));
    }
  }
}

// Prints the functions to stderr as a table, keeping their order.
void print_flat_profile(std::span<const FunctionSteps> functions) {
  u64 total = 0;
  for (const auto &function : functions) total += function.steps;

  std::cerr << "Flat profile:\n  %   cumulative     self\n steps     steps    steps  name\n";
  u64 cumulative = 0;
  for (const auto &[name, steps] : functions) {
    cumulative += steps;
    std::cerr << fmt::format("{:6.2f}{:>10}{:>9}  {}\n", 100.0 * steps / total, cumulative, steps, name);
  }
}
} // namespace

PeppEmulator::PeppEmulator(Options &opts) : _opts(opts) {}

int PeppEmulator::do_load(System &system) {
  // Which device an unnamed file loads into, and what to suggest when there is more than one candidate.
  std::vector<Device *> loadables;
  for (auto *dev : *system.root())
    if (dev->capability<Loadable>() != nullptr) loadables.push_back(dev);

  Loader loader(&system);
  // The CPU starts at the address in the dispatcher vector, so a file that loads the vector replaces the standard OS.
  const auto dispatcher = static_cast<u16>(pep::pep10::MemoryVectors::Dispatcher);
  const auto *builtin = std::get_if<SystemEnu>(&_opts.system);
  bool needs_os = builtin && *builtin == SystemEnu::Pep10;
  for (const auto &[device, file] : _opts.elf_files) {
    Device *dest = nullptr;
    if (!device.empty()) {
      if (dest = find_device(system, device); dest == nullptr) return 1;
      else if (dest->capability<Loadable>() == nullptr) {
        std::cerr << "Error: " << device << " cannot be loaded into\n";
        return 1;
      }
    } else if (loadables.size() == 1) dest = loadables.front();
    else if (loadables.empty()) {
      std::cerr << "Error: The system has no loadable device to load " << file << " into\n";
      return 1;
    } else {
      std::cerr << "Error: The system has more than one loadable device, so " << file
                << " must name one with <device>=. Choose from:";
      for (const auto *dev : loadables) std::cerr << " " << dev->config().fullname;
      std::cerr << "\n";
      return 1;
    }

    try {
      auto group = pepp::bts::to_input_group(pepp::bts::open_input_elf(file));
      const bool is_os = loads_address(group, dispatcher);
      if (is_os) needs_os = false;
      if (_flat_profile && is_os) _flat_profile->add_operating_system(group);
      else if (_flat_profile) _flat_profile->add_program(group);
      loader.add_group(std::move(group), dest->id());
    } catch (const std::exception &e) {
      std::cerr << "Error: Could not load " << file << ": " << e.what() << "\n";
      return 1;
    }
  }

  if (_flat_profile && !_flat_profile->has_debug_info()) {
    std::cerr << "Error: No function has debugging information. Compile and link the program with -g to print a flat "
                 "profile\n";
    return 1;
  }

  if (needs_os) {
    auto logger = term::stderr_logger("emu");
    const auto os = term::link_os(logger, term::pep10_book(), pepp::tc::OSKind::Full, std::nullopt);
    if (!os.executable) return 1;
    auto group = pepp::bts::to_input_group(os.executable->open());
    if (_flat_profile) _flat_profile->add_operating_system(group);
    loader.add_group(std::move(group), loadables.front()->id());
  }

  // Cores may depend on memory being initialized (e.g., Pep/10s memory vectors), so perform per-core init after program
  // load.
  try {
    for (auto *dev : *system.root())
      if (auto *loadable = dev->capability<Loadable>()) loadable->register_core_init(loader);
  } catch (const std::exception &e) {
    std::cerr << "Error: Could not initialize cores: " << e.what() << "\n";
    return 1;
  }

  // Inject command-line-provided register values. Last so they can override any per-core init.
  auto *scan = system.register_scan();
  for (const auto &[name, value] : _opts.set_registers) {
    const auto ref = lookup(*scan, name);
    if (!ref) return 1;
    else if (const auto width = scan->bit_width(*ref); !fits(value, width)) {
      std::cerr << "Error: Value for " << name << " does not fit in " << int(width) << " bits\n";
      return 1;
    } else if (!loader.set_register(*ref, value)) {
      std::cerr << "Error: Could not set " << name << "\n";
      return 1;
    }
  }

  if (!loader.run()) {
    std::cerr << "Error: Loading failed with stop cause " << static_cast<int>(loader.stop_cause()) << "\n";
    return 1;
  }
  return 0;
}

int PeppEmulator::do_input(System &system) {
  for (const auto &[device, file] : _opts.mmi) {
    auto *fifo = find_fifo(system, device);
    if (fifo == nullptr) return 1;
    std::ostringstream buffer;
    if (file == "-") buffer << std::cin.rdbuf();
    else if (std::ifstream in(file, std::ios::binary); !in) {
      std::cerr << "Error: Could not open " << file << " for reading\n";
      return 1;
    } else if (buffer << in.rdbuf(); in.bad()) {
      std::cerr << "Error: Could not read " << file << "\n";
      return 1;
    }
    const auto bytes = buffer.str();
    for (const auto byte : bytes) fifo->input().push(static_cast<u8>(byte));
  }
  return 0;
}

int PeppEmulator::do_output(System &system) {
  for (const auto &[device, file] : _opts.mmo) {
    auto *fifo = find_fifo(system, device);
    if (fifo == nullptr) return 1;
    std::string bytes;
    for (auto it = fifo->output().begin(); it != fifo->output().end(); ++it) bytes.push_back(static_cast<char>(*it));
    if (file == "-") {
      std::cout << bytes;
      if (!std::cout.flush()) {
        std::cerr << "Error: Could not write " << device << " to stdout\n";
        return 1;
      }
    } else if (std::ofstream out(file, std::ios::binary | std::ios::trunc); !out) {
      std::cerr << "Error: Could not open " << file << " for writing\n";
      return 1;
    } else if (out.write(bytes.data(), bytes.size()); !out.flush()) {
      std::cerr << "Error: Could not write " << device << " to " << file << "\n";
      return 1;
    }
  }
  return 0;
}

int PeppEmulator::do_run(System &system) {
  // Only needed to render listing lines. The clock tree decides what actually gets ticked.
  Loadable *echo_from = nullptr;
  if (_opts.echo_instructions) {
    for (auto *dev : *system.root())
      if (auto *as_core = dev->capability<Loadable>(); as_core != nullptr) echo_from = as_core;
    if (echo_from == nullptr) {
      std::cerr << "Error: The system has no core to echo instructions from\n";
      return 1;
    }
  }
  std::optional<StackUsage> stack_usage;
  if (_opts.print_stack_usage) {
    auto *scan = system.register_scan();
    const auto sp = lookup(*scan, "SP"), pc = lookup(*scan, "PC");
    if (!sp || !pc) return 1;
    stack_usage.emplace(*scan, *sp, *pc);
  }
  try {
    // Runs until every clock is disabled, e.g., by writing pwrOff. Each listing line is captured before its tick so
    // that nothing is printed for an instruction which never runs.
    u64 steps = 0;
    bool running = true;
    while (running) {
      if (_opts.max_steps != 0 && steps == _opts.max_steps) {
        std::cerr << "Error: Simulation stopped: the program did not halt within " << _opts.max_steps << " ticks\n";
        return 1;
      }
      const auto line = echo_from != nullptr ? echo_from->stringize_next_instruction() : std::string{};
      if (stack_usage) stack_usage->sample();
      running = std::get<0>(system.tick()) != Device::ID{};
      // The last tick finds every clock disabled, and executes nothing.
      if (running) ++steps;
      // TODO: should output stringized content from the core that just steppd, not out "loadable"
      if (running && echo_from != nullptr) std::cout << line << '\n';
    }
    if (_opts.print_steps) std::cerr << "steps: " << steps << '\n';
    if (stack_usage) {
      const auto bytes = stack_usage->bytes();
      if (!bytes) {
        std::cerr << "Error: The program counter never reached 0, so there is no stack usage to print\n";
        return 1;
      }
      std::cerr << "stack usage: " << *bytes << '\n';
    }
  } catch (const std::exception &e) {
    std::cerr << "Error: Simulation stopped: " << e.what() << "\n";
    return 1;
  }
  return 0;
}

int PeppEmulator::do_print(System &system) {
  auto *scan = system.register_scan();
  for (const auto &name : _opts.print_registers) { // Printed in the same format of --set-reg.
    const auto ref = lookup(*scan, name);
    if (!ref) return 1;
    try {
      const auto value = scan->read<u64>(*ref);
      std::cout << fmt::format("{}=0x{:0{}X}\n", name, value, (scan->bit_width(*ref) + 3) / 4);
    } catch (const std::runtime_error &e) {
      std::cerr << "Error: Could not read " << name << ": " << e.what() << "\n";
      return 1;
    }
  }
  return 0;
}

int PeppEmulator::run() {
  std::unique_ptr<System> system;
  if (std::holds_alternative<std::string>(_opts.system))
    throw std::runtime_error("Custom system JSON not yet supported");
  else {
    switch (std::get<SystemEnu>(_opts.system)) {
    case SystemEnu::RV32I: system = create_standard_rv32_system(); break;
    case SystemEnu::Pep10: system = create_standard_pep10_system(); break;
    }
  }
  if (system == nullptr) throw std::runtime_error("Failed to create system");

  // Only create (and enable) trace buffer if requested,
  trace::BufferDevice *trace_buffer = nullptr;
  if (_opts.trace_stats) {
    // Two slots suffice, since the callback below releases each slot as it fills.
    trace::BufferDevice::Configuration cfg{Device::Configuration{.basename = "trace"}, 2};
    trace_buffer = system->make_device<trace::BufferDevice>(cfg);
  }
  system->initialize();
  const PepISA3CPU *cpu = find_pep_cpu(*system);
  std::optional<PepInstructionHistogram> histogram;
  std::optional<PepPCHistogram> pc_histogram;
  // The next record to add to the histograms.
  tvm::Cursor unread;
  const auto add_records = [&histogram, &pc_histogram, &unread](tvm::TraceBuffer &tb) {
    const auto end = tb.cursor();
    if (histogram) histogram->add(tb.range(unread, end));
    if (pc_histogram) pc_histogram->add(tb.range(unread, end));
    unread = end;
  };
  if (trace_buffer != nullptr) {
    auto &tb = trace_buffer->buffer();
    tb.on_watermark(1.0f / tb.ring_size(), [&tb, &unread, &add_records] {
      add_records(tb);
      tb.acknowledge(unread);
    });
  }

  if (_opts.print_stack_usage && cpu == nullptr) {
    std::cerr << "Error: --print-stack-usage needs a system with a Pep CPU\n";
    return 1;
  } else if (_opts.flat_profile && cpu == nullptr) {
    std::cerr << "Error: --flat-profile needs a system with a Pep CPU\n";
    return 1;
  } else if (_opts.flat_profile) _flat_profile.emplace();

  if (const auto code = do_load(*system); code != 0) return code;

  // If tracing is enabled, wait to enable tracing until after initialization + loading.
  if (trace_buffer != nullptr) {
    if (_opts.histogram_max_length != 0) {
      if (cpu == nullptr) {
        std::cerr << "Error: --histogram needs a system with a Pep CPU\n";
        return 1;
      }
      histogram.emplace(*cpu, trace_buffer->buffer(), system->buffer_manager(), _opts.histogram_max_length);
    }
    if (_opts.flat_profile) pc_histogram.emplace(*cpu, trace_buffer->buffer(), system->buffer_manager());
    unread = trace_buffer->buffer().cursor();
    for (auto *dev : *system->root()) trace_buffer->trace(dev->id(), true);
  }

  if (const auto code = do_input(*system); code != 0) return code;
  else if (const auto code = do_run(*system); code != 0) return code;
  else if (const auto code = do_output(*system); code != 0) return code;
  else if (const auto code = do_print(*system); code != 0) return code;

  if (trace_buffer != nullptr) {
    auto &tb = trace_buffer->buffer();
    try {
      add_records(tb);
    } catch (const std::exception &e) {
      std::cerr << "Error: Simulation stopped: " << e.what() << "\n";
      return 1;
    }
    std::cerr << tb.describe("pemu") << '\n';
    if (histogram) print_histogram(*histogram, *cpu->isa_description(), _opts.histogram_max_length);
    if (pc_histogram) print_flat_profile(_flat_profile->functions(pc_histogram->counts()));
  }

  return 0;
}

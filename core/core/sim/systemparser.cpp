#include "systemparser.hpp"
#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <nlohmann/json.hpp>
#include "core/ds/string_compare.hpp"
#include "core/sim/cores/cpu/pep/pep_isa.hpp"
#include "core/sim/cores/cpu/pep/pep_uarch.hpp"
#include "core/sim/clocktree.hpp"
#include "core/sim/cores/cpu/rv32/rv_isa.hpp"
#include "core/sim/memory/bus/simplebus.hpp"
#include "core/sim/memory/io/fifo.hpp"
#include "core/sim/memory/io/state.hpp"
#include "core/sim/memory/ram/dense.hpp"
#include "core/sim/memory/ram/sparse.hpp"
#include "core/sim/system.hpp"

template <std::integral T> T as_int(const nlohmann::json &value) {
  using l = std::numeric_limits<T>;
  if constexpr (std::is_unsigned_v<T>) {
    if (value.is_number_unsigned()) {
      u64 v = value.get<u64>();
      if (v > l::max()) throw ParsingError("Unsigned integer field too large");
      return static_cast<T>(v);
    } else if (value.is_number_integer()) {
      i64 v = value.get<i64>();
      if (v < 0) throw ParsingError("Unsigned integer field cannot be negative");
      return static_cast<T>(v);
    }
  } else {
    if (value.is_number_integer()) {
      i64 v = value.get<i64>();
      if (v < l::min() || v > l::max()) throw ParsingError("Signed integer field out of range");
      return static_cast<T>(v);
    } else if (value.is_number_unsigned()) {
      u64 v = value.get<u64>();
      if (v > static_cast<u64>(l::max())) throw ParsingError("Signed integer field out of range");
      return static_cast<T>(v);
    }
  }
  // If we've made it to here, it's a string or not an integer
  if (!value.is_string()) throw ParsingError("Field must be an integer or string containing an integer");
  auto str = value.get<std::string>();
  int base = 10, prefix_size = 0, sign = 1;
  // Extract base from prefix, and handle explict signs for decimals.
  if (str.starts_with("0b") || str.starts_with("0B")) base = 2, prefix_size = 2;
  else if (str.starts_with("0o") || str.starts_with("0O")) base = 8, prefix_size = 2;
  else if (str.starts_with("0x") || str.starts_with("0X")) base = 16, prefix_size = 2;
  else if (str.starts_with("-")) prefix_size = 1, sign = -1;
  else if (str.starts_with("+")) prefix_size = 1;
  // Throw erorr if - and unsigned type.
  if (std::is_unsigned_v<T> && sign < 0) throw ParsingError("Unsigned integer field cannot be negative");

  auto sub = str.substr(prefix_size);
  T ret;
  const auto* sub_end = sub.data() + sub.size();
  auto [ptr, ec] = std::from_chars(sub.data(), sub_end, ret, base);
  if (ec != std::errc() || ptr != sub_end) throw ParsingError("Failed to parse integer from string");
  return static_cast<T>(sign) * ret;
}

i8 as_i8(const nlohmann::json &node) { return as_int<i8>(node); }

u8 as_u8(const nlohmann::json &node) { return as_int<u8>(node); }

i16 as_i16(const nlohmann::json &node) { return as_int<i16>(node); }

u16 as_u16(const nlohmann::json &node) { return as_int<u16>(node); }

i32 as_i32(const nlohmann::json &node) { return as_int<i32>(node); }

u32 as_u32(const nlohmann::json &node) { return as_int<u32>(node); }

u64 as_u64(const nlohmann::json &node) { return as_int<u64>(node); }

void parse_standard_fields(const nlohmann::json &node, Device::Configuration &cfg) {
  if (node.contains("compatible") && !node["compatible"].is_null())
    cfg.compatible = node["compatible"].get<std::string>();
  if (node.contains("basename") && !node["basename"].is_null()) cfg.basename = node["basename"].get<std::string>();
}

// Helper which can choose between dense and sparse RAM based on the provided properties.
// e.g., choose dense when size is small and sparse when large.
Device *parse_node_ram(const nlohmann::json &node, System *sys, Device *parent);
void prefill_node_ram(nlohmann::json &obj);
std::unique_ptr<DeviceSerializer> make_serializer_ram() {
  DeviceSerializer s{
      .parser = parse_node_ram,
      .prefill = prefill_node_ram,
      .serialize = nullptr,
      .compatible = "ram",
  };
  return std::make_unique<DeviceSerializer>(std::move(s));
}

// Use immediately-invoked function expression to avoid the fact that intiailizer-list elements are copied, which breaks
// with unique_ptr.
static const std::unordered_map<std::string, std::unique_ptr<DeviceSerializer>, pepp::bts::cs_hash, pepp::bts::cs_eq>
    parsers = [] {
      std::unordered_map<std::string, std::unique_ptr<DeviceSerializer>, pepp::bts::cs_hash, pepp::bts::cs_eq> m;
      m.emplace(Dense::compatible, Dense::make_serializer());
      m.emplace(Sparse::compatible, Sparse::make_serializer());
      m.emplace("ram", make_serializer_ram());
      m.emplace(SimpleBus::compatible, SimpleBus::make_serializer());
      m.emplace(FIFORegister::compatible, FIFORegister::make_serializer());
      m.emplace(StateRegister::compatible, StateRegister::make_serializer());
      m.emplace(PepISA3CPU::compatible, PepISA3CPU::make_serializer());
      m.emplace(PepMicroCPU::compatible, PepMicroCPU::make_serializer());
      m.emplace(RV32CPU::compatible, RV32CPU::make_serializer());
      m.emplace(pepp::IdealClock::compatible, pepp::IdealClock::make_serializer());
      m.emplace(pepp::JitteryClock::compatible, pepp::JitteryClock::make_serializer());
      m.emplace(pepp::ScaledClock::compatible, pepp::ScaledClock::make_serializer());
      m.emplace(pepp::MuxClock::compatible, pepp::MuxClock::make_serializer());
      return m;
    }();

// Helpers which choose between available RAM modules depending on the configuration properties.
Device *parse_node_ram(const nlohmann::json &self, System *sys, Device *parent) {
  if (true) return parsers.find("ram,dense")->second->parser(self, sys, parent);
  else return parsers.find("ram,sparse")->second->parser(self, sys, parent);
}
void prefill_node_ram(nlohmann::json &obj) {
  obj["compatible"] = "ram";
  obj["basename"];
  obj["min_offset"];
  obj["max_offset"];
  obj["fill"] = 0;
}

// Helper to identify the right parser based on compatible value and invoke it.
Device *dispatch_parser(const nlohmann::json &node, System *sys, Device *parent) {
  auto compatible = node["compatible"].get<std::string>();
  auto it = parsers.find(compatible);
  if (it == parsers.end()) throw ParsingError("Unknown compatible type: " + compatible);
  return it->second->parser(node, sys, parent);
}

// Handle recursion into children nodes. Parse each child, then recurse into that node's children.
void dispatch_children(const nlohmann::json &node, System *sys, Device *parent) {
  if (!node.contains("children")) return;
  auto children = node["children"];
  if (!children.is_array()) throw ParsingError("Children must be an array");
  for (const auto &child : children) {
    auto dev = dispatch_parser(child, sys, parent);
    dispatch_children(child, sys, dev);
  }
}

std::unique_ptr<System> parse_system(std::string_view body) {
  nlohmann::json as_json;
  try {
    as_json = nlohmann::json::parse(body);
  } catch (const nlohmann::json::parse_error &e) {
    throw ParsingError("Failed to parse system description: " + std::string(e.what()));
  }
  if (!as_json.is_object()) throw ParsingError("System description must be a JSON object");
  auto system = create_system(as_json);
  // Handle the recursive step where all children are recursively constructed.
  dispatch_children(as_json, system.get(), system.get());
  return system;
}

Device *create_device(const nlohmann::json &obj, System *sys, Device *parent) {
  if (sys == nullptr) throw ParsingError("System must be non-null");
  if (parent == nullptr) parent = sys;
  return dispatch_parser(obj, sys, parent);
}

void prefill_keys(nlohmann::json &obj, std::string_view compatible) {
  if (auto it = parsers.find(compatible); it != parsers.end()) it->second->prefill(obj);
}

std::unique_ptr<System> create_system(const nlohmann::json &obj) {
  System::Configuration cfg;
  try {
    parse_standard_fields(obj, cfg);
    if (cfg.compatible.empty()) cfg.compatible = System::compatible;
    else if (cfg.compatible != System::compatible)
      throw ParsingError("System description must have compatible: " + std::string(System::compatible));
    if (cfg.basename.empty()) cfg.basename = "/";
  } catch (const nlohmann::json::type_error &e) {
    throw ParsingError("Failed to parse system description: " + std::string(e.what()));
  }
  return std::make_unique<System>(cfg);
}

void serialize_children(const DeviceTree *parent, const System *sys, nlohmann::json &obj) {
  nlohmann::json children = nlohmann::json::array();
  for (const auto &child : parent->children) {
    if (child->device->config().skip_serialize) continue;
    nlohmann::json child_obj;
    child->device->serializer()->serialize(child_obj, sys, child->device);
    serialize_children(child.get(), sys, child_obj);
    children.push_back(std::move(child_obj));
  }
  if (!children.empty()) obj["children"] = std::move(children);
}

void serialize_system(const System *sys, nlohmann::json &obj) {
  obj["compatible"] = sys->config().compatible;
  obj["basename"] = sys->config().basename;
  const auto dt = sys->root();
  serialize_children(dt, sys, obj);
}

namespace {
using Dir = FIFORegister::Direction;
struct MMIO {
  std::string name;
  Address address;
  std::optional<Dir> direction;
};
// Create a single-byte memory-mapped register at offset 0 of its own target.
// If direction is nullopt, construct the mmio as a StateRegister instead.
void make_mmio(System *sys, Device *bus, const std::string &name, std::optional<FIFORegister::Direction> direction) {
  if (direction)
    sys->make_device<FIFORegister>(
        bus, FIFORegister::Configuration{
                 {.basename = name, .compatible = FIFORegister::compatible}, 0, *direction, AddressSpan(0, 0)});
  else
    sys->make_device<StateRegister>(
        bus, StateRegister::Configuration{
                 {.basename = name, .compatible = StateRegister::compatible}, 0, AddressSpan(0, 0)});
}

// Writing pwrOff stops the clock.
pepp::IdealClock::Configuration make_standard_clock() {
  using E = pepp::ClockEnable;
  return pepp::IdealClock::Configuration{{.basename = "clk", .compatible = pepp::IdealClock::compatible},
                                         1000,
                                         E::Configuration{.source = "/bus/pwrOff", .mode = E::DisableOnWrite{}}};
}

// Map each MMIO register and cover the rest of ram_span with RAM. mmios must be sorted by address.
void map_ram_around(SimpleBus::Configuration &bus_cfg, AddressSpan ram_span, std::span<const MMIO> mmios) {
  using Mapping = SimpleBus::Configuration::Mapping;
  auto map_ram = [&](AddressSpan span) {
    bus_cfg.mappings.push_back(Mapping{.target = "ram", .source = {.span = span}, .target_offset = span.lower()});
  };
  Address cursor = ram_span.lower();
  for (const auto &mmio : mmios) {
    if (mmio.address > cursor) map_ram(AddressSpan(cursor, mmio.address - 1));
    bus_cfg.mappings.push_back(
        Mapping{.target = mmio.name, .source = {.span = AddressSpan(mmio.address, mmio.address)}, .target_offset = 0});
    cursor = mmio.address + 1;
  }
  if (cursor <= ram_span.upper()) map_ram(AddressSpan(cursor, ram_span.upper()));
}

// Build the bus, RAM, MMIO registers, and clock of a standard Pep machine.
// The system's single CPU must still be installed by the caller.
std::unique_ptr<System> create_standard_pep_board(AddressSpan ram_span, std::span<const MMIO> mmios) {
  auto sys = std::make_unique<System>();
  // Devices are identity-mapped so that their addresses match what the CPU sees.
  SimpleBus::Configuration bus_cfg{
      {.basename = "bus", .compatible = SimpleBus::compatible}, 0, AddressSpan(0x0000, 0xFFFF)};
  map_ram_around(bus_cfg, ram_span, mmios);
  auto bus = sys->make_device<SimpleBus>(bus_cfg);

  sys->make_device<Sparse>(bus,
                           Sparse::Configuration{{.basename = "ram", .compatible = Sparse::compatible}, 0, ram_span});

  for (const auto &mmio : mmios) make_mmio(sys.get(), bus, mmio.name, mmio.direction);
  // pwrOff is mandatory for Pep8..10. /8 and /9 do not create one automatically, because it it not a full memory-mapped
  // register on those arches. Ensure that it exists, creating it if not.
  if (std::ranges::none_of(mmios, [](const MMIO &mmio) { return mmio.name == "pwrOff"; }))
    make_mmio(sys.get(), bus, "pwrOff", std::nullopt);

  sys->make_device<pepp::IdealClock>(make_standard_clock());
  return sys;
}

// As above, but inserts memory-mapped registers at the correct locations.
std::unique_ptr<System> create_standard_pep_board(pep::ISA isa) {
  switch (isa) {
  case pep::ISA::Pep10: {
    const std::array<MMIO, 3> mmios{{{"charIn", 0xFFFD, Dir::Input},
                                     {"charOut", 0xFFFE, Dir::Output},
                                     {"pwrOff", 0xFFFF, std::nullopt}}};
    return create_standard_pep_board(AddressSpan(0x0000, 0xFFFC), mmios);
  }
  case pep::ISA::Pep9: {
    // charIn and charOut sit where the Computer Systems, 5th edition OS expects them.
    const std::array<MMIO, 2> mmios{{{"charIn", 0xFC15, Dir::Input}, {"charOut", 0xFC16, Dir::Output}}};
    return create_standard_pep_board(AddressSpan(0x0000, 0xFFFF), mmios);
  }
  default: throw std::logic_error("No standard system for " + std::string(pep::to_string(isa)));
  }
}

std::unique_ptr<System> create_standard_pep_isa_system(pep::ISA isa) {
  auto sys = create_standard_pep_board(isa);
  PepISA3CPU::Configuration cpu_cfg{{.basename = "cpu", .compatible = PepISA3CPU::compatible}, isa, "/bus", "/clk"};
  sys->make_device<PepISA3CPU>(cpu_cfg, sys.get());
  return sys;
}
} // namespace

std::unique_ptr<System> create_standard_pep10_system() { return create_standard_pep_isa_system(pep::ISA::Pep10); }

std::unique_ptr<System> create_standard_pep9_system() { return create_standard_pep_isa_system(pep::ISA::Pep9); }

std::unique_ptr<System> create_standard_pep_microcode_system(pep::ISA isa, u8 data_bus_bytes) {
  auto sys = create_standard_pep_board(isa);
  PepMicroCPU::Configuration cpu_cfg{
      {{.basename = "cpu", .compatible = PepMicroCPU::compatible}, isa, "/bus", "/clk"}, data_bus_bytes};
  sys->make_device<PepMicroCPU>(cpu_cfg, sys.get());
  return sys;
}

std::unique_ptr<System> create_standard_rv32_system() {
  // One-byte registers placed with 4-byte alignment.
  static constexpr Address MMIO_BASE = 0x80860000;
  const auto ram_span = AddressSpan(0x00000000, 0xFFFFFFFF);
  const std::array<MMIO, 3> mmios{{{"charIn", MMIO_BASE + 0, Dir::Input},
                                   {"charOut", MMIO_BASE + 4, Dir::Output},
                                   {"pwrOff", MMIO_BASE + 8, std::nullopt}}};

  auto sys = std::make_unique<System>();
  SimpleBus::Configuration bus_cfg{{.basename = "bus", .compatible = SimpleBus::compatible}, 0, ram_span};
  map_ram_around(bus_cfg, ram_span, mmios);
  auto bus = sys->make_device<SimpleBus>(bus_cfg);

  auto sc = Sparse::Configuration{{.basename = "ram", .compatible = Sparse::compatible}, 0, ram_span};
  sys->make_device<Sparse>(bus, std::move(sc));

  for (const auto &mmio : mmios) make_mmio(sys.get(), bus, mmio.name, mmio.direction);

  sys->make_device<pepp::IdealClock>(make_standard_clock());

  RV32CPU::Configuration cpu_cfg{{.basename = "cpu", .compatible = RV32CPU::compatible}, "/bus", "/clk"};
  sys->make_device<RV32CPU>(cpu_cfg, sys.get());
  return sys;
}

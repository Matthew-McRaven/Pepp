#pragma once
#include <algorithm>
#include <array>
#include <initializer_list>
#include <list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include "core/ds/string_compare.hpp"
#include "core/math/bitmanip/copy.hpp"
#include "core/sim/api/device.hpp"
#include "core/sim/api/memory.hpp"

// opt-in increment found by ADL. We need to ensure that this tag is visible before first use as a template argument,
// which is inside of the body of RegisterScan.
struct RegisterID;
consteval void allow_opaque_handle_increment(pepp::bts::OpaqueHandle<RegisterID, u16>);

// Corresponds to an AddressSpan in some Target.

// A class that acts a bit like the scanchain of a JTAG debugger, allowing named entries to be exposed
// Devices call expose(...) as part of initialize(...), registering locations which can be read and written by
// a debugger.
class RegisterScan {
public:
  struct Register {
    using ID = pepp::bts::OpaqueHandle<struct RegisterID, u16>;
    // Operations allowed on a register or field.
    enum class Access : u8 { None = 0, Read = 1 << 0, Write = 1 << 1 };
    // Describe reset behavior of this register and how it is updated over the duration of a simulation.
    enum class Kind : u8 {
      // Machine state that has a power-on value which must be restored on reset and changes (unpredictably) over time.
      // The Pep/10 accumulator or program counter are examples of such registers.
      State,
      // A monotonic accumulator that is additive across devices. For example, summing rd_bytes over every RAM is
      // meaningful. Its reset value must be 0, and it should be resetable at arbitrary times
      Count,
      // An instantaneous, non-additive measurement, in the OpenTelemetry sense of the word. The owning device is
      // responsible for updating it appropriately on step-forward and -backwards, potentially using the trace system.
      Gauge,
    };
    // Who can observe the register. A guest-readable cycle counter would be Count + Architectural, while an instruction
    // tally the simulator keeps for itself is Count + Internal.
    enum class Visibility : u8 {
      Architectural,      // Part of the ISA of the system.
      Microarchitectural, // A microarchitecture detail, but still part of the modeled implementation.
      // No instructions in the ISA directly touch the registers, so a guest program cannot read nor modify it directly.
      // That being said, Level::Guest reads/writes may still be permitted because a debugger is making modifications on
      // the user's behalf.
      Internal,
    };

    static constexpr auto ReadWrite =
        static_cast<Access>(static_cast<u8>(Access::Read) | static_cast<u8>(Access::Write));
    struct Field {
      // Starts from 1, not 0! 0 is a reserved value.
      using ID = pepp::bts::OpaqueHandle<struct FieldID, u16>;
      Access guest_access = ReadWrite;
      Access host_access = ReadWrite;
      u8 bit_offset = 0;
      u8 bit_width = 0;
      std::string name;
    };
    struct Reference {
      Register::ID reg;
      Register::Field::ID field;

      bool is_register() const { return !is_field(); }
      bool is_field() const { return field.value != 0; }
    };
    u8 byte_width; // Width in BYTES.
    // Separate guest access from host access. A debugger may need access to a register/counter (e.g., call_depth) that
    // should either be invisible to the guest or read-only.
    Access guest_access = ReadWrite;
    Access host_access = ReadWrite;
    // If true, the register's value will be correctly updated on step-backwards/undo, either by using an explict trace
    // or recomputing the value as necessary. If false, the register's value won't be restored on step-backwards and may
    // be incorrect for the remainder of the run. Micro/architecturally significant registers should be restored,
    // otherwise step-back will not be accurate. Internal registers used to derive execution statistics can
    // choose not to be restored, since they do not impact the correctness of the run.
    bool restore_on_step_back = true;
    Kind kind = Kind::State;
    Visibility visibility = Visibility::Architectural;
    Device::ID target;
    bits::Order order;
    std::string name;
    std::vector<Field> fields;
    // if Address, then fetch the target from a system, cast to Target* and call the appropirate method.
    // Otherwise read/write the pointer directly.
    using StorageLocation = std::variant<std::monostate, Address, i8 *, u8 *, i16 *, u16 *, i32 *, u32 *, i64 *, u64 *>;
    StorageLocation loc = std::monostate{};
  };
  using RegisterRef = Register::Reference;
  using Access = Register::Access;

  RegisterScan(System *sys) : _sys(sys) {}
  RegisterScan::Register::Reference expose(const Register &n);

  // Where does the access originate from? Both techincally come from within this process, but distinguishing simulated
  // traffic from the simulators' infrastructure's traffic is important. If the access is made on the machines behalf
  // (e.g., a debugger poking a register to display it), the access should be Guest. Trying to reset a VM to a
  // clean/default state or replaying a trace would be Host. The default is Guest, which is the least-permissive.
  enum class Level : u8 {
    Guest, // The system/device tree under test, and anything reaching into it on a user's behalf.
    Host,  // The simulator's infrastructure, like replaying a trace, resetting a device, restoring a checkpoint.
  };

  enum class Byteswap {
    Always,        // Always perform a byteswap, even when host/guest match.
    Never,         // Never perform a byteswap, even when host/guest mismatch.
    IfHostMismatch // If the register's order does not match the host order, byteswap in dest before returning.
  };

  void write(const RegisterRef &n, bits::span<const u8> src, Byteswap bswap = Byteswap::Never,
             Level level = Level::Guest);
  bits::Order read(const RegisterRef &n, bits::span<u8> dest, Byteswap bswap = Byteswap::Never,
                   Level level = Level::Guest);

  // Accept a name of the form "/device/name:register_name", ":register_name", or "registername". The part before the
  // colon will be interpreted as the name of the device scope. If empty or not present, the scope will be 0. If
  // present, but no such device exists, returns nullopt. Delegates to find(std::string_view, Device::ID).
  std::optional<RegisterRef> find(std::string_view name);
  // If id is non-0, match that device or any of its descendants. The device's own registers take precedence, so a
  // descendant which exposes the same name cannot hide them. If ID==0, match against all devices.
  std::optional<RegisterRef> find(std::string_view name, Device::ID scope);
  // Helper which returns the value of a register as an integral type
  template <std::integral I> I read(const RegisterRef &n, Level level = Level::Guest);
  // Helper which writes an integral value to a register.
  template <std::integral I> void write(const RegisterRef &n, I value, Level level = Level::Guest);
  // A reset rather than a write, so it goes in at Level::Host. Allows resetting things like retired instruction counter
  // which is not guest-writable.
  void clear(const RegisterRef &n);
  // Reset every exposed register of the given kind. Host-unwritable registers are skipped.
  std::size_t reset(std::initializer_list<Register::Kind> kinds);

  class Sample;
  // A class which holds a list of registers to sample where order matters. Useful for pre-selecting performance
  // counters you want to sample at regular intervals. This must not outlive its RegisterScan
  class Selection {
  public:
    // Create an empty selection with a null scan, which will prevent you from add()ing or sample()ing
    Selection();
    // Create an empty which supports add() and sample().
    explicit Selection(RegisterScan *scan);

    // Append one register to the selection, returning false if it was not appended to the selection. Reasons for
    // failure include:
    //   - this Selection has a nullptr RegisterScan*
    //   - the register is not exposed or has no storage
    //   - the register is not readable by the host
    //   - the register is a field, because of a TODO to implement the sub-byte masking
    //   - it is wider than 8 bytes, which a Sample's u64 would silently truncate
    bool add(RegisterRef ref);
    bool add(Register::ID reg) { return add(RegisterRef{reg, Register::Field::ID{0}}); }
    // Read every register in this Selection into a new Sample. Reads at Level::Host with BufferInternal access to avoid
    // perturbing the state of the machine.
    Sample sample() const;

    // Return an internal index of the register if it is selected and nullopt otherwise. Registers in Sample can be
    // accessed via this index.
    std::optional<std::size_t> index_of(RegisterRef ref) const;
    std::optional<std::size_t> index_of(Register::ID reg) const {
      return index_of(RegisterRef{reg, Register::Field::ID{0}});
    }
    // Request the value or delta for a single register. Returns nullopt is the register is not part of this selection,
    // throwing if Samples do not belong to selection.
    std::optional<u64> value_of(const Sample &s, RegisterRef ref) const;
    std::optional<u64> delta_of(const Sample &before, const Sample &after, RegisterRef ref) const;

    std::size_t size() const { return _regs.size(); }
    bool empty() const { return _regs.empty(); }
    std::span<const Register::ID> registers() const { return _regs; }
    // A hash over the inserted registers IDs in insertion order. Used to ensure that you don't diff samples belonging
    // to two different register selections.
    u64 hash() const { return _hash; }

  private:
    RegisterScan *_scan = nullptr;
    std::vector<Register::ID> _regs;
    // Carried alongside so a delta can subtract at each register's own width without consulting the scan.
    std::vector<u8> _widths;
    // Must be seeded properly in CTOR, but 0-initialized here to avoid pulling in a header for hashing.
    // Updated incrementally on each add().
    u64 _hash = 0;
  };

  // The values of a Selection's registers at one instant.
  class Sample {
  public:
    std::span<const u64> values() const { return _values; }
    std::size_t size() const { return _values.size(); }
    u64 hash() const { return _hash; }
    // Per-register change from this Sample to a later one, positionally aligned. Subtraction happens at each
    // register's own width, so a counter narrower than 64 bits that wrapped still reports its true delta. Throws if
    // the two did not come from the same Selection.
    std::vector<u64> delta_to(const Sample &after) const;

  private:
    // Selection is the only thing that builds one.
    friend class Selection;
    std::vector<u64> _values;
    std::vector<u8> _widths;
    u64 _hash = 0;
  };


  std::pair<Register *, Register::Field *> resolve(RegisterRef r);
  std::pair<const Register *, const Register::Field *> resolve(RegisterRef r) const;
  Register::Access access(RegisterRef r, Level level = Level::Guest) const;
  u8 bit_width(RegisterRef r) const;

private:
  bits::Order read(Register *, Register::Field *, bits::span<u8> dest, Byteswap bswap, Level level);
  // Fetch a register's bytes out of whatever backs it without checking for guest-read access permission.
  void load(Register *reg, bits::span<u8> out, Operation access);
  void write(Register *, Register::Field *, bits::span<const u8> src, Byteswap bswap, Level level);
  // What this register/field grants at `level`.
  static Access granted(const Register &reg, Level level);
  static Access granted(const Register::Field &field, Level level);
  Register::ID next_id();

  System *_sys;
  Register::ID next{static_cast<u16>(1)};
  std::unordered_map<Device::ID, std::list<Register::ID>> _exposed;
  // Store Registers in a unique_ptr to avoid invalidating pointers on re-hash.
  std::unordered_map<Register::ID, std::unique_ptr<Register>, pepp::bts::handle_hash<Register::ID>> _regs;
  // Group all registers by name so that find() can be O(# of registers with that name) which should be roughly O(1).
  std::unordered_multimap<std::string, RegisterRef, pepp::bts::cs_hash, pepp::bts::cs_eq> _by_name;
};

template <std::integral I> I RegisterScan::read(const RegisterRef &n, Level level) {
  auto p = resolve(n);
  if (!p.first) throw std::runtime_error("Register not found");
  // Read into a fixed-size buffer so that we know where the bytes will land before we convert to host order.
  // this avoids a posibility where we read the wrong "part" of a register and therefore return 0.
  const size_t width = std::min<size_t>(p.first->byte_width, sizeof(u64));
  std::array<u8, sizeof(u64)> buf{};
  const auto order = read(p.first, p.second, bits::span<u8>{buf.data(), width}, Byteswap::Never, level);
  return (I)bits::memcpy_endian<u64>(bits::span<const u8>{buf.data(), width}, order);
}

template <std::integral I> void RegisterScan::write(const RegisterRef &n, I value, Level level) {
  auto p = resolve(n);
  if (!p.first) throw std::runtime_error("Register not found");
  // Serialize into the register's own order up front, so the write path has nothing left to convert. This mirrors
  // read<I>, which pulls the bytes out raw with Byteswap::Never and converts to host order here.
  const size_t width = std::min<size_t>(p.first->byte_width, sizeof(u64));
  u64 raw = 0;
  auto buf = bits::span<u8>{reinterpret_cast<u8 *>(&raw), width};
  // Cast sign-extends according to the rules of I.
  bits::memcpy_endian(buf, p.first->order, (u64)value);
  write(p.first, p.second, buf, Byteswap::Never, level);
}

consteval void is_bitflags(RegisterScan::Register::Access);

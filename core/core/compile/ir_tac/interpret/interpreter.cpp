/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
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

#include "core/compile/ir_tac/interpret/interpreter.hpp"
#include <algorithm>
#include <array>
#include <deque>
#include <fmt/format.h>
#include <span>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>
#include "core/compile/ir_tac/arithmetic.hpp"
#include "core/compile/ir_tac/data_type.hpp"
#include "core/compile/ir_tac/interpret/memory.hpp"
#include "core/compile/ir_tac/names.hpp"
#include "core/compile/ir_tac/runtime_libcalls.hpp"
#include "core/compile/target/data_layout.hpp"
#include "core/math/bitmanip/copy.hpp"
#include "core/math/bitmanip/log2.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::tac {
namespace {

// Returns true if the caller and callee agree on how to pass a parameter or result.
bool are_abi_compatible(const AbiParam &caller, const Module &caller_module, const AbiParam &callee,
                        const Module &callee_module) noexcept {
  return caller.purpose == callee.purpose && bool(caller.aggregate) == bool(callee.aggregate) &&
         caller_module.types[caller.aggregate.value].layout == callee_module.types[callee.aggregate.value].layout;
}

// Returns the rank of a linkage. Among definitions of one name, the highest rank wins.
int rank_of(Linkage linkage) noexcept {
  if (linkage == Linkage::External) return 2;
  else if (linkage == Linkage::Common) return 1;
  return 0;
}

// A type neither Signed nor Unsigned needs no extension, so it counts as extended.
bool is_extended(DataType type, u64 value, const DataLayout &layout) noexcept {
  const auto extended = extended_value(type, value);
  return !extended || ((*extended ^ value) & mask_of(promoted_class(type, layout).value())) == 0;
}

// Returns true for an int and a pointer, the types of argc and argv (C23 5.1.2.2.1p1).
bool takes_argc_and_argv(const Signature &signature, const DataLayout &layout) {
  const auto int_type = data_type_of(integer_class(layout, IntKind::Int).value());
  return std::ranges::equal(signature.params, std::array{AbiParam{int_type}, AbiParam{pointer_type(layout)}});
}

struct Frame {
  const Module &module;
  const Function &fn;
  // Indexed by TmpID. Each value is masked to the temporary's class.
  std::vector<u64> tmps;
  // After a ret, the block that ran it.
  const Block *block;
  // The index in the block of the next instruction to execute. While a callee runs, the call is the one before it.
  std::size_t next_ins = 0;
  // Where the caller reads an aggregate result.
  u64 result_address = 0;
  // The address stored by vastart. 0 if the function is not variadic.
  u64 unnamed_arguments = 0;
  // Returning releases the memory allocated after this mark.
  u64 mark = 0;
  std::optional<u64> result;
};

// A function's entry in the table of addresses.
struct Callee {
  const Module *module;
  bts::StringID name;
  // Null for a declared function.
  const Function *fn;
};

class Interpreter {
public:
  Interpreter(std::span<const Module *const> modules, const RunLimits &limits)
      : _modules(modules), _layout(modules.front()->subtarget.layout), _limits(limits),
        _memory(_layout.byte_order, _layout.ptr_t.size), _pointer_mask(bits::mask(_layout.ptr_t.size)) {}

  // Allocate the globals and one address per function, then write the data items.
  std::expected<void, RunError> place_symbols();
  // Allocates argv's array, and returns the values of argc and argv.
  std::expected<std::array<u64, 2>, RunError> create_program_arguments();
  std::expected<std::optional<u64>, RunError> run(const Module &module, const Function &fn, std::span<const u64> args);
  u64 steps() const noexcept { return _steps; }

private:
  RunError fail(RunErrorCode code, const Frame &frame, std::string argument = {}) const {
    return RunError{code, &frame.fn, frame.block, &frame.module, std::move(argument)};
  }
  RunError fail(RunErrorCode code, const Frame &frame, const Module &module, bts::StringID symbol) const {
    return fail(code, frame, std::string(module.names.text(symbol)));
  }
  // Allocates bytes for the symbol, and records and returns their address.
  std::expected<u64, RunError> place(const Module &module, bts::StringID name, Linkage linkage, u64 size,
                                     u64 alignment);
  std::expected<void, RunError> place_function(const Module &module, bts::StringID name, Linkage linkage,
                                               const Function *fn);
  std::expected<void, RunError> write_data(const Module &module, const DataDefinition &data);
  // Returns the bits of a constant, or 0 for undef. A failure has no function or block.
  std::expected<u64, RunError> constant(const Module &module, const Con &con) const;
  std::expected<u64, RunError> value(const Frame &frame, Ref ref) const;
  // Returns the values of both operands, with 0 for a missing operand.
  std::expected<std::array<u64, 2>, RunError> operands(const Frame &frame, const Ins &ins) const;
  void assign(Frame &frame, Ref to, u64 value) const;
  std::expected<void, RunError> step(const Frame &frame);
  // Each byval argument is the address of the aggregate to copy.
  std::expected<void, RunError> push_frame(const Module &module, const Function &fn, std::span<const u64> args);
  // The callee's frame must be last in _frames.
  std::expected<void, RunError> copy_unnamed_arguments(const Frame &caller, const CallSite &site,
                                                       std::span<const u64> args);
  // Must follow a ret. Returns the result, and assigns it in the caller if the call has a destination.
  std::expected<std::optional<u64>, RunError> pop_frame();
  std::expected<void, RunError> execute(Frame &frame, const Ins &ins);
  std::expected<void, RunError> load(Frame &frame, const Ins &ins);
  // Pushes a frame for a defined callee, so the caller has no result until pop_frame().
  std::expected<void, RunError> execute_call(Frame &frame, const Ins &ins);
  // Returns the address of new zeroed bytes with the size and alignment of the type.
  std::expected<u64, RunError> allocate_aggregate(const Frame &frame, TypeID type);
  // Copies the aggregate into new bytes, and returns where the copy starts.
  std::expected<u64, RunError> copy_aggregate(const Frame &frame, TypeID type, u64 source);
  // Evaluates the operation replaced by a compiler-rt call, and fails for any other declared function.
  std::expected<void, RunError> call_runtime(Frame &frame, const Ins &ins, const Callee &callee,
                                             std::span<const u64> args);
  // Fails on too few arguments, a byval or aggregate mismatch, an unextended argument, or a used result from a callee
  // that returns none.
  std::expected<void, RunError> check_call(const Frame &frame, const CallSite &site, const Ins &ins,
                                           std::span<const u64> args, const Callee &callee) const;
  // Returns the next block, or null after a ret.
  std::expected<const Block *, RunError> execute_terminator(Frame &frame);
  // Assigns a successor's arguments to its block's parameters, and returns the block.
  std::expected<const Block *, RunError> enter(Frame &frame, const BlockCall &successor);

  std::span<const Module *const> _modules;
  // The layout of every module.
  const DataLayout &_layout;
  RunLimits _limits;
  Memory _memory;
  u64 _pointer_mask;
  u64 _steps = 0;
  // The running function's frame is last. A deque keeps the caller's frame in place when a call pushes another.
  std::deque<Frame> _frames;
  // For each module, the address of each symbol visible to it, indexed by StringID::value.
  std::unordered_map<const Module *, std::vector<std::optional<u64>>> _addresses;
  // Keyed by address.
  std::unordered_map<u64, Callee> _functions;
};

std::expected<u64, RunError> Interpreter::place(const Module &module, bts::StringID name, Linkage linkage, u64 size,
                                                u64 alignment) {
  const auto address = _memory.allocate(size, alignment);
  if (!address) return std::unexpected(RunError{.code = RunErrorCode::OutOfMemory});
  // A module's internal symbol wins over a chosen definition of its name, whichever is placed first.
  if (linkage == Linkage::Internal) _addresses.at(&module)[name.value] = *address;
  else
    for (const Module *other : _modules)
      if (const auto id = other->names.find(module.names.text(name))) {
        auto &other_address = _addresses.at(other)[id.value];
        if (!other_address) other_address = *address;
      }
  return *address;
}

// Each function takes one byte, so its address differs from every other symbol's.
std::expected<void, RunError> Interpreter::place_function(const Module &module, bts::StringID name, Linkage linkage,
                                                          const Function *fn) {
  return place(module, name, linkage, 1, 1).transform([&](u64 address) {
    _functions[address] = Callee{&module, name, fn};
  });
}

std::expected<void, RunError> Interpreter::place_symbols() {
  // StringIDs start at 1.
  for (const Module *module : _modules) _addresses[module].resize(module->names.size() + 1);
  // The definition chosen for each non-internal name. The first module wins a tie.
  std::unordered_map<std::string_view, std::pair<Linkage, const Module *>> chosen;
  const auto choose = [&](const Module &module, bts::StringID name, Linkage linkage) {
    if (linkage == Linkage::Internal) return;
    const auto [it, added] = chosen.try_emplace(module.names.text(name), linkage, &module);
    if (!added && rank_of(linkage) > rank_of(it->second.first)) it->second = {linkage, &module};
  };
  for (const Module *module : _modules) {
    for (const DataDefinition &data : module->data) choose(*module, data.name, data.linkage);
    for (const auto &fn : module->functions) choose(*module, fn->name, fn->linkage);
  }
  const auto is_chosen = [&](const Module &module, bts::StringID name, Linkage linkage) {
    return linkage == Linkage::Internal || chosen.at(module.names.text(name)).second == &module;
  };

  for (const Module *module : _modules)
    for (const DataDefinition &data : module->data) {
      if (!is_chosen(*module, data.name, data.linkage)) continue;
      const u64 size = object_size(data, *module);
      if (const auto placed = place(*module, data.name, data.linkage, size, data.alignment); !placed)
        return std::unexpected(placed.error());
    }
  for (const Module *module : _modules)
    for (const auto &fn : module->functions) {
      if (!is_chosen(*module, fn->name, fn->linkage)) continue;
      if (const auto placed = place_function(*module, fn->name, fn->linkage, fn.get()); !placed) return placed;
    }
  for (const Module *module : _modules)
    for (const Declaration &declaration : module->declarations) {
      // Skip a name already placed by a non-internal definition or an earlier declaration.
      if (_addresses.at(module)[declaration.name.value]) continue;
      const auto placed = place_function(*module, declaration.name, Linkage::External, nullptr);
      if (!placed) return placed;
    }
  for (const Module *module : _modules)
    for (const DataDefinition &data : module->data) {
      if (!is_chosen(*module, data.name, data.linkage)) continue;
      if (const auto written = write_data(*module, data); !written) return written;
    }
  return {};
}

std::expected<void, RunError> Interpreter::write_data(const Module &module, const DataDefinition &data) {
  u64 address = _addresses.at(&module)[data.name.value].value();
  for (const DataItem &item : data.items) {
    const u64 size = item_size(item, module);
    const auto bytes = _memory.bytes(address, size);
    if (!bytes) throw std::logic_error("Interpreter: a data item lies outside its definition");
    if (const auto *value = std::get_if<DataValue>(&item)) {
      const auto raw = constant(module, value->value);
      if (!raw) return std::unexpected(raw.error());
      bits::memcpy_endian(*bytes, _layout.byte_order, *raw);
    } else if (const auto *string = std::get_if<DataString>(&item)) {
      std::ranges::copy(module.names.text(string->bytes), bytes->begin());
    }
    address += size;
  }
  return {};
}

std::expected<u64, RunError> Interpreter::constant(const Module &module, const Con &con) const {
  if (const auto *number = std::get_if<i64>(&con.value)) return static_cast<u64>(*number);
  else if (const auto *address = std::get_if<SymbolAddress>(&con.value)) {
    const auto base_address = _addresses.at(&module)[address->symbol.value];
    if (!base_address) {
      const auto name = module.names.text(address->symbol);
      return std::unexpected(RunError{.code = RunErrorCode::UndefinedSymbol, .argument = std::string(name)});
    }
    return (*base_address + static_cast<u64>(address->offset)) & _pointer_mask;
  } else if (const auto bits = float_bits(con)) return *bits;
  return 0;
}

std::expected<u64, RunError> Interpreter::value(const Frame &frame, Ref ref) const {
  if (ref.kind == RefKind::Tmp) return frame.tmps[ref.index];
  return constant(frame.module, frame.fn.cons[ref.index]).transform_error([&](RunError error) {
    return fail(error.code, frame, std::move(error.argument));
  });
}

std::expected<std::array<u64, 2>, RunError> Interpreter::operands(const Frame &frame, const Ins &ins) const {
  std::array<u64, 2> values{};
  for (std::size_t i = 0; i < values.size(); ++i) {
    if (ins.args[i]) {
      const auto read = value(frame, ins.args[i]);
      if (!read) return std::unexpected(read.error());
      values[i] = *read;
    }
  }
  return values;
}

void Interpreter::assign(Frame &frame, Ref to, u64 value) const {
  frame.tmps[to.index] = value & mask_of(frame.fn.tmps[to.index].cls);
}

std::expected<void, RunError> Interpreter::step(const Frame &frame) {
  if (++_steps > _limits.steps) return std::unexpected(fail(RunErrorCode::StepLimit, frame));
  return {};
}

// An argc of 1 needs an empty argv[0] if the program's name is unavailable (C23 5.1.2.2.1p2). A freestanding
// implementation may choose other values (5.1.2.1p1). crt1.pep passes the same ones.
std::expected<std::array<u64, 2>, RunError> Interpreter::create_program_arguments() {
  const u8 pointer_size = _layout.ptr_t.size;
  // allocate() zeroes the bytes, so argv[1] and the empty name after it need no write.
  const u64 name_offset = 2 * pointer_size;
  return _memory.allocate(name_offset + 1, _layout.ptr_t.align)
      .and_then([&](u64 argv) {
        return _memory.write(argv, pointer_size, argv + name_offset).transform([&] {
          return std::array<u64, 2>{1, argv};
        });
      })
      .transform_error([](RunErrorCode code) { return RunError{.code = code}; });
}

std::expected<std::optional<u64>, RunError> Interpreter::run(const Module &module, const Function &fn,
                                                             std::span<const u64> args) {
  if (const auto pushed = push_frame(module, fn, args); !pushed) return std::unexpected(pushed.error());
  std::optional<u64> result;
  while (!_frames.empty()) {
    Frame &frame = _frames.back();
    const auto &ins = frame.block->ins;
    if (frame.next_ins < ins.size()) {
      if (const auto executed = execute(frame, ins[frame.next_ins++]); !executed)
        return std::unexpected(executed.error());
    } else if (const auto next = execute_terminator(frame); !next) return std::unexpected(next.error());
    else if (*next) {
      frame.block = *next;
      frame.next_ins = 0;
    } else {
      const auto returned = pop_frame();
      if (!returned) return std::unexpected(returned.error());
      result = *returned;
    }
  }
  return result;
}

std::expected<void, RunError> Interpreter::push_frame(const Module &module, const Function &fn,
                                                      std::span<const u64> args) {
  Frame &frame = _frames.emplace_back(
      Frame{.module = module, .fn = fn, .tmps = std::vector<u64>(fn.tmps.size()), .block = fn.entry()});
  if (_frames.size() - 1 > _limits.call_depth) return std::unexpected(fail(RunErrorCode::CallDepth, frame));
  // Allocate an aggregate result before taking the mark, because the caller reads it after release(). It lasts until
  // the caller returns, as an alloc does.
  if (const TypeID result_type = fn.signature.result.aggregate) {
    const auto address = allocate_aggregate(frame, result_type);
    if (!address) return std::unexpected(address.error());
    frame.result_address = *address;
  }
  frame.mark = _memory.mark();
  const auto &params = frame.block->params;
  for (std::size_t i = 0; i < params.size() && i < args.size(); ++i) {
    const AbiParam &param = fn.signature.params[i];
    const auto arg =
        param.is_byval() ? copy_aggregate(frame, param.aggregate, args[i]) : std::expected<u64, RunError>{args[i]};
    if (!arg) return std::unexpected(arg.error());
    assign(frame, Ref::tmp(params[i]), *arg);
  }
  return {};
}

std::expected<void, RunError> Interpreter::copy_unnamed_arguments(const Frame &caller, const CallSite &site,
                                                                  std::span<const u64> args) {
  Frame &callee = _frames.back();
  const u32 slot_size = _layout.ptr_t.size;
  const auto memory_error = [&](RunErrorCode code) { return fail(code, callee); };
  // Allocate the copies first, since the arguments must be consecutive.
  std::vector<u64> addresses(args.size());
  for (std::size_t i = callee.fn.signature.params.size(); i < args.size(); ++i)
    if (const AbiParam &param = site.signature.params[i];
        _layout.passes_by_reference(argument_layout(param, caller.module))) {
      const auto copy = copy_aggregate(caller, param.aggregate, args[i]);
      if (!copy) return std::unexpected(copy.error());
      addresses[i] = *copy;
    }
  const auto start = _memory.allocate(0, slot_size).transform_error(memory_error);
  if (!start) return std::unexpected(start.error());
  callee.unnamed_arguments = *start;
  for (std::size_t i = callee.fn.signature.params.size(); i < args.size(); ++i) {
    const bool by_reference = addresses[i] != 0;
    const ObjectLayout argument =
        by_reference ? ObjectLayout{slot_size, slot_size} : argument_layout(site.signature.params[i], caller.module);
    // Consecutive allocations leave only alignment padding between them, as vastart requires.
    const auto address = _memory.allocate(bits::align_up(argument.size, slot_size), std::max(argument.align, slot_size))
                             .transform_error(memory_error);
    if (!address) return std::unexpected(address.error());
    const auto copied =
        site.signature.params[i].is_byval() && !by_reference
            ? _memory.copy(args[i], *address, argument.size)
            : _memory.write(*address, static_cast<u8>(argument.size), by_reference ? addresses[i] : args[i]);
    if (!copied) return std::unexpected(memory_error(copied.error()));
  }
  return {};
}

std::expected<std::optional<u64>, RunError> Interpreter::pop_frame() {
  const Frame callee = std::move(_frames.back());
  _frames.pop_back();
  std::optional<u64> result = callee.result;
  if (const TypeID result_type = callee.fn.signature.result.aggregate) {
    const u64 size = callee.module.types[result_type.value].layout.size;
    const auto copied = _memory.copy(callee.result.value_or(0), callee.result_address, size);
    if (!copied) return std::unexpected(fail(copied.error(), callee));
    result = callee.result_address;
  }
  _memory.release(callee.mark);
  if (_frames.empty()) return result;

  Frame &caller = _frames.back();
  const Ins &call = caller.block->ins[caller.next_ins - 1];
  if (!call.to) return result;
  const u64 value = result.value_or(0);
  // execute_terminator() checks the result against the callee's type, which may differ from the call site's.
  if (!is_extended(call_site(caller.fn, call).signature.result.type, value, _layout))
    return std::unexpected(fail(RunErrorCode::UnextendedValue, caller, callee.module, callee.fn.name));
  assign(caller, call.to, value);
  return result;
}

std::expected<u64, RunError> Interpreter::allocate_aggregate(const Frame &frame, TypeID type) {
  const ObjectLayout &layout = frame.module.types[type.value].layout;
  return _memory.allocate(layout.size, layout.align).transform_error([&](RunErrorCode code) {
    return fail(code, frame);
  });
}

std::expected<u64, RunError> Interpreter::copy_aggregate(const Frame &frame, TypeID type, u64 source) {
  const auto destination = allocate_aggregate(frame, type);
  if (!destination) return destination;
  return _memory.copy(source, *destination, frame.module.types[type.value].layout.size)
      .transform([&] { return *destination; })
      .transform_error([&](RunErrorCode code) { return fail(code, frame); });
}

std::expected<void, RunError> Interpreter::execute(Frame &frame, const Ins &ins) {
  if (ins.op.opcode == Opcode::Nop) return {};
  else if (const auto stepped = step(frame); !stepped) return stepped;
  else if (ins.op.opcode == Opcode::Call) return execute_call(frame, ins);
  else if (ins.op.opcode == Opcode::Load) return load(frame, ins);
  else if (ins.op.opcode == Opcode::Vaarg)
    return std::unexpected(fail(RunErrorCode::Unsupported, frame, std::string(opcode_info(ins.op.opcode).name)));
  const auto args = operands(frame, ins);
  if (!args) return std::unexpected(args.error());
  const auto [lhs, rhs] = *args;
  const auto memory_error = [&](RunErrorCode code) { return fail(code, frame); };
  switch (ins.op.opcode) {
  case Opcode::Store: return _memory.write(rhs, load_store_size(ins), lhs).transform_error(memory_error);
  case Opcode::Vastart:
    return _memory.write(lhs, _layout.ptr_t.size, frame.unnamed_arguments).transform_error(memory_error);
  case Opcode::Blit: return _memory.copy(lhs, rhs, ins.op.size()).transform_error(memory_error);
  case Opcode::Alloc:
    return _memory.allocate(lhs, ins.op.alignment())
        .transform([&](u64 address) { assign(frame, ins.to, address); })
        .transform_error(memory_error);
  default:
    return evaluate(ins.op, ins.cls, lhs, rhs)
        .transform([&](u64 result) { assign(frame, ins.to, result); })
        .transform_error([&](RunErrorCode code) {
          if (code != RunErrorCode::Unsupported) return fail(code, frame);
          return fail(code, frame, fmt::format("floating-point {}", opcode_info(ins.op.opcode).name));
        });
  }
}

std::expected<void, RunError> Interpreter::load(Frame &frame, const Ins &ins) {
  const auto address = value(frame, ins.args[0]);
  if (!address) return std::unexpected(address.error());
  const DataType type = ins.op.type();
  const u8 size = load_store_size(ins);
  return _memory.read(*address, size)
      .transform([&](u64 raw) { assign(frame, ins.to, extended_value(type, raw).value_or(raw)); })
      .transform_error([&](RunErrorCode code) { return fail(code, frame); });
}

std::expected<void, RunError> Interpreter::execute_call(Frame &frame, const Ins &ins) {
  const CallSite &site = call_site(frame.fn, ins);
  const auto target = value(frame, ins.args[0]);
  if (!target) return std::unexpected(target.error());
  const auto callee = _functions.find(*target);
  if (callee == _functions.end()) return std::unexpected(fail(RunErrorCode::NotAFunction, frame));

  std::vector<u64> args;
  args.reserve(site.args.size());
  for (const Ref arg : site.args) {
    const auto read = value(frame, arg);
    if (!read) return std::unexpected(read.error());
    args.push_back(*read);
  }
  if (!callee->second.fn) return call_runtime(frame, ins, callee->second, args);
  else if (const auto checked = check_call(frame, site, ins, args, callee->second); !checked) return checked;
  const auto pushed = push_frame(*callee->second.module, *callee->second.fn, args);
  if (!pushed || !callee->second.fn->signature.variadic) return pushed;
  return copy_unnamed_arguments(frame, site, args);
}

std::expected<void, RunError> Interpreter::call_runtime(Frame &frame, const Ins &ins, const Callee &callee,
                                                       std::span<const u64> args) {
  const auto name = std::string(callee.module->names.text(callee.name));
  const auto operation = find_libcall_operation(name);
  if (!operation) return std::unexpected(fail(RunErrorCode::UndefinedSymbol, frame, name));
  else if (args.size() != 2) return std::unexpected(fail(RunErrorCode::CallMismatch, frame, name));
  const auto result = evaluate(Operation{operation->opcode}, operation->cls, args[0], args[1]);
  if (!result) return std::unexpected(fail(result.error(), frame));
  if (ins.to) assign(frame, ins.to, *result);
  return {};
}

std::expected<void, RunError> Interpreter::check_call(const Frame &frame, const CallSite &site, const Ins &ins,
                                                      std::span<const u64> args, const Callee &callee) const {
  const Signature &signature = callee.fn->signature;
  const auto &site_params = site.signature.params;
  const auto agrees = [&](const AbiParam &caller, const AbiParam &param) {
    return are_abi_compatible(caller, frame.module, param, *callee.module);
  };
  if (site.args.size() < signature.params.size() || site_params.size() < signature.params.size() ||
      (ins.to && signature.result.type.bits == 0) || !agrees(site.signature.result, signature.result) ||
      !std::ranges::equal(site_params.first(signature.params.size()), signature.params, agrees))
    return std::unexpected(fail(RunErrorCode::CallMismatch, frame, *callee.module, callee.name));
  for (std::size_t i = 0; i < signature.params.size(); ++i)
    if (!is_extended(signature.params[i].type, args[i], _layout))
      return std::unexpected(fail(RunErrorCode::UnextendedValue, frame, *callee.module, callee.name));
  return {};
}

std::expected<const Block *, RunError> Interpreter::execute_terminator(Frame &frame) {
  if (const auto stepped = step(frame); !stepped) return std::unexpected(stepped.error());
  const Terminator &terminator = frame.block->terminator;
  const auto arg = terminator.arg ? value(frame, terminator.arg) : std::expected<u64, RunError>{0};
  if (!arg) return std::unexpected(arg.error());
  switch (terminator.op) {
  case TerminatorOp::Ret:
    if (terminator.arg) {
      const DataType type = frame.fn.signature.result.type;
      frame.result = *arg & mask_of(promoted_class(type, _layout).value());
      if (!is_extended(type, *frame.result, _layout))
        return std::unexpected(fail(RunErrorCode::UnextendedValue, frame, frame.module, frame.fn.name));
    }
    return nullptr;
  case TerminatorOp::Jump: return enter(frame, terminator.successors[0]);
  case TerminatorOp::Brif:
    if (terminator.has_comparison()) {
      const Ins compare = terminator.comparison_ins();
      const auto args = operands(frame, compare);
      if (!args) return std::unexpected(args.error());
      const auto holds = evaluate(compare.op, compare.cls, (*args)[0], (*args)[1]);
      if (!holds)
        return std::unexpected(
            fail(holds.error(), frame, fmt::format("floating-point {}", opcode_info(compare.op.opcode).name)));
      return enter(frame, terminator.successors[*holds ? 0 : 1]);
    }
    [[fallthrough]];
  case TerminatorOp::Switch: return enter(frame, taken_successor(terminator, *arg, class_of(frame.fn, terminator.arg)));
  case TerminatorOp::Trap: return std::unexpected(fail(RunErrorCode::Trap, frame));
  case TerminatorOp::None: break;
  }
  throw std::logic_error("Interpreter: a block has no terminator");
}

std::expected<const Block *, RunError> Interpreter::enter(Frame &frame, const BlockCall &successor) {
  // Read every argument before assigning any, since an argument may read a parameter of the successor.
  std::vector<u64> args;
  args.reserve(successor.args.size());
  for (const Ref arg : successor.args) {
    const auto read = value(frame, arg);
    if (!read) return std::unexpected(read.error());
    args.push_back(*read);
  }
  for (std::size_t i = 0; i < args.size(); ++i) assign(frame, Ref::tmp(successor.block->params[i]), args[i]);
  return successor.block;
}

std::string message(const RunError &error) {
  switch (error.code) {
  case RunErrorCode::NoEntry: return fmt::format("no function @{}", error.argument);
  case RunErrorCode::EntryHasParameters: return fmt::format("@{} takes parameters", error.argument);
  case RunErrorCode::DivisionByZero: return "division by zero";
  case RunErrorCode::ShiftOutOfRange: return "a shift count of at least the width of the class";
  case RunErrorCode::OutOfBounds: return "an access outside the program's memory";
  case RunErrorCode::OverlappingCopy: return "a copy between partly overlapping regions";
  case RunErrorCode::OutOfMemory: return "an allocation exceeds the program's memory";
  case RunErrorCode::StepLimit: return "the run exceeds the step limit";
  case RunErrorCode::CallDepth: return "calls nest deeper than the limit";
  case RunErrorCode::Trap: return "trap";
  case RunErrorCode::UndefinedSymbol: return fmt::format("@{} has no definition", error.argument);
  case RunErrorCode::NotAFunction: return "a call to an address without a function";
  case RunErrorCode::CallMismatch:
    return fmt::format("a call that disagrees with the signature of @{}", error.argument);
  case RunErrorCode::UnextendedValue:
    return fmt::format("a narrow argument or result of @{} is not sign- or zero-extended", error.argument);
  case RunErrorCode::Unsupported: return fmt::format("the interpreter does not support {}", error.argument);
  }
  throw std::logic_error("message: unknown RunErrorCode");
}

} // namespace

std::string to_string(const RunError &error) {
  if (!error.fn) return message(error);
  NameState names(*error.fn, *error.module);
  const auto block = error.block ? fmt::format(" ^{}", names.block(error.block)) : std::string{};
  return fmt::format("@{}{}: {}", error.module->names.text(error.fn->name), block, message(error));
}

std::expected<RunResult, RunError> run(const Module &module, std::string_view entry, const RunLimits &limits) {
  const Module *const modules[] = {&module};
  return run(modules, entry, limits);
}

std::expected<RunResult, RunError> run(std::span<const Module *const> modules, std::string_view entry,
                                       const RunLimits &limits) {
  const Module &module = *modules.front();
  const auto found =
      std::ranges::find_if(module.functions, [&](const auto &fn) { return module.names.text(fn->name) == entry; });
  if (found == module.functions.end())
    return std::unexpected(RunError{.code = RunErrorCode::NoEntry, .argument = std::string(entry)});
  const auto machine_module =
      std::ranges::find_if(modules, [](const Module *used) { return is_machine_form(used->form); });
  if (machine_module != modules.end())
    return std::unexpected(RunError{.code = RunErrorCode::Unsupported,
                                    .argument = fmt::format("form {}", to_string((*machine_module)->form))});
  const Function &fn = **found;
  const bool has_parameters = !fn.signature.params.empty();
  if (has_parameters && !(entry == "main" && takes_argc_and_argv(fn.signature, module.subtarget.layout)))
    return std::unexpected(RunError{.code = RunErrorCode::EntryHasParameters, .argument = std::string(entry)});
  else if (fn.signature.result.aggregate)
    return std::unexpected(
        RunError{.code = RunErrorCode::Unsupported, .argument = "an aggregate result from the entry function"});

  Interpreter interpreter(modules, limits);
  if (const auto placed = interpreter.place_symbols(); !placed) return std::unexpected(placed.error());
  std::array<u64, 2> args{};
  if (has_parameters) {
    const auto created = interpreter.create_program_arguments();
    if (!created) return std::unexpected(created.error());
    args = *created;
  }
  const auto cls = promoted_class(fn.signature.result.type, module.subtarget.layout);
  return interpreter.run(module, fn, args).transform([&](std::optional<u64> result) {
    RunResult ret{.value = std::nullopt, .steps = interpreter.steps()};
    if (result && cls) ret.value = sign_extend(*result, *cls);
    return ret;
  });
}

} // namespace pepp::tc::tac

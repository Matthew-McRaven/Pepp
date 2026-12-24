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

#include "core/compile/ir_ssa/interpret/interpreter.hpp"
#include <algorithm>
#include <array>
#include <fmt/format.h>
#include <span>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/data_type.hpp"
#include "core/compile/ir_ssa/interpret/arithmetic.hpp"
#include "core/compile/ir_ssa/interpret/memory.hpp"
#include "core/compile/ir_ssa/names.hpp"
#include "core/compile/ir_ssa/transforms/libcalls.hpp"
#include "core/compile/ir_ssa/transforms/wide_integers.hpp"
#include "core/langs/c/data_layout.hpp"
#include "core/math/bitmanip/copy.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::ssa {
namespace {

// Returns the integer formed by the words, high word first.
u64 join_words(std::span<const u64> words) {
  u64 value = 0;
  for (const u64 word : words) value = value << 8 * word_bytes | (word & bits::mask(word_bytes));
  return value;
}

// Returns the number of bytes occupied by a data item.
u64 item_size(const DataItem &item, const Module &module) {
  if (const auto *value = std::get_if<DataValue>(&item)) return value->type.bits / 8;
  else if (const auto *zeros = std::get_if<DataZeros>(&item)) return zeros->count;
  return module.names.text(std::get<DataString>(item).bytes).size();
}

// Returns true if the caller and callee disagree on whether a parameter or result passes an aggregate, or on its type.
bool passes_differently(const AbiParam &caller, const AbiParam &callee) noexcept {
  return caller.purpose != callee.purpose || caller.aggregate != callee.aggregate;
}

// Returns true if extension from the data type leaves the bits of the value's class unchanged. Also returns true for a
// type that is neither Signed nor Unsigned.
bool is_extended(DataType type, u64 value, const c::DataLayout &layout) noexcept {
  const auto extended = extended_value(type, value);
  return !extended || ((*extended ^ value) & mask_of(promoted_class(type, layout).value())) == 0;
}

struct Frame {
  const Function &fn;
  // Indexed by TmpID. Each value is masked to the temporary's class.
  std::vector<u64> tmps;
  // After a ret, the block that ran it.
  const Block *block;
  u32 depth;
  std::optional<u64> result;
};

// A function's entry in the table of addresses.
struct Callee {
  bts::StringID name;
  // Null for a declared function.
  const Function *fn;
};

class Interpreter {
public:
  Interpreter(const Module &module, const RunLimits &limits)
      : _module(module), _limits(limits), _memory(c::byte_order_of(module.layout), module.layout.ptr_t.size),
        _pointer_mask(bits::mask(module.layout.ptr_t.size)) {}

  // Allocate the globals and one address per function, then write the data items.
  std::expected<void, RunError> place_symbols();
  std::expected<std::optional<u64>, RunError> call(const Function &fn, std::span<const u64> args, u32 depth);
  u64 steps() const noexcept { return _steps; }

private:
  RunError fail(RunErrorCode code, const Frame &frame, std::string argument = {}) const {
    return RunError{code, &frame.fn, frame.block, std::move(argument)};
  }
  RunError fail(RunErrorCode code, const Frame &frame, bts::StringID symbol) const {
    return fail(code, frame, std::string(_module.names.text(symbol)));
  }
  // Allocates bytes for the symbol, and records and returns their address.
  std::expected<u64, RunError> place(bts::StringID name, u64 size, u64 alignment);
  std::expected<void, RunError> place_function(bts::StringID name, const Function *fn);
  std::expected<void, RunError> write_data(const DataDefinition &data);
  // Returns the bits of a constant, or 0 for undef. A failure has no function or block.
  std::expected<u64, RunError> constant(const Con &con) const;
  std::expected<u64, RunError> value(const Frame &frame, Ref ref) const;
  // Returns the values of both operands, with 0 for a missing operand.
  std::expected<std::array<u64, 2>, RunError> operands(const Frame &frame, const Ins &ins) const;
  void assign(Frame &frame, Ref to, u64 value) const;
  // Writes the words of the value at the address, high word first.
  std::expected<void, RunError> write_words(const Frame &frame, u64 address, u64 value, u8 words);
  std::expected<void, RunError> step(const Frame &frame);
  std::expected<void, RunError> execute(Frame &frame, const Ins &ins);
  std::expected<void, RunError> load(Frame &frame, const Ins &ins);
  std::expected<void, RunError> execute_call(Frame &frame, const Ins &ins);
  // Returns the address of new zeroed bytes with the size and alignment of the type.
  std::expected<u64, RunError> allocate_aggregate(const Frame &frame, TypeID type);
  // Copies the aggregate into new bytes, and returns where the copy starts.
  std::expected<u64, RunError> copy_aggregate(const Frame &frame, TypeID type, u64 source);
  // Evaluates the operation replaced by a compiler-rt call, and fails for any other declared function. After
  // expand_wide_integers(), a call for a wide operation passes a pointer to a result slot and then each operand's
  // words, but a shift count stays one int.
  std::expected<void, RunError> call_runtime(Frame &frame, const Ins &ins, const Callee &callee,
                                             std::span<const u64> args);
  // Fails if the call site passes too few arguments, disagrees on a byval or aggregate type, takes a result the callee
  // does not return, or does not extend an argument as the callee's parameter type requires.
  std::expected<void, RunError> check_call(const Frame &frame, const CallSite &site, const Ins &ins,
                                           std::span<const u64> args, const Callee &callee) const;
  // Returns the next block, or null after a ret.
  std::expected<const Block *, RunError> jump(Frame &frame);
  // Assigns the arguments of a jump to its target's parameters, and returns the target.
  std::expected<const Block *, RunError> enter(Frame &frame, const BlockCall &target);

  const Module &_module;
  RunLimits _limits;
  Memory _memory;
  u64 _pointer_mask;
  u64 _steps = 0;
  // Keyed by StringID::value.
  std::unordered_map<u32, u64> _addresses;
  // Keyed by address.
  std::unordered_map<u64, Callee> _functions;
};

std::expected<u64, RunError> Interpreter::place(bts::StringID name, u64 size, u64 alignment) {
  const auto address = _memory.allocate(size, alignment);
  if (!address) return std::unexpected(RunError{.code = RunErrorCode::OutOfMemory});
  _addresses[name.value] = *address;
  return *address;
}

// Each function takes one byte, so its address differs from every other symbol's.
std::expected<void, RunError> Interpreter::place_function(bts::StringID name, const Function *fn) {
  return place(name, 1, 1).transform([&](u64 address) { _functions[address] = Callee{name, fn}; });
}

std::expected<void, RunError> Interpreter::place_symbols() {
  for (const DataDefinition &data : _module.data) {
    u64 size = 0;
    for (const DataItem &item : data.items) size += item_size(item, _module);
    if (const auto placed = place(data.name, size, data.alignment); !placed) return std::unexpected(placed.error());
  }
  for (const auto &fn : _module.functions)
    if (const auto placed = place_function(fn->name, fn.get()); !placed) return placed;
  for (const Declaration &declaration : _module.declarations)
    if (const auto placed = place_function(declaration.name, nullptr); !placed) return placed;
  for (const DataDefinition &data : _module.data)
    if (const auto written = write_data(data); !written) return written;
  return {};
}

std::expected<void, RunError> Interpreter::write_data(const DataDefinition &data) {
  u64 address = _addresses.at(data.name.value);
  for (const DataItem &item : data.items) {
    const u64 size = item_size(item, _module);
    const auto bytes = _memory.bytes(address, size);
    if (!bytes) throw std::logic_error("Interpreter: a data item lies outside its definition");
    if (const auto *value = std::get_if<DataValue>(&item)) {
      const auto raw = constant(value->value);
      if (!raw) return std::unexpected(raw.error());
      bits::memcpy_endian(*bytes, c::byte_order_of(_module.layout), *raw);
    } else if (const auto *string = std::get_if<DataString>(&item)) {
      std::ranges::copy(_module.names.text(string->bytes), bytes->begin());
    }
    address += size;
  }
  return {};
}

std::expected<u64, RunError> Interpreter::constant(const Con &con) const {
  if (const auto *number = std::get_if<i64>(&con.value)) return static_cast<u64>(*number);
  else if (const auto *address = std::get_if<SymbolAddress>(&con.value)) {
    const auto found = _addresses.find(address->symbol.value);
    if (found == _addresses.end()) {
      const auto name = _module.names.text(address->symbol);
      return std::unexpected(RunError{.code = RunErrorCode::UndefinedSymbol, .argument = std::string(name)});
    }
    return (found->second + static_cast<u64>(address->offset)) & _pointer_mask;
  } else if (const auto bits = float_bits(con)) return *bits;
  return 0;
}

std::expected<u64, RunError> Interpreter::value(const Frame &frame, Ref ref) const {
  if (ref.kind == RefKind::Tmp) return frame.tmps[ref.index];
  return constant(frame.fn.cons[ref.index]).transform_error([&](RunError error) {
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

std::expected<std::optional<u64>, RunError> Interpreter::call(const Function &fn, std::span<const u64> args,
                                                             u32 depth) {
  Frame frame{.fn = fn, .tmps = std::vector<u64>(fn.tmps.size()), .block = fn.start(), .depth = depth};
  if (depth > _limits.call_depth) return std::unexpected(fail(RunErrorCode::CallDepth, frame));
  // Allocate an aggregate result before taking the mark, because the caller reads it after release(). It lasts until
  // the caller returns, as an alloc does.
  const TypeID result_type = fn.signature.result.aggregate;
  const auto result_address = result_type ? allocate_aggregate(frame, result_type) : std::expected<u64, RunError>{0};
  if (!result_address) return std::unexpected(result_address.error());
  const u64 mark = _memory.mark();
  const auto &params = frame.block->params;
  for (std::size_t i = 0; i < params.size() && i < args.size(); ++i) {
    const AbiParam &param = fn.signature.params[i];
    const auto arg = param.purpose == ArgumentPurpose::StructArgument ? copy_aggregate(frame, param.aggregate, args[i])
                                                                      : std::expected<u64, RunError>{args[i]};
    if (!arg) return std::unexpected(arg.error());
    assign(frame, Ref::tmp(params[i]), *arg);
  }
  const Block *next = frame.block;
  do {
    frame.block = next;
    for (const Ins &ins : frame.block->ins)
      if (const auto executed = execute(frame, ins); !executed) return std::unexpected(executed.error());
    const auto jumped = jump(frame);
    if (!jumped) return std::unexpected(jumped.error());
    next = *jumped;
  } while (next);
  if (result_type) {
    const u64 size = _module.types[result_type.value].layout.size;
    const auto copied = _memory.copy(frame.result.value_or(0), *result_address, size);
    if (!copied) return std::unexpected(fail(copied.error(), frame));
    frame.result = *result_address;
  }
  _memory.release(mark);
  return frame.result;
}

std::expected<u64, RunError> Interpreter::allocate_aggregate(const Frame &frame, TypeID type) {
  const ObjectLayout &layout = _module.types[type.value].layout;
  return _memory.allocate(layout.size, layout.align).transform_error([&](RunErrorCode code) {
    return fail(code, frame);
  });
}

std::expected<u64, RunError> Interpreter::copy_aggregate(const Frame &frame, TypeID type, u64 source) {
  const auto destination = allocate_aggregate(frame, type);
  if (!destination) return destination;
  return _memory.copy(source, *destination, _module.types[type.value].layout.size)
      .transform([&] { return *destination; })
      .transform_error([&](RunErrorCode code) { return fail(code, frame); });
}

std::expected<void, RunError> Interpreter::execute(Frame &frame, const Ins &ins) {
  if (ins.op.op == Op::Nop) return {};
  else if (const auto stepped = step(frame); !stepped) return stepped;
  else if (ins.op.op == Op::Call) return execute_call(frame, ins);
  else if (ins.op.op == Op::Load) return load(frame, ins);
  else if (ins.op.op == Op::Vaarg || ins.op.op == Op::Vastart)
    return std::unexpected(fail(RunErrorCode::Unsupported, frame, std::string(op_info(ins.op.op).name)));
  const auto args = operands(frame, ins);
  if (!args) return std::unexpected(args.error());
  const auto [lhs, rhs] = *args;
  const auto memory_error = [&](RunErrorCode code) { return fail(code, frame); };
  switch (ins.op.op) {
  case Op::Store: return _memory.write(rhs, load_store_size(ins), lhs).transform_error(memory_error);
  case Op::Blit: return _memory.copy(lhs, rhs, ins.op.size()).transform_error(memory_error);
  case Op::Alloc:
    return _memory.allocate(lhs, ins.op.alignment())
        .transform([&](u64 address) { assign(frame, ins.to, address); })
        .transform_error(memory_error);
  default:
    return evaluate(ins.op, ins.cls, lhs, rhs)
        .transform([&](u64 result) { assign(frame, ins.to, result); })
        .transform_error([&](RunErrorCode code) {
          if (code != RunErrorCode::Unsupported) return fail(code, frame);
          return fail(code, frame, fmt::format("floating-point {}", op_info(ins.op.op).name));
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
  const CallSite &site = frame.fn.calls[ins.args[1].index];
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
  const auto result = call(*callee->second.fn, args, frame.depth + 1);
  if (!result) return std::unexpected(result.error());
  if (!ins.to) return {};
  const u64 value = result->value_or(0);
  // jump() checks the result against the callee's type, which may differ from the call site's.
  if (!is_extended(site.signature.result.type, value, _module.layout))
    return std::unexpected(fail(RunErrorCode::UnextendedValue, frame, callee->second.name));
  assign(frame, ins.to, value);
  return {};
}

std::expected<void, RunError> Interpreter::call_runtime(Frame &frame, const Ins &ins, const Callee &callee,
                                                       std::span<const u64> args) {
  const auto name = std::string(_module.names.text(callee.name));
  const auto operation = find_libcall_operation(name);
  if (!operation) return std::unexpected(fail(RunErrorCode::UndefinedSymbol, frame, name));
  const auto evaluate_libcall = [&](u64 lhs, u64 rhs) {
    return evaluate(Operation{operation->op}, operation->cls, lhs, rhs).transform_error([&](RunErrorCode code) {
      return fail(code, frame);
    });
  };
  if (args.size() == 2)
    return evaluate_libcall(args[0], args[1]).transform([&](u64 result) {
      if (ins.to) assign(frame, ins.to, result);
    });

  const u8 words = word_count(operation->cls);
  if (words == 1 || ins.to || args.size() != 1u + words + (operation->is_shift ? 1u : words))
    return std::unexpected(fail(RunErrorCode::CallMismatch, frame, name));
  const u64 lhs = join_words(args.subspan(1, words));
  const u64 rhs = operation->is_shift ? args.back() : join_words(args.subspan(1 + words, words));
  const auto result = evaluate_libcall(lhs, rhs);
  if (!result) return std::unexpected(result.error());
  return write_words(frame, args[0], *result, words);
}

std::expected<void, RunError> Interpreter::write_words(const Frame &frame, u64 address, u64 value, u8 words) {
  for (u8 i = 0; i < words; ++i) {
    const u64 word = value >> (8 * word_bytes * (words - 1 - i));
    const auto written = _memory.write(address + i * word_bytes, word_bytes, word);
    if (!written) return std::unexpected(fail(written.error(), frame));
  }
  return {};
}

std::expected<void, RunError> Interpreter::check_call(const Frame &frame, const CallSite &site, const Ins &ins,
                                                      std::span<const u64> args, const Callee &callee) const {
  const Signature &signature = callee.fn->signature;
  const auto &site_params = site.signature.params;
  const auto agrees = [](const AbiParam &caller, const AbiParam &param) { return !passes_differently(caller, param); };
  if (site.args.size() < signature.params.size() || site_params.size() < signature.params.size() ||
      (ins.to && signature.result.type.bits == 0) || passes_differently(site.signature.result, signature.result) ||
      !std::ranges::equal(site_params.first(signature.params.size()), signature.params, agrees))
    return std::unexpected(fail(RunErrorCode::CallMismatch, frame, callee.name));
  for (std::size_t i = 0; i < signature.params.size(); ++i)
    if (!is_extended(signature.params[i].type, args[i], _module.layout))
      return std::unexpected(fail(RunErrorCode::UnextendedValue, frame, callee.name));
  return {};
}

std::expected<const Block *, RunError> Interpreter::jump(Frame &frame) {
  if (const auto stepped = step(frame); !stepped) return std::unexpected(stepped.error());
  const Jump &terminator = frame.block->jump;
  const auto arg = terminator.arg ? value(frame, terminator.arg) : std::expected<u64, RunError>{0};
  if (!arg) return std::unexpected(arg.error());
  switch (terminator.op) {
  case JumpOp::Ret:
    if (terminator.arg) {
      const DataType type = frame.fn.signature.result.type;
      frame.result = *arg & mask_of(promoted_class(type, _module.layout).value());
      if (!is_extended(type, *frame.result, _module.layout))
        return std::unexpected(fail(RunErrorCode::UnextendedValue, frame, frame.fn.name));
    }
    return nullptr;
  case JumpOp::Jump: return enter(frame, terminator.targets[0]);
  case JumpOp::Brif:
    if (terminator.has_comparison()) {
      const Ins compare = terminator.comparison_ins();
      const auto args = operands(frame, compare);
      if (!args) return std::unexpected(args.error());
      const auto holds = evaluate(compare.op, compare.cls, (*args)[0], (*args)[1]);
      if (!holds)
        return std::unexpected(
            fail(holds.error(), frame, fmt::format("floating-point {}", op_info(compare.op.op).name)));
      return enter(frame, terminator.targets[*holds ? 0 : 1]);
    }
    [[fallthrough]];
  case JumpOp::Switch: return enter(frame, taken_target(terminator, *arg, class_of(frame.fn, terminator.arg)));
  case JumpOp::Trap: return std::unexpected(fail(RunErrorCode::Trap, frame));
  case JumpOp::None: break;
  }
  throw std::logic_error("Interpreter: a block has no jump");
}

std::expected<const Block *, RunError> Interpreter::enter(Frame &frame, const BlockCall &target) {
  // Read every argument before assigning any, since an argument may read a parameter of the target.
  std::vector<u64> args;
  args.reserve(target.args.size());
  for (const Ref arg : target.args) {
    const auto read = value(frame, arg);
    if (!read) return std::unexpected(read.error());
    args.push_back(*read);
  }
  for (std::size_t i = 0; i < args.size(); ++i) assign(frame, Ref::tmp(target.block->params[i]), args[i]);
  return target.block;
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

std::string to_string(const RunError &error, const Module &module) {
  if (!error.fn) return message(error);
  NameState names(*error.fn, module);
  const auto block = error.block ? fmt::format(" ^{}", names.block(error.block)) : std::string{};
  return fmt::format("@{}{}: {}", module.names.text(error.fn->name), block, message(error));
}

std::expected<RunResult, RunError> run(const Module &module, std::string_view entry, const RunLimits &limits) {
  const auto found =
      std::ranges::find_if(module.functions, [&](const auto &fn) { return module.names.text(fn->name) == entry; });
  if (found == module.functions.end())
    return std::unexpected(RunError{.code = RunErrorCode::NoEntry, .argument = std::string(entry)});
  const Function &fn = **found;
  if (!fn.signature.params.empty())
    return std::unexpected(RunError{.code = RunErrorCode::EntryHasParameters, .argument = std::string(entry)});
  else if (fn.signature.result.aggregate)
    return std::unexpected(
        RunError{.code = RunErrorCode::Unsupported, .argument = "an aggregate result from the entry function"});

  Interpreter interpreter(module, limits);
  if (const auto placed = interpreter.place_symbols(); !placed) return std::unexpected(placed.error());
  const auto cls = promoted_class(fn.signature.result.type, module.layout);
  return interpreter.call(fn, {}, 0).transform([&](std::optional<u64> result) {
    RunResult ret{.value = std::nullopt, .steps = interpreter.steps()};
    if (result && cls) ret.value = sign_extend(*result, *cls);
    return ret;
  });
}

} // namespace pepp::tc::ssa

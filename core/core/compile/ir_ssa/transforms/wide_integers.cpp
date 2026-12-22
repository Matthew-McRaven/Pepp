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
#include "core/compile/ir_ssa/transforms/wide_integers.hpp"
#include <algorithm>
#include <array>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"

namespace pepp::tc::ssa {
namespace {
// Indexed by WideIntegerCounter minus first_pass_counter.
constexpr std::array<std::string_view, 2> counter_names{"tmps_split", "instructions_split"};
static_assert(counter_names.size() == std::to_underlying(WideIntegerCounter::Count) - first_pass_counter,
              "expand_wide_integers: name every WideIntegerCounter");

constexpr i64 word_bits = 16;
constexpr u32 word_bytes = 2;

u8 word_count(ValueClass cls) { return static_cast<u8>(size_of(cls) / word_bytes); }

[[noreturn]] void unsupported(std::string_view what) {
  throw std::runtime_error("wide integers: " + std::string(what) + " is not supported");
}

bool is_wide_type(DataType type) { return type.encoding != Encoding::Float && type.bits > word_bits; }

// Returns the signature with each wide parameter replaced by its words, and a wide result replaced by a leading pointer
// parameter. Allocates the parameters from the arena.
Signature widen_signature(const Signature &signature, const c::DataLayout &layout, bts::ObjectArena &arena) {
  const AbiParam word{.type = data_type_of(ValueClass::I16)};
  std::vector<AbiParam> params;
  AbiParam result = signature.result;
  if (const auto cls = promoted_class(result.type, layout); cls && is_wide(*cls)) {
    params.push_back(word);
    result = {};
  }
  for (const AbiParam &param : signature.params) {
    const auto cls = promoted_class(param.type, layout);
    if (cls && is_wide(*cls) && param.purpose == ArgumentPurpose::Normal && !param.aggregate)
      params.insert(params.end(), word_count(*cls), word);
    else params.push_back(param);
  }
  return Signature{.params = arena.copy_array<AbiParam>(params), .result = result, .variadic = signature.variadic};
}

// Splits the wide temporaries of one function. The words of a temporary run from the most significant.
class Expansion {
public:
  Expansion(Module &module, Function &fn) : _module(module), _fn(fn), _builder(fn) {}
  void run();
  u64 tmps_split() const { return _tmps_split; }
  u64 instructions_split() const { return _instructions_split; }

private:
  void place(Ins ins);
  Ref record(Operation op, std::array<Ref, 2> args);
  void define(Operation op, Ref to, std::array<Ref, 2> args = {});
  Ref binary(Op op, Ref lhs, Ref rhs) { return record(Operation{op}, {lhs, rhs}); }
  Ref compare(Predicate predicate, Ref lhs, Ref rhs) {
    return record(Operation{Op::Cmp, predicate, data_type_of(ValueClass::I16)}, {lhs, rhs});
  }
  // Returns the value shifted by the constant count, or the value itself for a count of 0.
  Ref shifted(Op op, Ref value, i64 count) { return count ? binary(op, value, word_con(count)) : value; }
  Ref word_con(i64 value) { return _builder.get_con(Con{value}); }
  // Returns the address that many bytes past the base.
  Ref address(Ref base, u32 offset);
  Ref reduce_or(const std::vector<Ref> &words);
  // Returns a slot for a wide result of that many bytes, growing the slot shared by every call if needed.
  Ref result_slot(u32 bytes);

  const c::DataLayout &layout() const { return _module.layout; }
  // Returns the words of a temporary or constant that is that many words wide.
  std::vector<Ref> words(Ref ref, u8 count);
  const std::vector<Ref> &destination(const Ins &ins) const { return _words[ins.to.index]; }

  void rewrite(Block &block);
  void lower(const Ins &ins);
  bool needs_expansion(const Ins &ins) const;
  void rewrite_jump(Block &block);
  void expand_arguments(BlockCall &target);

  void copy(const Ins &ins);
  Ref carry_out(Op op, Ref lhs, Ref rhs, Ref result, Ref partial, Ref carry_in);
  void add_sub(Op op, const std::vector<Ref> &lhs, const std::vector<Ref> &rhs, const std::vector<Ref> &dst);
  void negate(const Ins &ins);
  void bitwise(const Ins &ins);
  void shift(const Ins &ins);
  void compare(const Ins &ins);
  Ref less(const std::vector<Ref> &lhs, const std::vector<Ref> &rhs, Predicate top);
  void store_words(const std::vector<Ref> &source, Ref base, MemFlags flags);
  void extend(const Ins &ins);
  void truncate(const Ins &ins);
  void load(const Ins &ins);
  void store(const Ins &ins);
  void call(const Ins &ins);

  Module &_module;
  Function &_fn;
  Builder _builder;
  // Indexed by TmpID. Empty for a temporary that is not wide.
  std::vector<std::vector<Ref>> _words;
  SourceLocationID _location;
  // The pointer parameter of a function that returns a wide integer. Null for any other function.
  Ref _out;
  u8 _out_words = 0;
  // The slot receiving the wide results of calls.
  Ref _slot;
  u32 _slot_bytes = 0;
  u64 _tmps_split = 0;
  u64 _instructions_split = 0;
};

void Expansion::run() {
  const auto result_cls = promoted_class(_fn.signature.result.type, layout());
  if (result_cls && is_wide(*result_cls)) {
    _out = _builder.new_tmp(ValueClass::I16);
    _out_words = word_count(*result_cls);
  }

  // Create every word first, because a value may be used in a block before the block that defines it.
  _words.assign(_fn.tmps.size(), {});
  const std::size_t count = _fn.tmps.size();
  for (std::size_t i = 1; i < count; ++i) {
    const Tmp tmp = _fn.tmps[i];
    if (!is_wide(tmp.cls)) continue;
    ++_tmps_split;
    for (u8 word = 0; word < word_count(tmp.cls); ++word) {
      bts::StringID name;
      if (tmp.name)
        name = _module.names.intern(std::string(_module.names.text(tmp.name)) + ".w" + std::to_string(word));
      _words[i].push_back(_builder.new_tmp(ValueClass::I16, name));
    }
  }

  for (Block *block : _fn.blocks) rewrite(*block);

  // Arguments were rewritten against the old parameters, so replace the parameters last.
  for (Block *block : _fn.blocks) {
    std::vector<TmpID> params;
    if (_out && block == _fn.start()) params.push_back(_out.tmp_id());
    for (const TmpID id : block->params) {
      if (_words[id.value].empty()) params.push_back(id);
      else
        for (const Ref word : _words[id.value]) params.push_back(word.tmp_id());
    }
    block->params = std::move(params);
  }
  if (_slot) {
    Ins alloc{Operation::alloc(2), ValueClass::I16, _slot, {word_con(_slot_bytes), Ref{}}};
    _fn.start()->ins.insert(_fn.start()->ins.begin(), alloc);
  }
  _fn.signature = widen_signature(_fn.signature, layout(), _fn.arena);
}

void Expansion::rewrite(Block &block) {
  std::vector<Ins> old = std::move(block.ins);
  block.ins.clear();
  _builder.switch_to_block(&block);
  for (const Ins &ins : old) {
    _location = ins.location();
    lower(ins);
  }
  _location = {};
  rewrite_jump(block);
}

bool Expansion::needs_expansion(const Ins &ins) const {
  if (ins.to && is_wide(ins.cls)) return true;
  for (const Ref arg : ins.args)
    if (arg.is_tmp() && is_wide(_fn.tmps[arg.index].cls)) return true;
  return has_type(op_info(ins.op.op).format) && is_wide_type(ins.op.unchecked_type());
}

void Expansion::lower(const Ins &ins) {
  if (ins.op.op == Op::Call) return call(ins);
  if (!needs_expansion(ins)) return place(ins);
  ++_instructions_split;
  switch (ins.op.op) {
  case Op::Copy: return copy(ins);
  case Op::Add:
  case Op::Sub: {
    const u8 count = word_count(ins.cls);
    return add_sub(ins.op.op, words(ins.args[0], count), words(ins.args[1], count), destination(ins));
  }
  case Op::Neg: return negate(ins);
  case Op::And:
  case Op::Or:
  case Op::Xor: return bitwise(ins);
  case Op::Shl:
  case Op::Sar:
  case Op::Shr: return shift(ins);
  case Op::Cmp: return compare(ins);
  case Op::Ext: return extend(ins);
  case Op::Trunc: return truncate(ins);
  case Op::Load: return load(ins);
  case Op::Store: return store(ins);
  default: unsupported("the operation " + std::string(op_info(ins.op.op).name));
  }
}

void Expansion::place(Ins ins) {
  ins.set_location(_location);
  _builder.place(ins);
}

Ref Expansion::record(Operation op, std::array<Ref, 2> args) {
  const Ref result = _builder.new_tmp(ValueClass::I16);
  define(op, result, args);
  return result;
}

void Expansion::define(Operation op, Ref to, std::array<Ref, 2> args) {
  place(Ins{op, ValueClass::I16, to, args});
}

std::vector<Ref> Expansion::words(Ref ref, u8 count) {
  if (ref.is_tmp()) {
    if (_words[ref.index].size() != count) throw std::logic_error("wide integers: a value has the wrong width");
    return _words[ref.index];
  }
  if (ref.kind != RefKind::Con) throw std::logic_error("wide integers: a call site is not a value");
  const Con con = _fn.cons[ref.index];
  if (std::holds_alternative<Undefined>(con.value)) return std::vector<Ref>(count, undef);
  const auto *number = std::get_if<i64>(&con.value);
  if (!number) unsupported("a constant that is not an integer");
  std::vector<Ref> ret;
  for (u8 word = 0; word < count; ++word) {
    const i64 shift = word_bits * (count - 1 - word);
    ret.push_back(word_con(static_cast<i16>((static_cast<u64>(*number) >> shift) & 0xFFFF)));
  }
  return ret;
}

Ref Expansion::address(Ref base, u32 offset) {
  if (!offset) return base;
  if (base.kind != RefKind::Con) return binary(Op::Add, base, word_con(offset));
  const Con con = _fn.cons[base.index];
  if (const auto *symbol = std::get_if<SymbolAddress>(&con.value))
    return _builder.get_con(Con{SymbolAddress{symbol->symbol, symbol->offset + offset}});
  else if (const auto *number = std::get_if<i64>(&con.value)) return word_con(*number + offset);
  unsupported("an address that is not a symbol or a number");
}

Ref Expansion::reduce_or(const std::vector<Ref> &words) {
  Ref acc = words[0];
  for (std::size_t i = 1; i < words.size(); ++i) acc = binary(Op::Or, acc, words[i]);
  return acc;
}

Ref Expansion::result_slot(u32 bytes) {
  if (!_slot) _slot = _builder.new_tmp(ValueClass::I16);
  _slot_bytes = std::max(_slot_bytes, bytes);
  return _slot;
}

void Expansion::copy(const Ins &ins) {
  const std::vector<Ref> source = words(ins.args[0], word_count(ins.cls));
  const std::vector<Ref> &dst = destination(ins);
  for (std::size_t i = 0; i < dst.size(); ++i) define(Operation{Op::Copy}, dst[i], {source[i], Ref{}});
}

// Returns the carry (borrow) out of one word, given the word's operands, its result, and the result before adding the
// carry in (borrow in). The carry in is null for the lowest word.
Ref Expansion::carry_out(Op op, Ref lhs, Ref rhs, Ref result, Ref partial, Ref carry_in) {
  const bool is_add = op == Op::Add;
  const Ref first = is_add ? compare(Predicate::Ult, partial, lhs) : compare(Predicate::Ult, lhs, rhs);
  if (!carry_in) return first;
  const Ref second = is_add ? compare(Predicate::Ult, result, partial) : compare(Predicate::Ult, partial, carry_in);
  return binary(Op::Or, first, second);
}

// Works from the least significant word up. The carry (borrow) out of a word is 1 if the word's operation wrapped, or
// if adding the carry in (borrow in) wrapped its result.
void Expansion::add_sub(Op op, const std::vector<Ref> &lhs, const std::vector<Ref> &rhs, const std::vector<Ref> &dst) {
  Ref carry;
  for (std::size_t i = dst.size(); i-- > 0;) {
    const Ref carry_in = carry;
    // The lowest word has no carry in, so its result is the word operation itself.
    const Ref partial = carry_in ? binary(op, lhs[i], rhs[i]) : dst[i];
    define(Operation{op}, dst[i], carry_in ? std::array{partial, carry_in} : std::array{lhs[i], rhs[i]});
    if (i > 0) carry = carry_out(op, lhs[i], rhs[i], dst[i], partial, carry_in);
  }
}

void Expansion::negate(const Ins &ins) {
  const u8 count = word_count(ins.cls);
  add_sub(Op::Sub, std::vector<Ref>(count, word_con(0)), words(ins.args[0], count), destination(ins));
}

void Expansion::bitwise(const Ins &ins) {
  const u8 count = word_count(ins.cls);
  const std::vector<Ref> lhs = words(ins.args[0], count), rhs = words(ins.args[1], count);
  const std::vector<Ref> &dst = destination(ins);
  for (std::size_t i = 0; i < dst.size(); ++i) define(Operation{ins.op.op}, dst[i], {lhs[i], rhs[i]});
}

// Each result word ORs a source word shifted by the bit count with the bits shifted in from its neighbor.
void Expansion::shift(const Ins &ins) {
  const Op op = ins.op.op;
  const Con count_con = ins.args[1].kind == RefKind::Con ? _fn.cons[ins.args[1].index] : Con{};
  const auto *requested = std::get_if<i64>(&count_con.value);
  if (!requested) unsupported("a shift by a variable");
  const u8 count = word_count(ins.cls);
  const i64 total = std::clamp<i64>(*requested, 0, word_bits * count);
  const i64 skip = total / word_bits, bits = total % word_bits;
  const std::vector<Ref> source = words(ins.args[0], count);
  const std::vector<Ref> &dst = destination(ins);
  // The word filling a vacated position of a right shift is zero, or the sign for an arithmetic shift.
  std::optional<Ref> sign;
  const auto fill = [&] {
    if (op != Op::Sar) return word_con(0);
    if (!sign) sign = binary(Op::Sar, source[0], word_con(word_bits - 1));
    return *sign;
  };

  for (i64 i = 0; i < count; ++i) {
    // The word keeping the bits that stay in this position, and the neighbor supplying the rest.
    Ref kept, neighbor;
    if (op == Op::Shl) {
      if (i + skip < count) kept = shifted(Op::Shl, source[i + skip], bits);
      if (bits && i + skip + 1 < count) neighbor = binary(Op::Shr, source[i + skip + 1], word_con(word_bits - bits));
    } else {
      const i64 from = i - skip;
      if (from < 0) kept = fill();
      else kept = shifted(from == 0 ? op : Op::Shr, source[from], bits);
      if (bits && from - 1 >= 0) neighbor = binary(Op::Shl, source[from - 1], word_con(word_bits - bits));
    }
    if (!kept && !neighbor) define(Operation{Op::Copy}, dst[i], {word_con(0), Ref{}});
    else if (kept && neighbor) define(Operation{Op::Or}, dst[i], {kept, neighbor});
    else define(Operation{Op::Copy}, dst[i], {kept ? kept : neighbor, Ref{}});
  }
}

// Returns 1 if the first value is less than the second, otherwise 0. The words compare unsigned, except that the top
// word compares by the given predicate, and a lower word decides only if every higher word is equal.
Ref Expansion::less(const std::vector<Ref> &lhs, const std::vector<Ref> &rhs, Predicate top) {
  const std::size_t last = lhs.size() - 1;
  const auto order = [&](std::size_t i) { return i == 0 ? top : Predicate::Ult; };
  Ref result = compare(order(last), lhs[last], rhs[last]);
  for (std::size_t i = last; i-- > 0;) {
    const Ref below = compare(order(i), lhs[i], rhs[i]);
    const Ref equal = compare(Predicate::Eq, lhs[i], rhs[i]);
    result = binary(Op::Or, below, binary(Op::And, equal, result));
  }
  return result;
}

void Expansion::compare(const Ins &ins) {
  using P = Predicate;
  const P predicate = ins.op.predicate();
  // The operands have the width of the compared type, which need not be the width of the 0 or 1 result.
  const u8 count = ins.op.type().bits / word_bits;
  const std::vector<Ref> lhs = words(ins.args[0], count), rhs = words(ins.args[1], count);
  const std::vector<Ref> dst = is_wide(ins.cls) ? destination(ins) : std::vector<Ref>{ins.to};
  Ref bit;
  switch (predicate) {
  case P::Eq:
  case P::Ne: {
    Ref difference = binary(Op::Xor, lhs[0], rhs[0]);
    for (u8 i = 1; i < count; ++i) difference = binary(Op::Or, difference, binary(Op::Xor, lhs[i], rhs[i]));
    bit = compare(predicate, difference, word_con(0));
    break;
  }
  case P::Slt: bit = less(lhs, rhs, P::Slt); break;
  case P::Ult: bit = less(lhs, rhs, P::Ult); break;
  case P::Sgt: bit = less(rhs, lhs, P::Slt); break;
  case P::Ugt: bit = less(rhs, lhs, P::Ult); break;
  case P::Sle: bit = binary(Op::Xor, less(rhs, lhs, P::Slt), word_con(1)); break;
  case P::Ule: bit = binary(Op::Xor, less(rhs, lhs, P::Ult), word_con(1)); break;
  case P::Sge: bit = binary(Op::Xor, less(lhs, rhs, P::Slt), word_con(1)); break;
  case P::Uge: bit = binary(Op::Xor, less(lhs, rhs, P::Ult), word_con(1)); break;
  default: unsupported("a floating-point comparison");
  }
  // The result is 0 or 1, so every word above the lowest is 0.
  for (std::size_t i = 0; i + 1 < dst.size(); ++i) define(Operation{Op::Copy}, dst[i], {word_con(0), Ref{}});
  define(Operation{Op::Copy}, dst.back(), {bit, Ref{}});
}

void Expansion::extend(const Ins &ins) {
  const DataType type = ins.op.type();
  if (type.encoding == Encoding::Float) unsupported("a floating-point extension");
  const u8 count = word_count(ins.cls);
  const std::vector<Ref> &dst = destination(ins);
  std::vector<Ref> source;
  if (type.bits < word_bits) source = {record(Operation{Op::Ext, Predicate::None, type}, {ins.args[0], Ref{}})};
  else if (type.bits == word_bits) source = {ins.args[0]};
  else source = words(ins.args[0], type.bits / word_bits);
  const bool is_signed = type.encoding == Encoding::Signed;
  const Ref fill = is_signed ? binary(Op::Sar, source[0], word_con(word_bits - 1)) : word_con(0);
  const std::size_t padding = count - source.size();
  for (std::size_t i = 0; i < count; ++i)
    define(Operation{Op::Copy}, dst[i], {i < padding ? fill : source[i - padding], Ref{}});
}

void Expansion::truncate(const Ins &ins) {
  const std::vector<Ref> source = words(ins.args[0], ins.op.type().bits / word_bits);
  const std::vector<Ref> dst = is_wide(ins.cls) ? destination(ins) : std::vector<Ref>{ins.to};
  const std::size_t skipped = source.size() - dst.size();
  for (std::size_t i = 0; i < dst.size(); ++i) define(Operation{Op::Copy}, dst[i], {source[skipped + i], Ref{}});
}

// A load narrower than the result fills the words above it with the sign of the loaded value if signed, else zeros.
void Expansion::load(const Ins &ins) {
  const DataType type = ins.op.type();
  const u8 count = word_count(ins.cls);
  const std::vector<Ref> &dst = destination(ins);
  const u8 loaded = type.bits == 0 ? count : std::max<u8>(1, type.bits / word_bits);
  const std::size_t padding = count - loaded;
  const MemFlags flags = ins.op.flags();
  for (u8 i = 0; i < loaded; ++i) {
    const bool is_partial = type.bits && type.bits < word_bits;
    define(Operation::memory(Op::Load, is_partial ? type : DataType{}, flags), dst[padding + i],
           {address(ins.args[0], word_bytes * i), Ref{}});
  }
  for (std::size_t i = 0; i < padding; ++i) {
    if (type.encoding == Encoding::Signed)
      define(Operation{Op::Sar}, dst[i], {dst[padding], word_con(word_bits - 1)});
    else define(Operation{Op::Copy}, dst[i], {word_con(0), Ref{}});
  }
}

void Expansion::store(const Ins &ins) {
  const u8 count = ins.op.type().bits / word_bits;
  if (!count) throw std::logic_error("wide integers: a store has no wide type");
  const std::vector<Ref> source = words(ins.args[0], count);
  store_words(source, ins.args[1], ins.op.flags());
}

void Expansion::store_words(const std::vector<Ref> &source, Ref base, MemFlags flags) {
  const Operation op = Operation::memory(Op::Store, data_type_of(ValueClass::I16), flags);
  for (std::size_t i = 0; i < source.size(); ++i)
    place(Ins{op, ValueClass::I16, Ref{}, {source[i], address(base, word_bytes * static_cast<u32>(i))}});
}

void Expansion::call(const Ins &ins) {
  const CallSite site = _fn.calls[ins.args[1].index];
  const auto result_cls = promoted_class(site.signature.result.type, layout());
  const bool wide_result = result_cls && is_wide(*result_cls);
  const Signature widened = widen_signature(site.signature, layout(), _fn.arena);
  if (widened.params.size() == site.signature.params.size()) return place(ins);

  std::vector<Ref> arguments;
  if (wide_result) arguments.push_back(result_slot(size_of(*result_cls)));
  for (std::size_t i = 0; i < site.args.size(); ++i) {
    const AbiParam &param = site.signature.params[i];
    const auto cls = promoted_class(param.type, layout());
    if (cls && is_wide(*cls) && param.purpose == ArgumentPurpose::Normal && !param.aggregate) {
      const std::vector<Ref> split = words(site.args[i], word_count(*cls));
      arguments.insert(arguments.end(), split.begin(), split.end());
    } else arguments.push_back(site.args[i]);
  }
  const Ref widened_site = _builder.new_call_site({arguments, widened});

  if (!wide_result) return place(Ins{ins.op, ins.cls, ins.to, {ins.args[0], widened_site}});
  place(Ins{ins.op, ValueClass::I16, Ref{}, {ins.args[0], widened_site}});
  if (!ins.to) return;
  // The callee wrote the words at the slot, high word first.
  const std::vector<Ref> &dst = destination(ins);
  for (std::size_t i = 0; i < dst.size(); ++i)
    define(Operation{Op::Load}, dst[i], {address(_slot, word_bytes * static_cast<u32>(i)), Ref{}});
}

void Expansion::rewrite_jump(Block &block) {
  Jump &jump = block.jump;
  if (jump.op == JumpOp::Ret && _out && jump.arg) {
    store_words(words(jump.arg, _out_words), _out, MemFlags{});
    jump.arg = Ref{};
  } else if (jump.op == JumpOp::Brif && jump.arg.is_tmp() && is_wide(_fn.tmps[jump.arg.index].cls)) {
    jump.arg = reduce_or(_words[jump.arg.index]);
  } else if (jump.op == JumpOp::Switch && jump.arg.is_tmp() && is_wide(_fn.tmps[jump.arg.index].cls))
    unsupported("a switch on a wide value");
  for (BlockCall &target : jump.successors()) expand_arguments(target);
}

void Expansion::expand_arguments(BlockCall &target) {
  std::vector<Ref> arguments;
  for (std::size_t i = 0; i < target.args.size(); ++i) {
    const ValueClass cls = _fn.tmps[target.block->params[i].value].cls;
    if (!is_wide(cls)) arguments.push_back(target.args[i]);
    else {
      const std::vector<Ref> split = words(target.args[i], word_count(cls));
      arguments.insert(arguments.end(), split.begin(), split.end());
    }
  }
  target.args = std::move(arguments);
}
} // namespace

std::string_view wide_integer_counter_name(u32 index) noexcept { return pass_counter_name(counter_names, index); }

void expand_wide_integers(Module &module, PassContext *context) {
  for (auto &declaration : module.declarations)
    declaration.signature = widen_signature(declaration.signature, module.layout, module.arena);
  for (const auto &fn : module.functions) {
    Expansion expansion(module, *fn);
    expansion.run();
    if (context) {
      context->count(*fn, std::to_underlying(WideIntegerCounter::TmpsSplit), expansion.tmps_split());
      context->count(*fn, std::to_underlying(WideIntegerCounter::InstructionsSplit), expansion.instructions_split());
    }
  }
}

} // namespace pepp::tc::ssa

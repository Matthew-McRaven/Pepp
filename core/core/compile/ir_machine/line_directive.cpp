#include "core/compile/ir_machine/line_directive.hpp"
#include <algorithm>
#include <fmt/format.h>
#include "core/compile/symbol/entry.hpp"
#include "core/macros.hpp"

pepp::tc::AlignDirective::AlignDirective(Which kind, Argument arg) : which(kind), argument(arg) {}

const pepp::tc::AAttribute *pepp::tc::AlignDirective::attribute(int type) const {
  if (type == Argument::TYPE) return &argument;
  else return MachineIR::attribute(type);
}

u64 pepp::tc::AlignDirective::alignment() const {
  const u64 value = argument.immediate_value();
  switch (which) {
  case Which::ByteCount: return std::max<u64>(value, 1);
  case Which::Pow2: return u64{1} << value;
  }
  PEPP_UNREACHABLE();
}

std::optional<u64> pepp::tc::AlignDirective::object_code_size(u64 base_address) const {
  const u64 align = alignment();
  return (align - (base_address % align)) % align;
}

int pepp::tc::AlignDirective::type() const { return TYPE; }

const pepp::tc::AAttribute *pepp::tc::LiteralDirective::attribute(int type) const {
  if (type == Argument::TYPE) return &argument;
  else return MachineIR::attribute(type);
}

pepp::tc::LiteralDirective::LiteralDirective(Which kind, Argument arg) : which(kind), argument(arg) {}

std::optional<u64> pepp::tc::LiteralDirective::object_code_size(u64) const {
  switch (which) {
  case Which::ASCII: return serialized_size(argument.operand);
  case Which::Byte1: return 1;
  case Which::Byte2: [[fallthrough]];
  case Which::Address2: return 2;
  case Which::Byte4: return 4;
  }

  PEPP_UNREACHABLE();
}

int pepp::tc::LiteralDirective::type() const { return TYPE; }

const pepp::tc::AAttribute *pepp::tc::BlockDirective::attribute(int type) const {
  if (type == Argument::TYPE) return &argument;
  else return MachineIR::attribute(type);
}

pepp::tc::BlockDirective::BlockDirective(Argument arg) : argument(arg) {}

std::optional<u64> pepp::tc::BlockDirective::object_code_size(u64) const { return argument.immediate_value(); }

int pepp::tc::BlockDirective::type() const { return TYPE; }

pepp::tc::EquateDirective::EquateDirective(SymbolDeclaration symbol, Argument arg) : symbol(symbol), argument(arg) {}

const pepp::tc::AAttribute *pepp::tc::EquateDirective::attribute(int type) const {
  if (type == SymbolDeclaration::TYPE) return &symbol;
  else if (type == Argument::TYPE) return &argument;
  else return MachineIR::attribute(type);
}

int pepp::tc::EquateDirective::type() const { return TYPE; }

pepp::tc::SectionDirective::SectionDirective(Identifier name, SectionFlags flags) : name(name), flags(flags) {}

const pepp::tc::AAttribute *pepp::tc::SectionDirective::attribute(int type) const {
  if (type == Identifier::TYPE) return &name;
  else if (type == SectionFlags::TYPE) return &flags;
  else return MachineIR::attribute(type);
}

int pepp::tc::SectionDirective::type() const { return TYPE; }

pepp::tc::OrgDirective::OrgDirective(Behavior behavior, Argument arg) : behavior(behavior), argument(arg) {}

const pepp::tc::AAttribute *pepp::tc::OrgDirective::attribute(int type) const {
  if (type == Argument::TYPE) return &argument;
  else return MachineIR::attribute(type);
}

int pepp::tc::OrgDirective::type() const { return TYPE; }

pepp::tc::ConditionalDirective::ConditionalDirective(Behavior behavior) : behavior(behavior) {}

pepp::tc::ConditionalDirective::ConditionalDirective(Behavior behavior, Argument arg)
    : behavior(behavior), argument(arg) {}

int pepp::tc::ConditionalDirective::type() const { return TYPE; }

const pepp::tc::AAttribute *pepp::tc::ConditionalDirective::attribute(int type) const {
  if (type == Argument::TYPE) return &argument;
  else return MachineIR::attribute(type);
}

pepp::tc::FileDirective::FileDirective(std::optional<u32> number, Argument name) : number(number), name(name) {}

std::string pepp::tc::FileDirective::operands(bits::NumericEscapes numeric) const {
  return number ? fmt::format("{} {}", *number, name.string(numeric)) : name.string(numeric);
}

const pepp::tc::AAttribute *pepp::tc::FileDirective::attribute(int type) const {
  if (type == Argument::TYPE) return &name;
  else return MachineIR::attribute(type);
}

int pepp::tc::FileDirective::type() const { return TYPE; }

pepp::tc::LocDirective::LocDirective(u32 file, u32 line, std::optional<u32> column)
    : file(file), line(line), column(column) {}

std::string pepp::tc::LocDirective::operands() const {
  const auto ret = fmt::format("{} {}", file, line);
  return column ? fmt::format("{} {}", ret, *column) : ret;
}

int pepp::tc::LocDirective::type() const { return TYPE; }

pepp::tc::SizeDirective::SizeDirective(core::symbol::Entry *symbol, Argument size) : symbol(symbol), size(size) {}

const pepp::tc::AAttribute *pepp::tc::SizeDirective::attribute(int type) const {
  if (type == Argument::TYPE) return &size;
  else return MachineIR::attribute(type);
}

std::string pepp::tc::SizeDirective::operands() const { return fmt::format("{}, {}", symbol->name, size.string()); }

int pepp::tc::SizeDirective::type() const { return TYPE; }

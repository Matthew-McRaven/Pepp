#include "core/compile/ir_machine/line_directive.hpp"
#include <algorithm>
#include <fmt/format.h>
#include "core/compile/symbol/entry.hpp"
#include "core/macros.hpp"

pepp::tc::AlignDirective::AlignDirective(Which kind, asmb::Operand arg) : which(kind), argument(arg) {}

u64 pepp::tc::AlignDirective::alignment() const {
  const u64 value = immediate_value(argument);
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

pepp::tc::LiteralDirective::LiteralDirective(Which kind, asmb::Operand arg) : which(kind), argument(arg) {}

std::optional<u64> pepp::tc::LiteralDirective::object_code_size(u64) const {
  switch (which) {
  case Which::ASCII: return serialized_size(argument);
  case Which::Byte1: return 1;
  case Which::Byte2: [[fallthrough]];
  case Which::Address2: return 2;
  case Which::Byte4: return 4;
  }

  PEPP_UNREACHABLE();
}

int pepp::tc::LiteralDirective::type() const { return TYPE; }

pepp::tc::BlockDirective::BlockDirective(asmb::Operand arg) : argument(arg) {}

std::optional<u64> pepp::tc::BlockDirective::object_code_size(u64) const { return immediate_value(argument); }

int pepp::tc::BlockDirective::type() const { return TYPE; }

pepp::tc::EquateDirective::EquateDirective(SymbolDeclaration symbol, asmb::Operand arg)
    : symbol(symbol), argument(arg) {}

const pepp::tc::AAttribute *pepp::tc::EquateDirective::attribute(int type) const {
  if (type == SymbolDeclaration::TYPE) return &symbol;
  else return MachineIR::attribute(type);
}

int pepp::tc::EquateDirective::type() const { return TYPE; }

pepp::tc::SectionDirective::SectionDirective(std::string_view name, SectionFlags flags) : name(name), flags(flags) {}

int pepp::tc::SectionDirective::type() const { return TYPE; }

pepp::tc::OrgDirective::OrgDirective(Which which, asmb::Operand arg) : which(which), argument(arg) {}

int pepp::tc::OrgDirective::type() const { return TYPE; }

pepp::tc::ConditionalDirective::ConditionalDirective(Which which) : which(which) {}

pepp::tc::ConditionalDirective::ConditionalDirective(Which which, asmb::Operand arg) : which(which), argument(arg) {}

int pepp::tc::ConditionalDirective::type() const { return TYPE; }

pepp::tc::FileDirective::FileDirective(std::optional<u32> number, asmb::String name) : number(number), name(name) {}

std::string pepp::tc::FileDirective::operands(bits::NumericEscapes numeric) const {
  return number ? fmt::format("{} {}", *number, to_string(name, numeric)) : to_string(name, numeric);
}

int pepp::tc::FileDirective::type() const { return TYPE; }

pepp::tc::LocDirective::LocDirective(u32 file, u32 line, std::optional<u32> column)
    : file(file), line(line), column(column) {}

std::string pepp::tc::LocDirective::operands() const {
  const auto ret = fmt::format("{} {}", file, line);
  return column ? fmt::format("{} {}", ret, *column) : ret;
}

int pepp::tc::LocDirective::type() const { return TYPE; }

pepp::tc::SizeDirective::SizeDirective(core::symbol::Entry *symbol, asmb::Operand size) : symbol(symbol), size(size) {}

std::string pepp::tc::SizeDirective::operands() const { return fmt::format("{}, {}", symbol->name, to_string(size)); }

int pepp::tc::SizeDirective::type() const { return TYPE; }

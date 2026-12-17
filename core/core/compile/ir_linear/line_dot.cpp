#include "core/compile/ir_linear/line_dot.hpp"
#include "core/compile/ir_value/base.hpp"
#include "core/macros.hpp"

pepp::tc::DotAlign::DotAlign(Which kind, Argument arg) : which(kind), argument(arg) {}

const pepp::tc::AAttribute *pepp::tc::DotAlign::attribute(int type) const {
  if (type == Argument::TYPE) return &argument;
  else return LinearIR::attribute(type);
}

std::optional<u64> pepp::tc::DotAlign::object_size(u64 base_address) const {
  u64 value = argument.value->value_as<u64>();
  u64 align;
  switch (which) {
  case Which::ByteCount: align = value; break;
  case Which::Pow2: align = 1 << value; break;
  }
  auto ret = (align - (base_address % align)) % align;
  // If return value would be 0, choose nullopt to prevent useless address in listing.
  return ret == 0 ? std::nullopt : std::optional<u64>(ret);
  // if (direction == Direction::Forward) return (align - (base_address % align)) % align;
  // else if (direction == Direction::Backward) return base_address % align;
  // else return 0;
}

int pepp::tc::DotAlign::type() const { return TYPE; }

const pepp::tc::AAttribute *pepp::tc::DotLiteral::attribute(int type) const {
  if (type == Argument::TYPE) return &argument;
  else return LinearIR::attribute(type);
}

pepp::tc::DotLiteral::DotLiteral(Which kind, Argument arg) : which(kind), argument(arg) {}

std::optional<u64> pepp::tc::DotLiteral::object_size(u64) const {
  switch (which) {
  case Which::ASCII: return argument.value->serialized_size();
  case Which::Byte1: return 1;
  case Which::Byte2: [[fallthrough]];
  case Which::Address2: return 2;
  case Which::Byte4: return 4;
  }

  PEPP_UNREACHABLE();
}

int pepp::tc::DotLiteral::type() const { return TYPE; }

const pepp::tc::AAttribute *pepp::tc::DotBlock::attribute(int type) const {
  if (type == Argument::TYPE) return &argument;
  else return LinearIR::attribute(type);
}

pepp::tc::DotBlock::DotBlock(Argument arg) : argument(arg) {}

std::optional<u64> pepp::tc::DotBlock::object_size(u64) const { return argument.value->value_as<u64>(); }

int pepp::tc::DotBlock::type() const { return TYPE; }

pepp::tc::DotEquate::DotEquate(SymbolDeclaration symbol, Argument arg) : symbol(symbol), argument(arg) {}

const pepp::tc::AAttribute *pepp::tc::DotEquate::attribute(int type) const {
  if (type == SymbolDeclaration::TYPE) return &symbol;
  else if (type == Argument::TYPE) return &argument;
  else return LinearIR::attribute(type);
}

int pepp::tc::DotEquate::type() const { return TYPE; }

pepp::tc::DotSection::DotSection(Identifier name, SectionFlags flags) : name(name), flags(flags) {}

const pepp::tc::AAttribute *pepp::tc::DotSection::attribute(int type) const {
  if (type == Identifier::TYPE) return &name;
  else if (type == SectionFlags::TYPE) return &flags;
  else return LinearIR::attribute(type);
}

int pepp::tc::DotSection::type() const { return TYPE; }

pepp::tc::DotOrg::DotOrg(Behavior behavior, Argument arg) : behavior(behavior), argument(arg) {}

const pepp::tc::AAttribute *pepp::tc::DotOrg::attribute(int type) const {
  if (type == Argument::TYPE) return &argument;
  else return LinearIR::attribute(type);
}

int pepp::tc::DotOrg::type() const { return TYPE; }

pepp::tc::DotConditional::DotConditional(Behavior behavior) : behavior(behavior), argument({}) {}

pepp::tc::DotConditional::DotConditional(Behavior behavior, Argument arg) : behavior(behavior), argument(arg) {}

int pepp::tc::DotConditional::type() const { return TYPE; }

const pepp::tc::AAttribute *pepp::tc::DotConditional::attribute(int type) const {
  if (type == Argument::TYPE) return &argument;
  else return LinearIR::attribute(type);
}

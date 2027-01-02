#include "core/compile/ir_machine/line/symbol.hpp"

pepp::tc::SymbolLine::SymbolLine(SymbolDeclaration symbol) : symbol(symbol) {}

const pepp::tc::AAttribute *pepp::tc::SymbolLine::attribute(int type) const {
  if (type == SymbolDeclaration::TYPE) return &symbol;
  else return MachineIR::attribute(type);
}

int pepp::tc::SymbolLine::type() const { return TYPE; }

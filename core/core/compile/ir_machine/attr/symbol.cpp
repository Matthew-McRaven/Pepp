#include "core/compile/ir_machine/attr/symbol.hpp"

pepp::tc::SymbolDeclaration::SymbolDeclaration(core::symbol::Entry *entry) : entry(entry) {}

int pepp::tc::SymbolDeclaration::type() const { return TYPE; }

pepp::tc::LocationCounterDeclaration::LocationCounterDeclaration(core::symbol::Entry *entry) : entry(entry) {}

int pepp::tc::LocationCounterDeclaration::type() const { return TYPE; }

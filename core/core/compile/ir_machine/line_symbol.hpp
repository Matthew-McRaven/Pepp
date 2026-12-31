#pragma once

#include <type_traits>
#include "core/compile/ir_machine/attr_symbol.hpp"
#include "core/compile/ir_machine/line_base.hpp"

namespace pepp::tc {

struct SymbolLine : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::Symbol);
  SymbolLine(SymbolDeclaration symbol);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  SymbolDeclaration symbol;
  // The labeled line, or null if no line with an address follows before the next .ORG or the end of the section.
  // assign_addresses() sets it.
  const MachineIR *target = nullptr;
};

static_assert(std::is_trivially_destructible_v<SymbolLine>);
} // namespace pepp::tc

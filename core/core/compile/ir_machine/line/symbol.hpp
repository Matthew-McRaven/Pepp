#pragma once

#include <type_traits>
#include "core/compile/ir_machine/attr/symbol.hpp"
#include "core/compile/ir_machine/line/base.hpp"

namespace pepp::tc {

struct SymbolLine : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::Symbol);
  SymbolLine(SymbolDeclaration symbol);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  SymbolDeclaration symbol;
};

static_assert(std::is_trivially_destructible_v<SymbolLine>);
} // namespace pepp::tc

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
  // When non-nullptr, this line's symbol declaration should mirror the address+type+size of the pointed-to line. When
  // nullptr, this line is after the last code-generating line in the section and needs special handling to determine
  // its address+type+size. Assigned during assign_addresses.
  const MachineIR *target = nullptr;
};

static_assert(std::is_trivially_destructible_v<SymbolLine>);
} // namespace pepp::tc

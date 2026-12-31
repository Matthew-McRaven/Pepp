#pragma once
#include <type_traits>
#include "core/compile/ir_machine/line/base.hpp"

namespace pepp::tc {
struct EmptyLine : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::Empty);
  int type() const override;
};
static_assert(std::is_trivially_destructible_v<EmptyLine>);
} // namespace pepp::tc

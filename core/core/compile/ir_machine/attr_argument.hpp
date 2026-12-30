#pragma once

#include <string>
#include "core/compile/ir_machine/attr_base.hpp"
#include "core/langs/asmb/instruction.hpp"
#include "core/math/bitmanip/radix.hpp"

namespace pepp::tc {
struct Argument : public AAttribute {
  static constexpr int TYPE = static_cast<int>(Type::Argument);
  int type() const override;
  explicit Argument(asmb::Operand operand = {});
  // Returns the value of an immediate operand, masked to its size. Throws std::logic_error for any other operand,
  // since the parser makes every numeric directive argument an immediate.
  u64 immediate_value() const;
  // Returns the operand as source text, or an empty string if the line has none.
  std::string string(bits::NumericEscapes numeric = bits::NumericEscapes::TwoHexDigits) const;
  // A line with no argument (e.g., .END) holds an empty operand.
  asmb::Operand operand;
};
} // namespace pepp::tc

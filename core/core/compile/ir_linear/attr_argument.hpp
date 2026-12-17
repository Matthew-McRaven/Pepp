#pragma once

#include <optional>
#include <string>
#include "core/compile/ir_linear/attr_base.hpp"
#include "core/langs/asmb/instruction.hpp"

namespace pepp::tc {
struct Argument : public AAttribute {
  static constexpr int TYPE = static_cast<int>(Type::Argument);
  int type() const override;
  explicit Argument(std::optional<Operand> operand = std::nullopt);
  // Returns the value of an immediate operand, masked to its size. Throws std::logic_error for any other operand,
  // since the parser makes every numeric directive argument an immediate.
  u64 immediate_value() const;
  // Returns the operand as source text, or an empty string if the line has none.
  std::string string() const;
  // Stays nullopt for a line with no argument (e.g., .END).
  std::optional<Operand> operand;
};
} // namespace pepp::tc

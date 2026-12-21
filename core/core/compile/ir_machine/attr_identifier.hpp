#pragma once

#include <string_view>
#include "core/compile/ir_machine/attr_base.hpp"

namespace pepp::tc {

struct Identifier : public AAttribute {
  static constexpr int TYPE = static_cast<int>(Type::Identifier);
  int type() const override;
  explicit Identifier(std::string_view v);
  std::string_view value;
};
} // namespace pepp::tc

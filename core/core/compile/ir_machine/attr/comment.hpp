#pragma once

#include <string_view>
#include "core/compile/ir_machine/attr/base.hpp"

namespace pepp::tc {
struct Comment : public AAttribute {
  static constexpr int TYPE = static_cast<int>(Type::Comment);
  int type() const override;
  Comment(std::string_view v);
  std::string_view value;
};
} // namespace pepp::tc

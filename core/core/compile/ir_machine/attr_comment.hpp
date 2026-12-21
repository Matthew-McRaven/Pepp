#pragma once

#include "core/compile/ir_machine/attr_identifier.hpp"

namespace pepp::tc {
struct Comment : public Identifier {
  static constexpr int TYPE = static_cast<int>(Type::Comment);
  int type() const override;
  Comment(std::string_view v);
};
} // namespace pepp::tc

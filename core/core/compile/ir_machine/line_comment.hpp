#pragma once

#include <type_traits>
#include "core/compile/ir_machine/attr_comment.hpp"
#include "core/compile/ir_machine/line_base.hpp"
namespace pepp::tc {
struct CommentLine : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::Comment);
  explicit CommentLine(Comment c) : comment(std::move(c)) {}
  const AAttribute *attribute(int type) const override;
  int type() const override;
  Comment comment;
};
static_assert(std::is_trivially_destructible_v<CommentLine>);
} // namespace pepp::tc

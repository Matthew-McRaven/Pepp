#include "core/compile/ir_machine/line_comment.hpp"

const pepp::tc::AAttribute *pepp::tc::CommentLine::attribute(int type) const {
  if (type == Comment::TYPE) return &comment;
  else return MachineIR::attribute(type);
}

int pepp::tc::CommentLine::type() const { return TYPE; }

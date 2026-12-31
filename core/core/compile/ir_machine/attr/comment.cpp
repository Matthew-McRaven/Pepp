#include "core/compile/ir_machine/attr/comment.hpp"

int pepp::tc::Comment::type() const { return TYPE; }

pepp::tc::Comment::Comment(std::string_view v) : value(v) {}

#include "attr_comment.hpp"

int pepp::tc::Comment::type() const { return TYPE; }

pepp::tc::Comment::Comment(std::string_view v) : Identifier(v) {}

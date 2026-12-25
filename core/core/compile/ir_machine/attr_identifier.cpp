#include "attr_identifier.hpp"

int pepp::tc::Identifier::type() const { return TYPE; }

pepp::tc::Identifier::Identifier(std::string_view v) : value(v) {}

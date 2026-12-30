#include "attr_section.hpp"
#include "fmt/format.h"

int pepp::tc::SectionFlags::type() const { return TYPE; }

pepp::tc::SectionFlags::SectionFlags(Flags flags)
    : r(flags.r), w(flags.w), x(flags.x), z(flags.z), alloc(flags.alloc) {}

bool pepp::tc::SectionFlags::operator==(const SectionFlags &rhs) const {
  return r == rhs.r && w == rhs.w && x == rhs.x && z == rhs.z && alloc == rhs.alloc;
}

std::string pepp::tc::SectionFlags::to_string() const {
  static const std::string rs = "r", ws = "w", xs = "x", zs = "z", e = "";
  return fmt::format("{}{}{}{}", r ? rs : e, w ? ws : e, x ? xs : e, z ? zs : e);
}

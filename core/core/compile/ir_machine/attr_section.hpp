#pragma once

#include <string>
#include "core/compile/ir_machine/attr_base.hpp"

namespace pepp::tc {
struct SectionFlags : public AAttribute {
  // Lets callers write designated initializers, which SectionFlags cannot take since it has virtual functions.
  struct Flags {
    bool r = false, w = false, x = false, z = false;
    // False for a section that occupies no memory (e.g., .comment).
    bool alloc = true;
  };
  static constexpr int TYPE = static_cast<int>(Type::SectionFlags);
  int type() const override;
  SectionFlags(Flags flags);
  // Must update == if flags changes. Cannot use default due to abstract base class.
  bool r = false, w = false, x = false, z = false, alloc = true;
  bool operator==(const SectionFlags &rhs) const;
  // Omits alloc, which .SECTION in Pep programs cannot express.
  std::string to_string() const;
};
} // namespace pepp::tc

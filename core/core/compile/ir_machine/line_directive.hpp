#pragma once

#include <type_traits>
#include "core/compile/ir_machine/attr_argument.hpp"
#include "core/compile/ir_machine/attr_identifier.hpp"
#include "core/compile/ir_machine/attr_section.hpp"
#include "core/compile/ir_machine/attr_symbol.hpp"
#include "core/compile/ir_machine/line_base.hpp"

namespace pepp::tc {
struct AlignDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::AlignDirective);
  enum class Which { ByteCount, Pow2 } which;
  explicit AlignDirective(Which kind, Argument arg);
  const AAttribute *attribute(int type) const override;
  std::optional<u64> object_size(u64 base_address) const override;
  int type() const override;
  Argument argument;
};

struct LiteralDirective : public MachineIR { // ASCII, byte, word
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::LiteralDirective);
  // Address2 is a 2-byte symbolic address (Pep/9 .ADDRSS).
  enum class Which { ASCII, Byte1, Byte2, Byte4, Address2 } which;
  LiteralDirective(Which kind, Argument arg);
  const AAttribute *attribute(int type) const override;
  std::optional<u64> object_size(u64 base_address) const override;
  int type() const override;
  Argument argument;
};

struct BlockDirective : public MachineIR { // Block
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::BlockDirective);
  explicit BlockDirective(Argument arg);
  const AAttribute *attribute(int type) const override;
  std::optional<u64> object_size(u64 base_address) const override;
  int type() const override;
  Argument argument;
};

struct EquateDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::EquateDirective);
  EquateDirective(SymbolDeclaration symbol, Argument arg);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  SymbolDeclaration symbol;
  Argument argument;
};

struct SectionDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::SectionDirective);
  SectionDirective(Identifier name, SectionFlags flags);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  Identifier name;
  SectionFlags flags;
};

struct OrgDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::OrgDirective);
  enum class Behavior { BURN, ORG } behavior = Behavior::ORG;
  // Arg must always be an number
  OrgDirective(Behavior behavior, Argument arg);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  Argument argument;
};

struct ConditionalDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::ConditionalDirective);
  enum class Behavior { IF, ELSEIF, ELSE, ENDIF } behavior = Behavior::IF;
  // Use this ctor for ELSE/ENDIF
  explicit ConditionalDirective(Behavior behavior);
  // Use this ctor for if/else.
  ConditionalDirective(Behavior behavior, Argument arg);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  Argument argument;
};
static_assert(std::is_trivially_destructible_v<AlignDirective>);
static_assert(std::is_trivially_destructible_v<LiteralDirective>);
static_assert(std::is_trivially_destructible_v<BlockDirective>);
static_assert(std::is_trivially_destructible_v<EquateDirective>);
static_assert(std::is_trivially_destructible_v<SectionDirective>);
static_assert(std::is_trivially_destructible_v<OrgDirective>);
static_assert(std::is_trivially_destructible_v<ConditionalDirective>);
} // namespace pepp::tc

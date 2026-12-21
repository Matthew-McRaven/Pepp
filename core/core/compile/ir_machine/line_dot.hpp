#pragma once

#include <type_traits>
#include "core/compile/ir_machine/attr_argument.hpp"
#include "core/compile/ir_machine/attr_identifier.hpp"
#include "core/compile/ir_machine/attr_section.hpp"
#include "core/compile/ir_machine/attr_symbol.hpp"
#include "core/compile/ir_machine/line_base.hpp"

namespace pepp::tc {
enum class DotCommands {
  ALIGN,
  ASCII,
  ASCIZ,
  BLOCK,
  BYTE,
  EQUATE,
  HALF,
  ORG,
  SECTION,
  WORD,
  IF,
  ELSEIF,
  ELSE,
  ENDIF,
  INLINE_MACRO,
  END_MACRO, // Not a real directive in our IR, but used as a marker for unmatched .endm
  FIRST_USER
};

struct DotAlign : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::DotAlign);
  enum class Which { ByteCount, Pow2 } which;
  explicit DotAlign(Which kind, Argument arg);
  const AAttribute *attribute(int type) const override;
  std::optional<u64> object_size(u64 base_address) const override;
  int type() const override;
  Argument argument;
};

struct DotLiteral : public MachineIR { // ASCII, byte, word
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::DotLiteral);
  // Address2 is a 2-byte symbolic address (Pep/9 .ADDRSS).
  enum class Which { ASCII, Byte1, Byte2, Byte4, Address2 } which;
  DotLiteral(Which kind, Argument arg);
  const AAttribute *attribute(int type) const override;
  std::optional<u64> object_size(u64 base_address) const override;
  int type() const override;
  Argument argument;
};

struct DotBlock : public MachineIR { // Block
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::DotBlock);
  explicit DotBlock(Argument arg);
  const AAttribute *attribute(int type) const override;
  std::optional<u64> object_size(u64 base_address) const override;
  int type() const override;
  Argument argument;
};

struct DotEquate : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::DotEquate);
  DotEquate(SymbolDeclaration symbol, Argument arg);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  SymbolDeclaration symbol;
  Argument argument;
};

struct DotSection : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::DotSection);
  DotSection(Identifier name, SectionFlags flags);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  Identifier name;
  SectionFlags flags;
};

struct DotOrg : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::DotOrg);
  enum class Behavior { BURN, ORG } behavior = Behavior::ORG;
  // Arg must always be an number
  DotOrg(Behavior behavior, Argument arg);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  Argument argument;
};

struct DotConditional : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::DotConditional);
  enum class Behavior { IF, ELSEIF, ELSE, ENDIF } behavior = Behavior::IF;
  // Use this ctor for ELSE/ENDIF
  explicit DotConditional(Behavior behavior);
  // Use this ctor for if/else.
  DotConditional(Behavior behavior, Argument arg);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  Argument argument;
};
static_assert(std::is_trivially_destructible_v<DotAlign>);
static_assert(std::is_trivially_destructible_v<DotLiteral>);
static_assert(std::is_trivially_destructible_v<DotBlock>);
static_assert(std::is_trivially_destructible_v<DotEquate>);
static_assert(std::is_trivially_destructible_v<DotSection>);
static_assert(std::is_trivially_destructible_v<DotOrg>);
static_assert(std::is_trivially_destructible_v<DotConditional>);
} // namespace pepp::tc

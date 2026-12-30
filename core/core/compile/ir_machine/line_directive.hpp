#pragma once

#include <optional>
#include <string>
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
  // In bytes. Returns 1 for an argument of 0, as in GNU as.
  u64 alignment() const;
  const AAttribute *attribute(int type) const override;
  std::optional<u64> object_code_size(u64 base_address) const override;
  int type() const override;
  Argument argument;
};

struct LiteralDirective : public MachineIR { // ASCII, byte, word
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::LiteralDirective);
  // Address2 is a 2-byte symbolic address (Pep/9 .ADDRSS).
  enum class Which { ASCII, Byte1, Byte2, Byte4, Address2 } which;
  LiteralDirective(Which kind, Argument arg);
  const AAttribute *attribute(int type) const override;
  std::optional<u64> object_code_size(u64 base_address) const override;
  int type() const override;
  Argument argument;
};

struct BlockDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::BlockDirective);
  explicit BlockDirective(Argument arg);
  const AAttribute *attribute(int type) const override;
  std::optional<u64> object_code_size(u64 base_address) const override;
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
  // The argument must be a number.
  OrgDirective(Behavior behavior, Argument arg);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  Argument argument;
};

struct ConditionalDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::ConditionalDirective);
  enum class Behavior { IF, ELSEIF, ELSE, ENDIF } behavior = Behavior::IF;
  // For ELSE and ENDIF.
  explicit ConditionalDirective(Behavior behavior);
  // For IF and ELSEIF.
  ConditionalDirective(Behavior behavior, Argument arg);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  Argument argument;
};

// A source file. Later .loc directives select it by number, and a file without one gets an STT_FILE symbol.
struct FileDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::FileDirective);
  // The name must be a string.
  FileDirective(std::optional<u32> number, Argument name);
  // Returns the operands separated by spaces.
  std::string operands(bits::NumericEscapes numeric = bits::NumericEscapes::TwoHexDigits) const;
  const AAttribute *attribute(int type) const override;
  int type() const override;
  std::optional<u32> number;
  Argument name;
};

// The source location of the instructions up to the next .loc.
struct LocDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::LocDirective);
  LocDirective(u32 file, u32 line, std::optional<u32> column = std::nullopt);
  // Returns the operands separated by spaces.
  std::string operands() const;
  int type() const override;
  // The number assigned by a FileDirective.
  u32 file;
  // 1-based. 0 marks an instruction without a source line.
  u32 line;
  std::optional<u32> column;
};

// The size of a symbol (e.g., `.SIZE f, .-f`). Has no object_code_size(), so that a label targets the next line.
struct SizeDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::SizeDirective);
  SizeDirective(core::symbol::Entry *symbol, Argument size);
  // Returns the operands separated by a comma.
  std::string operands() const;
  const AAttribute *attribute(int type) const override;
  int type() const override;
  core::symbol::Entry *symbol;
  Argument size;
};
static_assert(std::is_trivially_destructible_v<AlignDirective>);
static_assert(std::is_trivially_destructible_v<LiteralDirective>);
static_assert(std::is_trivially_destructible_v<BlockDirective>);
static_assert(std::is_trivially_destructible_v<EquateDirective>);
static_assert(std::is_trivially_destructible_v<SectionDirective>);
static_assert(std::is_trivially_destructible_v<OrgDirective>);
static_assert(std::is_trivially_destructible_v<ConditionalDirective>);
static_assert(std::is_trivially_destructible_v<FileDirective>);
static_assert(std::is_trivially_destructible_v<LocDirective>);
static_assert(std::is_trivially_destructible_v<SizeDirective>);
} // namespace pepp::tc

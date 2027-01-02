#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include "core/compile/ir_machine/attr/symbol.hpp"
#include "core/compile/ir_machine/line/base.hpp"
#include "core/compile/ir_machine/operand.hpp"
#include "core/compile/ir_machine/section_flags.hpp"

namespace pepp::tc {
struct AlignDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::AlignDirective);
  enum class Which { ByteCount, Pow2 } which;
  explicit AlignDirective(Which kind, asmb::Operand arg);
  // In bytes. Returns 1 for an argument of 0, as in GNU as.
  u64 alignment() const;
  const asmb::Operand *directive_argument() const override { return &argument; }
  std::optional<u64> object_code_size(u64 base_address) const override;
  int type() const override;
  asmb::Operand argument;
};

struct LiteralDirective : public MachineIR { // ASCII, byte, word
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::LiteralDirective);
  // Address2 is a 2-byte symbolic address (Pep/9 .ADDRSS).
  enum class Which { ASCII, Byte1, Byte2, Byte4, Address2 } which;
  LiteralDirective(Which kind, asmb::Operand arg);
  const asmb::Operand *directive_argument() const override { return &argument; }
  std::optional<u64> object_code_size(u64 base_address) const override;
  int type() const override;
  asmb::Operand argument;
};

struct BlockDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::BlockDirective);
  explicit BlockDirective(asmb::Operand arg);
  const asmb::Operand *directive_argument() const override { return &argument; }
  std::optional<u64> object_code_size(u64 base_address) const override;
  int type() const override;
  asmb::Operand argument;
};

struct EquateDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::EquateDirective);
  EquateDirective(SymbolDeclaration symbol, asmb::Operand arg);
  const AAttribute *attribute(int type) const override;
  const asmb::Operand *directive_argument() const override { return &argument; }
  int type() const override;
  SymbolDeclaration symbol;
  asmb::Operand argument;
};

struct SectionDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::SectionDirective);
  // The name must outlive the line.
  SectionDirective(std::string_view name, SectionFlags flags);
  int type() const override;
  std::string_view name;
  SectionFlags flags;
};

struct OrgDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::OrgDirective);
  enum class Which { BURN, ORG } which;
  // The argument must be a number.
  OrgDirective(Which which, asmb::Operand arg);
  const asmb::Operand *directive_argument() const override { return &argument; }
  int type() const override;
  asmb::Operand argument;
};

struct ConditionalDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::ConditionalDirective);
  enum class Which { IF, ELSEIF, ELSE, ENDIF } which;
  // For ELSE and ENDIF.
  explicit ConditionalDirective(Which which);
  // For IF and ELSEIF.
  ConditionalDirective(Which which, asmb::Operand arg);
  const asmb::Operand *directive_argument() const override { return &argument; }
  int type() const override;
  asmb::Operand argument;
};

// A source file. Later .loc directives select it by number, and a file without one gets an STT_FILE symbol.
struct FileDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::FileDirective);
  FileDirective(std::optional<u32> number, asmb::String name);
  // Returns the operands separated by spaces.
  std::string operands(bits::NumericEscapes numeric = bits::NumericEscapes::TwoHexDigits) const;
  int type() const override;
  std::optional<u32> number;
  asmb::String name;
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
  SizeDirective(core::symbol::Entry *symbol, asmb::Operand size);
  // Returns the operands separated by a comma.
  std::string operands() const;
  const asmb::Operand *directive_argument() const override { return &size; }
  int type() const override;
  core::symbol::Entry *symbol;
  asmb::Operand size;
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

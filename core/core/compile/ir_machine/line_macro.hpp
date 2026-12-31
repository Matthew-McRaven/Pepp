#pragma once

#include <span>
#include <string_view>
#include <type_traits>
#include "core/compile/ir_machine/line_base.hpp"

namespace pepp::tc {
struct MacroDefinition;
struct MacroInstantiation : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::MacroInstantiation);
  explicit MacroInstantiation(const MacroDefinition *d, std::span<const std::string_view> args);
  int type() const override;
  std::span<MachineIR *const> children() const override;
  const MacroDefinition *macro;
  std::span<const std::string_view> arguments;
  std::span<MachineIR *const> lines;
};

struct InlineMacroDefinition : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::MacroDefinition);
  explicit InlineMacroDefinition(std::string_view name, std::span<const std::string_view> parameters);
  int type() const override;
  std::string_view name;
  std::span<const std::string_view> parameters;
  std::string_view body;
  // The raw text of the definition, including the .MACRO and .ENDM
  std::string_view source;
  const MacroDefinition *macro = nullptr;
};
static_assert(std::is_trivially_destructible_v<MacroInstantiation>);
static_assert(std::is_trivially_destructible_v<InlineMacroDefinition>);
} // namespace pepp::tc

#pragma once

#include <span>
#include <string_view>
#include <type_traits>
#include "core/compile/ir_machine/line_base.hpp"

namespace pepp::tc {
struct MacroDefinition;
struct MacroInstantiation : public LinearIR {
  static constexpr int TYPE = static_cast<int>(LinearIRType::MacroInstantiation);
  explicit MacroInstantiation(const MacroDefinition *d, std::span<const std::string_view> args);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  std::span<LinearIR *const> children() const override;
  // Do not expose via attibutes because I do not expect to do any pattern matching against this node.
  // I expoect usage will always check against the macro type and then static_cast.
  const MacroDefinition *macro;
  std::span<const std::string_view> arguments;
  std::span<LinearIR *const> lines;
};

struct InlineMacroDefinition : public LinearIR {
  static constexpr int TYPE = static_cast<int>(LinearIRType::MacroDefinition);
  explicit InlineMacroDefinition(std::string_view name, std::span<const std::string_view> args);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  std::string_view name;
  std::span<const std::string_view> arguments;
  std::string_view body;
  // The raw text of the definition, including the .MACRO and .ENDM
  std::string_view source;
  const MacroDefinition *macro = nullptr;
};
static_assert(std::is_trivially_destructible_v<MacroInstantiation>);
static_assert(std::is_trivially_destructible_v<InlineMacroDefinition>);
} // namespace pepp::tc

#include "line_macro.hpp"

pepp::tc::MacroInstantiation::MacroInstantiation(const MacroDefinition *d, std::span<const std::string_view> args)
    : macro(d), arguments(args) {}

int pepp::tc::MacroInstantiation::type() const { return TYPE; }

std::span<pepp::tc::MachineIR *const> pepp::tc::MacroInstantiation::children() const { return lines; }

const pepp::tc::AAttribute *pepp::tc::MacroInstantiation::attribute(int type) const { return MachineIR::attribute(type); }

pepp::tc::InlineMacroDefinition::InlineMacroDefinition(std::string_view name,
                                                       std::span<const std::string_view> parameters)
    : name(name), parameters(parameters) {}

int pepp::tc::InlineMacroDefinition::type() const { return TYPE; }

const pepp::tc::AAttribute *pepp::tc::InlineMacroDefinition::attribute(int type) const {
  return MachineIR::attribute(type);
}

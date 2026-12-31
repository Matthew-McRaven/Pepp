#include "core/compile/ir_machine/line_base.hpp"
#include "core/compile/ir_machine/attr_base.hpp"

const pepp::tc::AAttribute *pepp::tc::MachineIR::attribute(int type) const {
  for (const AAttributeListNode *it = extended_attributes; it != nullptr; it = it->next)
    if (it->attr->type() == type) return it->attr;
  return nullptr;
}

std::optional<u64> pepp::tc::MachineIR::object_code_size(u64) const { return std::nullopt; }

const pepp::tc::asmb::Operand *pepp::tc::MachineIR::directive_argument() const { return nullptr; }

std::span<pepp::tc::MachineIR *const> pepp::tc::MachineIR::children() const { return {}; }

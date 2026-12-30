#include "core/compile/ir_machine/line_base.hpp"
#include <utility>
#include "core/compile/ir_machine/attr_base.hpp"

const pepp::tc::AAttribute *pepp::tc::MachineIR::attribute(int type) const {
  for (AAttributeListNode *it = extended_attributes; it != nullptr; it = it->next)
    if (it->attr->type() == type) return it->attr;
  return nullptr;
}

pepp::tc::AAttribute *pepp::tc::MachineIR::attribute(int type) {
  return const_cast<AAttribute *>(std::as_const(*this).attribute(type));
}

void pepp::tc::MachineIR::insert_node(bts::ObjectArena &arena, AAttribute &attr) {
  auto *link = &extended_attributes;
  for (; *link != nullptr && (*link)->attr->type() < attr.type(); link = &(*link)->next);
  auto *node = arena.make<AAttributeListNode>();
  node->attr = &attr;
  node->next = *link;
  *link = node;
}

std::optional<u64> pepp::tc::MachineIR::object_code_size(u64) const { return std::nullopt; }

std::span<pepp::tc::MachineIR *const> pepp::tc::MachineIR::children() const { return {}; }

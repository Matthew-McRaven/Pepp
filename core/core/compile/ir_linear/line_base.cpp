#include "core/compile/ir_linear/line_base.hpp"
#include <utility>
#include "core/compile/ir_linear/attr_base.hpp"

const pepp::tc::AAttribute *pepp::tc::LinearIR::attribute(int type) const {
  for (AAttributeListNode *it = extended_attributes; it != nullptr; it = it->next)
    if (it->attr->type() == type) return it->attr;
  return nullptr;
}

pepp::tc::AAttribute *pepp::tc::LinearIR::attribute(int type) {
  return const_cast<AAttribute *>(std::as_const(*this).attribute(type));
}

void pepp::tc::LinearIR::insert_node(bts::ObjectArena &arena, AAttribute &attr) {
  auto *link = &extended_attributes;
  for (; *link != nullptr && (*link)->attr->type() < attr.type(); link = &(*link)->next);
  auto *node = arena.make<AAttributeListNode>();
  node->attr = &attr;
  node->next = *link;
  *link = node;
}

std::optional<u64> pepp::tc::LinearIR::object_size(u64) const { return std::nullopt; }

std::span<const std::shared_ptr<pepp::tc::LinearIR>> pepp::tc::LinearIR::children() const { return {}; }

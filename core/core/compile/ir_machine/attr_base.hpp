#pragma once

namespace pepp::tc {
struct AAttribute {
  enum class Type { Comment, Argument, SymbolDeclaration, LocationCounterDeclaration, DebugScope };
  virtual int type() const = 0;

protected:
  // The arena destroys each attribute through its concrete type, so the base needs no virtual destructor.
  ~AAttribute() = default;
};

struct AAttributeListNode {
  AAttributeListNode *next = nullptr;
  const AAttribute *attr = nullptr;
};

} // namespace pepp::tc

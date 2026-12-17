#pragma once
#include <memory>

namespace pepp::tc {
enum class Type {
  Invalid = 0,
  Identifier,
  Comment,
  Argument,
  SymbolDeclaration,
  LocationCounterDeclaration,
  SectionFlags,
  FirstUser
};

struct AAttribute {
  virtual int type() const = 0;

protected:
  // The arena destroys each attribute through its concrete type, so the base needs no virtual destructor.
  ~AAttribute() = default;
};

struct AAttributeListNode {
  AAttributeListNode *next = nullptr;
  AAttribute *attr = nullptr;
};

} // namespace pepp::tc

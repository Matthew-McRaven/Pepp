#pragma once
#include <QtCore>
#include <elfio/elfio.hpp>
#include "sim/debug/expr_rtti.hpp"
#include "sim/debug/stack_ops.hpp"
#include "toolchain/symbol/entry.hpp"

namespace pas::obj::common {
struct DebugInfo {
  std::shared_ptr<pepp::debug::types::TypeInfo> typeInfo; // Type information for the debug session.
  QMap<quint32, pepp::debug::CommandFrame> commands;      // Maps address to command packets.
  operator QStringList() const;
};

inline DebugInfo readDebugCommands(ELFIO::elfio &) { return {}; }

} // namespace pas::obj::common

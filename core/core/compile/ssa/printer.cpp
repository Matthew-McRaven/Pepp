/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * Portions of this file are derived from QBE under the MIT License.
 *
 * (c) 2015-2026 Quentin Carbonneaux <quentin@c9x.me>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "core/compile/ssa/printer.hpp"
#include <ranges>
#include <span>
#include <unordered_set>
#include <vector>
#include "fmt/format.h"
#include "fmt/ranges.h"

namespace pepp::tc::ssa {

namespace {
// The context for printing one function.
struct Printer {
  const Function &fn;
  const Module &module;
  // Indexed by TmpID. Index 0 is unused.
  std::vector<std::string> tmp_names;
};

// Returns a unique name for each temporary. If a temporary has no name or repeats an earlier name, append a period and
// its TmpID, as newtmp() in QBE appends a counter.
std::vector<std::string> tmp_names(const Function &fn, const Module &module) {
  std::vector<std::string> ret(fn.tmps.size());
  std::unordered_set<std::string> taken;
  for (u32 id = 1; id < fn.tmps.size(); ++id) {
    std::string text{module.names.text(fn.tmps[id].name)};
    while (text.empty() || taken.contains(text)) text = fmt::format("{}.{}", text, id);
    ret[id] = *taken.insert(std::move(text)).first;
  }
  return ret;
}

// Print every digit needed to read a floating-point value back. The %f in printcon() of QBE drops digits.
std::string to_string(const Con &con, const Module &module) {
  if (const auto *integer = std::get_if<i64>(&con.value)) return fmt::format("{}", *integer);
  else if (const auto *single = std::get_if<float>(&con.value)) return fmt::format("s_{}", *single);
  else if (const auto *wide = std::get_if<double>(&con.value)) return fmt::format("d_{}", *wide);
  else if (const auto *address = std::get_if<SymbolAddress>(&con.value)) {
    const auto offset = address->offset ? fmt::format("{:+}", address->offset) : "";
    return fmt::format("${}{}", module.names.text(address->symbol), offset);
  }
  return "UNDEF";
}

std::string to_string(const Printer &printer, Ref ref) {
  switch (ref.kind) {
  case RefKind::Tmp: return "%" + printer.tmp_names[ref.index];
  case RefKind::Con: return to_string(printer.fn.cons[ref.index], printer.module);
  case RefKind::Int: return fmt::format("{}", ref.int_value());
  // Nothing creates a Ref of these kinds yet.
  case RefKind::Type:
  case RefKind::Slot:
  case RefKind::Call:
  case RefKind::Mem: break;
  }
  return {};
}

// Returns the text form of the operation (e.g., cslt.i16, store.i8, alloc4).
std::string to_string(const Operation &operation) {
  const auto &info = op_info(operation.op);
  switch (info.format) {
  case OperationFormat::Compare:
    return fmt::format("{}{}.{}", info.name, predicate_name(operation.predicate()), to_string(operation.type()));
  case OperationFormat::Alignment: return fmt::format("{}{}", info.name, operation.alignment());
  case OperationFormat::Type:
    if (operation.type().bits != 0) return fmt::format("{}.{}", info.name, to_string(operation.type()));
    break;
  case OperationFormat::None: break;
  }
  return std::string{info.name};
}

std::string label(const Printer &printer, const Block &block) {
  return fmt::format("@{}", printer.module.names.text(block.name));
}

std::string operand_list(std::span<const std::string> operands) {
  return operands.empty() ? "" : fmt::format(" {}", fmt::join(operands, ", "));
}

std::string to_string(const Printer &printer, const Phi &phi) {
  const auto incoming = [&](const PhiArg &arg) {
    return fmt::format("{} {}", label(printer, *arg.from), to_string(printer, arg.value));
  };
  return fmt::format("\t{} ={} phi {}\n", to_string(printer, Ref::tmp(phi.to)), to_string(phi.cls),
                     fmt::join(phi.args | std::views::transform(incoming), ", "));
}

std::string to_string(const Printer &printer, const Ins &ins) {
  const auto result = ins.to ? fmt::format("{} ={} ", to_string(printer, ins.to), to_string(ins.cls)) : "";
  std::vector<std::string> operands;
  for (const Ref arg : ins.args)
    if (arg) operands.push_back(to_string(printer, arg));
  return fmt::format("\t{}{}{}\n", result, to_string(ins.op), operand_list(operands));
}

std::string to_string(const Printer &printer, const Jump &jump) {
  std::vector<std::string> operands;
  if (jump.arg) operands.push_back(to_string(printer, jump.arg));
  for (const Block *target : jump.successors()) operands.push_back(label(printer, *target));
  const auto suffix = jump.type.bits != 0 ? "." + to_string(jump.type) : "";
  return fmt::format("\t{}{}{}\n", jump_info(jump.op).name, suffix, operand_list(operands));
}

std::string to_string(const Printer &printer, const Block &block, const Block *next) {
  auto ret = label(printer, block) + "\n";
  for (const Phi &phi : block.phis) ret += to_string(printer, phi);
  for (const Ins &ins : block.ins) ret += to_string(printer, ins);
  const bool falls_through = block.jump.op == JumpOp::Jmp && block.jump.targets[0] == next;
  if (block.jump.op != JumpOp::None && !falls_through) ret += to_string(printer, block.jump);
  return ret;
}
} // namespace

std::string to_string(const Function &fn, const Module &module) {
  const Printer printer{fn, module, tmp_names(fn, module)};
  auto ret = fmt::format("function ${}() {{\n", module.names.text(fn.name));
  for (std::size_t i = 0; i < fn.blocks.size(); ++i)
    ret += to_string(printer, *fn.blocks[i], i + 1 < fn.blocks.size() ? fn.blocks[i + 1] : nullptr);
  return ret + "}\n";
}

} // namespace pepp::tc::ssa

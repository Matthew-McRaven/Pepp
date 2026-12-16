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
 */

#include "core/compile/ssa/verifier.hpp"
#include <algorithm>
#include "fmt/format.h"

namespace pepp::tc::ssa {

std::vector<VerifierError> verify(const Function &fn, const Module &module) {
  if (fn.blocks.empty()) return {{VerifierErrorCode::Block_Expected}};
  std::vector<VerifierError> ret;
  for (const Block *block : fn.blocks) {
    const auto report = [&](VerifierErrorCode code, std::optional<u32> ins, std::string_view argument = {}) {
      ret.push_back({code, block, ins, std::string(argument)});
    };
    const auto tmp_name = [&](TmpID tmp) { return module.names.text(fn.tmps[tmp.value].name); };
    for (auto it = block->params.begin(); it != block->params.end(); ++it)
      if (std::ranges::contains(block->params.begin(), it, *it))
        report(VerifierErrorCode::Parameter_Repeated, std::nullopt, tmp_name(*it));
    if (block == fn.start()) {
      const auto params = fn.signature.params;
      if (block->params.size() != params.size())
        report(VerifierErrorCode::Parameter_Count, std::nullopt, module.names.text(block->name));
      else
        for (std::size_t i = 0; i < params.size(); ++i)
          if (fn.tmps[block->params[i].value].cls != promoted_class(params[i].type))
            report(VerifierErrorCode::Parameter_Mismatch, std::nullopt, tmp_name(block->params[i]));
    }

    const Jump &jump = block->jump;
    const auto jump_ins = static_cast<u32>(block->ins.size());
    if (jump.op == JumpOp::None) report(VerifierErrorCode::Jump_Expected, jump_ins, module.names.text(block->name));
    if (jump.op == JumpOp::Ret && static_cast<bool>(jump.arg) != (fn.signature.result.type.bits != 0))
      report(VerifierErrorCode::Return_Mismatch, jump_ins);
    for (const BlockCall &target : jump.successors()) {
      const Block *to = target.block;
      // Only a block placed in this function sits at its id in fn.blocks.
      if (!to || to->id >= fn.blocks.size() || fn.blocks[to->id] != to)
        report(VerifierErrorCode::Block_Invalid, jump_ins);
      else if (to == fn.start()) report(VerifierErrorCode::Start_Targeted, jump_ins, module.names.text(to->name));
      else if (target.args.size() != to->params.size())
        report(VerifierErrorCode::Argument_Count, jump_ins, module.names.text(to->name));
    }
  }
  return ret;
}

std::string to_string(VerifierErrorCode code, std::string_view argument) {
  switch (code) {
  case VerifierErrorCode::Block_Invalid: return "A jump target is not a block of the function";
  case VerifierErrorCode::Start_Targeted: return fmt::format("A jump cannot target the start block ^{}", argument);
  case VerifierErrorCode::Argument_Count: return fmt::format("Wrong number of arguments for ^{}", argument);
  case VerifierErrorCode::Return_Mismatch: return "A ret must have a value if and only if the function has a result";
  case VerifierErrorCode::Block_Expected: return "A function must have a block";
  case VerifierErrorCode::Jump_Expected: return fmt::format("Block ^{} has no jump", argument);
  case VerifierErrorCode::Parameter_Count: return fmt::format("Wrong number of parameters for ^{}", argument);
  case VerifierErrorCode::Parameter_Mismatch:
    return fmt::format("The class of parameter %{} does not match the signature", argument);
  case VerifierErrorCode::Parameter_Repeated: return fmt::format("Repeated parameter %{}", argument);
  }
  return {};
}

} // namespace pepp::tc::ssa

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
#include "fmt/format.h"

namespace pepp::tc::ssa {

std::vector<VerifierError> verify(const Function &fn, const Module &module) {
  std::vector<VerifierError> ret;
  for (const Block *block : fn.blocks) {
    const Jump &jump = block->jump;
    const auto report = [&](VerifierErrorCode code, std::string_view argument = {}) {
      ret.push_back({code, block, static_cast<u32>(block->ins.size()), std::string(argument)});
    };
    if (jump.op == JumpOp::Ret && static_cast<bool>(jump.arg) != (fn.signature.result.type.bits != 0))
      report(VerifierErrorCode::Return_Mismatch);
    for (const BlockCall &target : jump.successors()) {
      const Block *to = target.block;
      // Only a block placed in this function sits at its id in fn.blocks.
      if (!to || to->id >= fn.blocks.size() || fn.blocks[to->id] != to) report(VerifierErrorCode::Block_Invalid);
      else if (to == fn.start()) report(VerifierErrorCode::Start_Targeted, module.names.text(to->name));
      else if (target.args.size() != to->params.size())
        report(VerifierErrorCode::Argument_Count, module.names.text(to->name));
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
  }
  return {};
}

} // namespace pepp::tc::ssa

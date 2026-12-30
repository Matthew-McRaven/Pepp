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
#pragma once

#include <array>
#include <utility>
#include "core/compile/ir_tac/module.hpp"
#include "core/compile/ir_tac/tac_counters.hpp"
#include "core/compile/remarks/pass_log.hpp"

namespace pepp::tc::tac {

class PassContext;

// A caller's count includes the count of each callee inlined into it.
enum class InlineFunctionsCounter : u32 {
  CallsInlined = first_pass_counter,
  Count,
};

inline constexpr auto inline_functions_counter_names = pass_counter_names<InlineFunctionsCounter>("calls_inlined");

enum class InlineFunctionsRemark : u32 {
  Inlined,
  // The callee is internal, and the call is its only use.
  InlinedSoleCall,
  NoInline,
  Recursive,
  CommonLinkage,
  Variadic,
  SignatureMismatch,
  AggregateTooLarge,
  DynamicAlloc,
  TooCostly,
  Count,
};

// Indexed by InlineFunctionsRemark. The arguments are the callee's name, its cost and the cost threshold.
inline constexpr auto inline_functions_remark_infos = std::to_array<remarks::RemarkInfo>({
    {remarks::RemarkType::Passed, "Inlined", "@{} inlined with cost {} and threshold {}"},
    {remarks::RemarkType::Passed, "Inlined", "@{} inlined with cost {} as its only use"},
    {remarks::RemarkType::Missed, "NoInline", "@{} not inlined because it has the noinline attribute"},
    {remarks::RemarkType::Missed, "Recursive", "@{} not inlined because it is recursive"},
    {remarks::RemarkType::Missed, "CommonLinkage",
     "@{} not inlined because the linker may pick another common definition"},
    {remarks::RemarkType::Missed, "Variadic", "@{} not inlined because it takes variable arguments"},
    {remarks::RemarkType::Missed, "SignatureMismatch",
     "@{} not inlined because the call's signature differs from the definition's"},
    {remarks::RemarkType::Missed, "AggregateTooLarge",
     "@{} not inlined because an aggregate is too large for one blit"},
    {remarks::RemarkType::Missed, "DynamicAlloc", "@{} not inlined because it has a non-static alloc"},
    {remarks::RemarkType::Missed, "TooCostly", "@{} not inlined because its cost {} exceeds the threshold {}"},
});
static_assert(inline_functions_remark_infos.size() == std::to_underlying(InlineFunctionsRemark::Count),
              "inline_functions: give every InlineFunctionsRemark an entry");

// Inlines calls, after LLVM's inliner. Inlines an internal function used by one call at any size, and other callees up
// to a cost threshold. Removes each internal function once it inlines every use.
void inline_functions(Module &module, PassContext &context);

} // namespace pepp::tc::tac

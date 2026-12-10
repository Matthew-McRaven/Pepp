/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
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
#include <catch.hpp>
#include <memory>
#include <utility>
#include <vector>

#include "core/sim/debugger/tvm_apply_backend.hpp"
#include "core/sim/debugger/tvm_interpreter.hpp"
#include "core/sim/debugger/tvm_tracebuffer.hpp"

TEST_CASE("tvm::Interpreter: CCB opcode", "[scope:core][scope:core.dbg][kind:unit][arch:*]") {
  auto mgr = std::make_shared<pepp::bts::BufferManager>();
  using namespace tvm::EncodedOp;
  using M = tvm::RegMask;
  using CC = tvm::ConditionCode;
  tvm::TraceBuffer tb(mgr);
  constexpr Device::ID S{1};
  auto body = [&](auto enc) { tb.emit_body(S, {enc.data(), enc.size()}); };
  const tvm::Flags zero{0x02}, failed{0x82};

  SECTION("AssertBackend collects failed assertions") {
    tvm::Interpreter blaster(mgr, std::make_unique<tvm::AssertBackend>(mgr));
    tb.begin(S);
    body(LMR_of<false>(std::pair{M::FLAGS, u16(zero.as_u8())}));
    body(CCB{CC::E, 7}.encode());
    body(CCB{CC::L, 0x10009}.encode());
    // A failed access fails every condition except F.
    body(LMR_of<false>(std::pair{M::FLAGS, u16(failed.as_u8())}));
    body(CCB{CC::E, 11}.encode());
    body(CCB{CC::F, 13}.encode());
    blaster.run(tb.commit(S));
    CHECK(blaster.stop_cause() == tvm::StopCause::None);
    const auto &backend = dynamic_cast<const tvm::AssertBackend &>(blaster.backend());
    CHECK(std::vector<u32>(backend.failures().begin(), backend.failures().end()) == std::vector<u32>{0x10009, 11});
  }
  SECTION("Other backends refuse a failed assertion") {
    tvm::Interpreter blaster(mgr, std::make_unique<tvm::ApplyBackend>(mgr));
    tb.begin(S);
    body(LMR_of<false>(std::pair{M::FLAGS, u16(zero.as_u8())}));
    body(CCB{CC::E, 1}.encode());
    body(CCB{CC::G, 2}.encode());
    blaster.run(tb.commit(S));
    CHECK(blaster.stop_cause() == tvm::StopCause::Unimplemented);
  }
}

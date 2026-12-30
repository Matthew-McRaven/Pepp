/*
 * /Copyright (c) 2026. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include <catch.hpp>
#include <stdexcept>
#include <string>
#include <vector>
#include "core/arch/pep/isa/pep10.hpp"
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/arch/pepx/isa/pep10.hpp"

TEST_CASE("New Pep/10 architeture definition matches old definitions") {
  SECTION("Number of mnemonics") {
    using Old = isa::Pep10;
    CHECK(pep::pep10::instructions.size() == Old::mnemonics().size());
    for (const auto &row : pep::pep10::instructions) {
      INFO(std::string{row.mnemonic});
      const auto mn = Old::parseMnemonic(std::string{row.mnemonic});
      REQUIRE(mn != Old::Mnemonic::INVALID);
      CHECK(Old::opcode(mn) == row.base);
    }
  }
  SECTION("Mnemonic list, help text, and call classification") {
    using Old = isa::Pep10;
    const auto names = pep::mnemonics(pep::pep10::instructions);
    CHECK(std::vector<std::string>(names.begin(), names.end()) == Old::mnemonics());
    for (const auto &row : pep::pep10::instructions) {
      INFO(std::string{row.mnemonic});
      const auto mn = Old::parseMnemonic(std::string{row.mnemonic});
      CHECK(pep::describe(pep::pep10::descriptions, row.mnemonic) == Old::describeMnemonicUsingPlaceholders(mn));
      CHECK(pep::specifier_with_placeholders(row) == Old::instructionSpecifierWithPlaceholders(mn));
      CHECK(pep::is_call(row.behavior) == Old::isCall(mn));
      CHECK(pep::is_trap(row.behavior) == Old::isTrap(mn));
    }
  }
  SECTION("Register numbers") {
    CHECK(static_cast<u8>(pep::Register::A) == static_cast<u8>(isa::Pep10::Register::A));
    CHECK(static_cast<u8>(pep::Register::X) == static_cast<u8>(isa::Pep10::Register::X));
    CHECK(static_cast<u8>(pep::Register::SP) == static_cast<u8>(isa::Pep10::Register::SP));
    CHECK(static_cast<u8>(pep::Register::PC) == static_cast<u8>(isa::Pep10::Register::PC));
    CHECK(static_cast<u8>(pep::Register::IS) == static_cast<u8>(isa::Pep10::Register::IS));
    CHECK(static_cast<u8>(pep::Register::OS) == static_cast<u8>(isa::Pep10::Register::OS));
    CHECK(static_cast<u8>(pep::StatusBit::N) == static_cast<u8>(isa::Pep10::CSR::N));
  CHECK(static_cast<u8>(pep::StatusBit::Z) == static_cast<u8>(isa::Pep10::CSR::Z));
  CHECK(static_cast<u8>(pep::StatusBit::V) == static_cast<u8>(isa::Pep10::CSR::V));
  CHECK(static_cast<u8>(pep::StatusBit::C) == static_cast<u8>(isa::Pep10::CSR::C));
}
  SECTION("Opcode planes") {
    using B = pep::SharedOpBehavior;
    STATIC_REQUIRE(pep::pep10::opcode_plane[0xC5].behavior == B::LDW);
    for (int it = 0; it < 256; it++) {
      INFO("opcode " << it);
      const auto &now = pep::pep10::opcode_plane[it];
      const auto &old = isa::Pep10::opcode_plane[it];
      CHECK(now.behavior == old.behavior);
      if (now.behavior == B::INVALID || now.behavior == B::UNIMPL) continue;
      // The old plane marks SCALL unary while the new one fetches its operand specifier as immediate.
      if (now.behavior == B::SCALL) CHECK(now.addr_mode == pep::AddrMode::I);
      else CHECK(now.addr_mode == old.addr);
      // The old plane spells "no register" as either -1 or Register::INVALID.
      if (now.target != pep::Register::INVALID) CHECK(static_cast<u8>(now.target) == old.target);
    }
  }
  SECTION("Instruction specifiers") {
    const auto *ldwa = pep::row_of(pep::pep10::instructions, "LDWA");
    REQUIRE(ldwa != nullptr);
    CHECK(pep::encode(*ldwa, pep::AddrMode::S) == 0xC3);
    CHECK(pep::encode(*pep::row_of(pep::pep10::instructions, "ASLA"), pep::AddrMode::Unary) == 0x1A);
    CHECK(pep::pep10::dialect().mnemonics.find("LDWA")->second.row == ldwa);
  }
}

TEST_CASE("DWARF number of an invalid Pep register", "[scope:core][scope:core.arch][kind:unit][arch:*][!throws]") {
  CHECK_THROWS_AS(pep::dwarf_register_number(pep::Register::INVALID), std::logic_error);
}

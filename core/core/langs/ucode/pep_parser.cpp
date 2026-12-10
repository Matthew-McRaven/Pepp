/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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
#include "core/langs/ucode/pep_parser.hpp"
#include <fmt/format.h>
#include <memory>
#include <unordered_set>
#include <utility>
#include <vector>
#include "core/compile/lex/buffer.hpp"
#include "core/ds/string_compare.hpp"
#include "core/langs/ucode/pep_lexer.hpp"
#include "core/langs/ucode/pep_tokens.hpp"

namespace {
using namespace pepp::tc::lex;
// Must hide the Integer template from core/integers.h.
using pepp::tc::lex::Integer;
using pep::uarch::SignalKind;
using Format = Integer::Format;

// Signals before the semicolon form group 0, and clocks after it form group 1.
constexpr int group_of(SignalKind kind) { return kind == SignalKind::Clock ? 1 : 0; }
constexpr int group_count = 2;

class Parser {
public:
  Parser(std::string &&source, const pep::uarch::Description &desc)
      : _desc(desc),
        _lexer(std::make_shared<std::unordered_set<std::string>>(), pepp::tc::support::SeekableData{std::move(source)}),
        _buf(&_lexer) {}
  pep::ucode::Program parse();

private:
  // Returns false and sets error if the line is malformed.
  bool parse_line(pep::ucode::Line &line, std::string &error);
  // Parse one item of a UnitPre or UnitPost line.
  bool parse_test(pep::ucode::Line &line, std::string &error);
  // Parse one signal of a code line, after its name.
  bool parse_signal(pep::ucode::Line &line, const pep::uarch::SignalDefinition &def, std::string &error);

  const pep::uarch::Description &_desc;
  MicroLexer _lexer;
  Buffer _buf;
  int _group = 0, _signals_in_group = 0;
};

pep::ucode::Program Parser::parse() {
  using pep::uarch::Signal;
  pep::ucode::Program ret;
  u16 address = 0;
  while (_buf.input_remains()) {
    pep::ucode::Line line;
    std::string error;
    const u32 row = _lexer.current_location().row;
    if (!parse_line(line, error)) {
      ret.errors.push_back({_lexer.synchronize().lower().row, error});
      continue;
    } else if (line.controls.is_enabled(Signal::MemRead) && line.controls.is_enabled(Signal::MemWrite)) {
      ret.errors.push_back({row, "Cannot set both MemRead and MemWrite"});
      continue;
    }
    if (pep::ucode::is_code_line(line)) line.address = address++;
    ret.lines.emplace_back(std::move(line));
  }
  return ret;
}

bool Parser::parse_line(pep::ucode::Line &line, std::string &error) {
  using Type = pep::ucode::Line::Type;
  _group = _signals_in_group = 0;
  Checkpoint cp(_buf);
  while (_buf.input_remains()) {
    if (_buf.count_matched_tokens() == 0 && _buf.match<LineNumber>()) continue;
    else if (line.type != Type::Code) {
      if (!parse_test(line, error)) return false;
      // Require a comma, comment, or end of line after each test (e.g., Mem[0x1]=7 X=2 is an error).
      if (_buf.match_literal(",") || !_buf.input_remains()) continue;
      else if (_buf.match<Empty>()) return true;
      else if (auto comment = _buf.match<InlineComment>(); comment) line.comment = std::string{comment->view()};
      else return error = "Expected comma, comment, or end of line after test", false;
    } else if (_buf.count_matched_tokens() == 0 && _buf.match<UnitPre>()) line.type = Type::Pre;
    else if (_buf.count_matched_tokens() == 0 && _buf.match<UnitPost>()) line.type = Type::Post;
    else if (_buf.match<SymbolDeclaration>()) return error = "Symbols are forbidden", false;
    else if (_buf.match_literal(";")) {
      _signals_in_group = 0;
      if (++_group >= group_count) return error = "Unexpected semicolon", false;
    } else if (auto id = _buf.match<Identifier>(); id) {
      const auto def = pep::uarch::find_signal(_desc, id->view());
      if (!def) return error = fmt::format("Unknown signal: {}", id->view()), false;
      else if (!parse_signal(line, *def, error)) return false;
      // Require a separator, comment, or end of line after each signal (e.g., A=7 B=2 is an error).
      if (auto comment = _buf.match<InlineComment>(); comment) line.comment = std::string{comment->view()};
      else if (_buf.peek_literal(";") || _buf.match_literal(",") || _buf.peek<Empty>() || !_buf.input_remains())
        continue;
      else return error = "Expected comma, semicolon, comment, or end of line after signal", false;
    } else if (auto comment = _buf.match<InlineComment>(); comment) line.comment = std::string{comment->view()};
    else if (_buf.match<Empty>()) return true;
    else return error = fmt::format("Unexpected token: {}", _buf.peek()->to_string()), false;
  }
  return true;
}

bool Parser::parse_signal(pep::ucode::Line &line, const pep::uarch::SignalDefinition &def, std::string &error) {
  // A signal may skip ahead to a later group only if it is the first signal of its group.
  if (const auto group = group_of(def.kind); group != _group) {
    if (_signals_in_group == 0 && group > _group) _group = group;
    else return error = fmt::format("Unexpected signal: {}", def.name), false;
  }
  if (line.controls.is_enabled(def.signal)) return error = fmt::format("Signal already defined: {}", def.name), false;
  _signals_in_group++;
  if (def.kind != SignalKind::Value) {
    line.controls.set(def.signal, 1);
    return true;
  }

  if (!_buf.match_literal("=")) return error = "Expected '=' after signal", false;
  else if (_buf.match<Identifier>()) return error = "Signal does not allow symbolic argument", false;
  const auto value = _buf.match<Integer>();
  if (!value || value->format != Format::UnsignedDec) return error = "Expected value for signal", false;
  else if (value->value >= (1u << def.bit_width)) return error = "Signal value too large", false;
  line.controls.set(def.signal, static_cast<u8>(value->value));
  return true;
}

bool Parser::parse_test(pep::ucode::Line &line, std::string &error) {
  const auto id = _buf.match<Identifier>();
  if (!id) return error = "Expected identifier after pre/post unit", false;
  // Mem[address]=value
  if (pepp::bts::ci_eq{}(id->view(), "mem")) {
    if (!_buf.match_literal("[")) return error = "Expected '[' after 'Mem'", false;
    const auto address = _buf.match<Integer>();
    if (!address) return error = "Expected address after '['", false;
    else if (address->format != Format::Hex) return error = "Address must be hexadecimal", false;
    else if (address->value > 0xFFFF) return error = "Address out of range", false;
    else if (!_buf.match_literal("]")) return error = "Expected ']' after address", false;
    else if (!_buf.match_literal("=")) return error = "Expected '=' after Mem", false;
    const auto value = _buf.match<Integer>();
    if (!value) return error = "Expected value after '='", false;
    else if (value->format == Format::Bin) return error = "Value must not be binary", false;
    else if (value->value > 0xFFFF) return error = "Value too large", false;
    // Infer the size from the value, not its digits.
    const u8 size = value->value < 0x100 ? 1 : 2;
    line.tests.emplace_back(
        pep::ucode::MemoryTest{static_cast<u16>(address->value), static_cast<u16>(value->value), size});
    return true;
  }

  // register=value or status_bit=value
  const auto reg = pep::uarch::find_bank_register(id->view());
  const std::optional<u8> bit = reg ? std::nullopt : pep::uarch::find_status_bit(_desc, id->view());
  if (!reg && !bit) return error = fmt::format("Unknown register: {}", id->view()), false;
  else if (!_buf.match_literal("=")) return error = "Expected '=' after register", false;
  const auto value = _buf.match<Integer>();
  if (!value) return error = "Expected value after '='", false;
  else if (bit) {
    if (value->format != Format::UnsignedDec || value->value > 1) return error = "Status bit must be 0 or 1", false;
    line.tests.emplace_back(pep::ucode::StatusTest{*bit, value->value == 1});
    return true;
  } else if (value->format == Format::Bin) return error = "Value must not be binary", false;
  else if (value->value >= (u64{1} << (8 * pep::uarch::byte_width(*reg)))) return error = "Register value too large", false;
  line.tests.emplace_back(pep::ucode::RegisterTest{*reg, static_cast<u32>(value->value)});
  return true;
}
} // namespace

namespace pep::ucode {
bool is_code_line(const Line &line) { return line.type == Line::Type::Code && line.controls.enabled.any(); }

std::vector<uarch::ControlWord> microcode(const Program &program) {
  std::vector<uarch::ControlWord> ret;
  for (const auto &line : program.lines)
    if (is_code_line(line)) ret.emplace_back(line.controls);
  return ret;
}

Tests collect_tests(const Program &program) {
  Tests ret;
  for (const auto &line : program.lines) {
    if (line.type == Line::Type::Pre) ret.pre.insert(ret.pre.end(), line.tests.begin(), line.tests.end());
    else if (line.type == Line::Type::Post) ret.post.insert(ret.post.end(), line.tests.begin(), line.tests.end());
  }
  return ret;
}

pepp::Line2Address addresses(const Program &program) {
  std::vector<std::pair<int, u32>> mapping;
  for (std::size_t index = 0; index < program.lines.size(); index++)
    if (const auto &line = program.lines[index]; line.address) mapping.emplace_back(index, *line.address);
  return pepp::Line2Address(mapping);
}

Program parse(std::string source, const uarch::Description &desc) { return Parser(std::move(source), desc).parse(); }
} // namespace pep::ucode

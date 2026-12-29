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
#include "core/langs/c/parse/pragma_pack.hpp"
#include <bit>
#include <expected>
#include <optional>
#include <stdexcept>
#include "core/langs/c/context.hpp"
#include "core/langs/c/diagnostic.hpp"
#include "core/langs/c/lex/constant_integer.hpp"
#include "core/langs/c/pp/span_cursor.hpp"
#include "core/macros.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {

namespace {

// The largest alignment in bytes that #pragma pack accepts.
constexpr u64 maximum_pack_alignment = 16;

enum class PackOperation : u8 { Set, Push, Pop };

// A well-formed pack pragma. The alignment is absent for pop and for a push without a number.
struct PackRequest {
  PackOperation operation;
  std::optional<u8> alignment = std::nullopt;
};

struct PackWarning {
  PragmaPackWarning warning;
  SourceSite site;
  std::string_view quoted_text = {};
};

// Returns the alignment in bytes (0 for none), or a warning unless it is 0 or a power of two up to 16.
std::expected<u8, PackWarning> read_alignment(const Token &number, const CompileContext &ctx) {
  const auto constant = parse_integer_constant(number.text, ctx.layout(), ctx.options());
  if (constant && constant->value <= maximum_pack_alignment &&
      (constant->value == 0 || std::has_single_bit(constant->value)))
    return static_cast<u8>(constant->value);
  else return std::unexpected(PackWarning{PragmaPackWarning::AlignmentNotSmallPowerOfTwo, number, number.text});
}

// [',' <pp-number>] ')'
// Returns the push request for the text after 'push'.
std::expected<PackRequest, PackWarning> read_push(ConstSpanCursor &cursor, const CompileContext &ctx,
                                                  const Token &pack) {
  if (match(cursor, Punct::RParen)) return PackRequest{PackOperation::Push};
  const Token *number = match(cursor, Punct::Comma) ? match(cursor, lex::category_of(Category::PPNumber)) : nullptr;
  if (!number || !match(cursor, Punct::RParen))
    return std::unexpected(PackWarning{PragmaPackWarning::MalformedPackPush, pack});
  const auto alignment = read_alignment(*number, ctx);
  if (!alignment) return std::unexpected(alignment.error());
  else return PackRequest{PackOperation::Push, *alignment};
}

// <pp-number> ')'
// Returns the set request. The next token must be the number.
std::expected<PackRequest, PackWarning> read_set(ConstSpanCursor &cursor, const CompileContext &ctx,
                                                 const Token &pack) {
  const Token &number = cursor.advance();
  if (!match(cursor, Punct::RParen)) return std::unexpected(PackWarning{PragmaPackWarning::MalformedPack, pack});
  const auto alignment = read_alignment(number, ctx);
  if (!alignment) return std::unexpected(alignment.error());
  else return PackRequest{PackOperation::Set, *alignment};
}

// '(' (')' | <pp-number> ')' | 'push' [',' <pp-number>] ')' | 'pop' ')')
// Returns the request made by the text after 'pack', or a warning.
std::expected<PackRequest, PackWarning> read_request(ConstSpanCursor &cursor, const CompileContext &ctx,
                                                     const Token &pack) {
  if (!match(cursor, Punct::LParen))
    return std::unexpected(PackWarning{PragmaPackWarning::MissingLeftParenAfterPack, pack});
  const Token &action = cursor.peek();
  if (match(cursor, Punct::RParen)) return PackRequest{PackOperation::Set, 0};
  else if (action.is_category(Category::PPNumber)) return read_set(cursor, ctx, pack);
  else if (match_ident(cursor, PPIdent::Push)) return read_push(cursor, ctx, pack);
  else if (match_ident(cursor, PPIdent::Pop)) {
    if (!match(cursor, Punct::RParen)) return std::unexpected(PackWarning{PragmaPackWarning::MalformedPackPop, pack});
    else return PackRequest{PackOperation::Pop};
  } else if (action.category == lex::TokenCategory::Identifier)
    return std::unexpected(PackWarning{PragmaPackWarning::UnknownPackAction, action, action.text});
  else return std::unexpected(PackWarning{PragmaPackWarning::MalformedPack, pack});
}

void warn(CompileContext &ctx, const PackWarning &warning) {
  report_diagnostic(ctx, warning.site, Severity::Warning, to_string(warning.warning, warning.quoted_text));
}

void apply_request(AlignPackStack &stack, const PackRequest &request) {
  if (request.operation == PackOperation::Pop && stack.pushed.empty())
    throw std::logic_error("apply_request: the stack is empty");
  else if (request.operation == PackOperation::Pop) {
    stack.maximum_field_alignment = stack.pushed.back();
    stack.pushed.pop_back();
  } else {
    if (request.operation == PackOperation::Push) stack.pushed.push_back(stack.maximum_field_alignment);
    if (request.alignment) stack.maximum_field_alignment = *request.alignment;
  }
}

} // namespace

std::string to_string(PragmaPackWarning warning, std::string_view quoted_text) {
  switch (warning) {
  case PragmaPackWarning::AlignmentNotSmallPowerOfTwo:
    return fmt::format("alignment must be a small power of two, not {}", quoted_text);
  case PragmaPackWarning::PopWithoutMatchingPush:
    return "'#pragma pack (pop)' encountered without matching '#pragma pack (push)'";
  case PragmaPackWarning::UnknownPackAction:
    return fmt::format("unknown action '{}' for '#pragma pack' - ignored", quoted_text);
  case PragmaPackWarning::MalformedPack: return "malformed '#pragma pack' - ignored";
  case PragmaPackWarning::MalformedPackPush: return "malformed '#pragma pack(push[, <n>])' - ignored";
  case PragmaPackWarning::MalformedPackPop: return "malformed '#pragma pack(pop)' - ignored";
  case PragmaPackWarning::JunkAtEndOfPack: return "junk at end of '#pragma pack'";
  case PragmaPackWarning::MissingLeftParenAfterPack: return "missing '(' after '#pragma pack' - ignored";
  }
  PEPP_UNREACHABLE();
}

void apply_pragma(AlignPackStack &stack, CompileContext &ctx, std::span<const Token> line) {
  ConstSpanCursor cursor(line, line.back().location);
  match(cursor, Punct::Hash);
  match_ident(cursor, PPIdent::Pragma);
  const Token *pack = match_ident(cursor, PPIdent::Pack);
  if (!pack) return;
  const auto request = read_request(cursor, ctx, *pack);
  if (!request) {
    warn(ctx, request.error());
    return;
  }
  // GCC applies a request that has junk after it.
  if (!cursor.at_end()) warn(ctx, {PragmaPackWarning::JunkAtEndOfPack, cursor.peek()});
  if (request->operation == PackOperation::Pop && stack.pushed.empty())
    warn(ctx, {PragmaPackWarning::PopWithoutMatchingPush, *pack});
  else apply_request(stack, *request);
}

} // namespace pepp::tc::c

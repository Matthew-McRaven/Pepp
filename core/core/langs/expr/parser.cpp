/*
 * Copyright (c) 2026. Stanley Warford, Matthew McRaven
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
#include "core/langs/expr/parser.hpp"
#include <algorithm>
#include <optional>
#include "core/compile/lex/token_cursor.hpp"
#include "core/langs/expr/evaluator.hpp"
#include "core/langs/expr/lexer.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace {
using namespace pepp::tc::expr;
using pepp::tc::expr::Integer;
namespace lex = pepp::tc::lex;
using pepp::tc::support::Location;
using pepp::tc::support::LocationInterval;
using TokenCategory = lex::TokenCategory;
using Cursor = lex::TokenCursor<ExpressionLexer, Token>;

/*
 * Implemented as a Pratt parser rather than recursive descent because precedence climbing is so easy to implement.
 * The old debug watch expression parser had multiple associativity errors from being implemented via recursive descent.
 * See: https://matklad.github.io/2020/04/13/simple-but-powerful-pratt-parsing.html
 * TODO: will need right associativity to allow `struct.member` style access in debugger.
 */
class Parser {
public:
  Parser(Cursor &cursor, const Options &options, const NameLocationCounter &location_counter,
         const ValueOf &constant_of)
      : _cursor(cursor), _options(options), _name_location_counter(location_counter), _constant_of(constant_of) {}

  // Returns nullopt if the next token cannot start an expression.
  std::optional<NodeId> expression(int min_precedence) {
    auto lhs = unary();
    if (!lhs) return std::nullopt;
    while (true) {
      const auto token = _cursor.peek();
      if (token.category != TokenCategory::Punct) break;
      const auto op = binary_op(token.punct());
      if (!op || precedence(*op) < min_precedence) break;
      _cursor.advance();
      // One level higher makes operators of equal precedence group to the left.
      const auto rhs = expression(precedence(*op) + 1);
      if (!rhs) expected_operand();
      lhs = add(Binary{*op, *lhs, *rhs}, LocationInterval(locations[*lhs].lower(), locations[*rhs].upper()));
    }
    return lhs;
  }

  // Where the last consumed token ends.
  Location end() const { return _cursor.last_upper(); }

  Tree tree;
  std::vector<LocationInterval> locations;

private:
  NodeId add(Node node, LocationInterval location) {
    locations.emplace_back(location);
    return tree.add(std::move(node));
  }

  std::optional<NodeId> unary() {
    const auto token = _cursor.peek();
    if (token.category == TokenCategory::Punct) {
      if (const auto op = unary_op(token.punct()); op) {
        _cursor.advance();
        const auto operand = unary();
        if (!operand) expected_operand();
        return add(Unary{*op, *operand}, LocationInterval(token.location.span.lower(), locations[*operand].upper()));
      }
    }
    return primary();
  }

  std::optional<NodeId> primary() {
    const auto token = _cursor.peek();
    const auto location = token.location.span;
    if (token.category == TokenCategory::Int) {
      _cursor.advance();
      return add(Integer{token.value, token.format()}, location);
    } else if (token.category == TokenCategory::Char) {
      _cursor.advance();
      const auto value = bits::escapedToByte(token.text);
      if (!value) throw Error{location, NullaryError::Syntax_InvalidCharacter};
      return add(Character{*value, std::string(token.text)}, location);
    } else if (token.category == TokenCategory::Ident) {
      _cursor.advance();
      const auto name = token.text;
      if (std::ranges::find(_options.functions, name, &Function::name) != _options.functions.end())
        return call(name, location);
      // Only functions may be named with a %.
      else if (name.starts_with('%')) throw Error{location, UnaryError::Function_Unknown, name};
      return add(Identifier{std::string(name)}, location);
    } else if (token.is_punct(Punct::Dot)) {
      _cursor.advance();
      return add(LocationCounter{location_counter(location)}, location);
    } else if (token.is_punct(Punct::LParen)) {
      _cursor.advance();
      const auto inner = expression(0);
      if (!inner) expected_operand();
      const auto close = expect_punct(Punct::RParen, NullaryError::Syntax_ExpectedCloseParen);
      return add(Parens{*inner}, LocationInterval(location.lower(), close.upper()));
    }
    return std::nullopt;
  }

  // <function> ( [<expression> (, <expression>)*] )
  NodeId call(std::string_view function_name, LocationInterval name) {
    expect_punct(Punct::LParen, NullaryError::Syntax_ExpectedOpenParen);
    // If the call turns out to be constant-evaluable, we will replace the entire call with a folded constant.
    // To do that we need to know where the call started.
    const auto first_argument = tree.nodes().size();
    std::vector<NodeId> arguments;
    if (!_cursor.peek().is_punct(Punct::RParen)) {
      do {
        const auto argument = expression(0);
        if (!argument) expected_operand();
        arguments.push_back(*argument);
      } while (_cursor.peek().is_punct(Punct::Comma) && (_cursor.advance(), true));
    }
    const auto close = expect_punct(Punct::RParen, NullaryError::Syntax_ExpectedCloseParen);
    const LocationInterval location(name.lower(), close.upper());
    const auto overload = std::ranges::find_if(_options.functions, [&](const Function &f) {
      return f.name == function_name && f.parameters.size() == arguments.size();
    });
    if (overload == _options.functions.end()) throw Error{location, UnaryError::Function_WrongArity, function_name};
    const Function &function = *overload;
    if (function.category != Function::Category::ConstEval) return add(Call{&function, std::move(arguments)}, location);
    else if (!_constant_of) throw Error{location, UnaryError::Function_Unavailable, function.name};

    // Since this is a constant-evaluated function, we must evaluate it now.
    // Add a temporary call node so we can use evaluate_expression to compute a FoldedConstant.
    add(Call{&function, std::move(arguments)}, location);
    const auto value = evaluate_expression(tree, _options.default_type, _constant_of);
    if (!value) throw Error{value.error().node ? locations[*value.error().node] : location, value.error()};
    auto text = to_infix(tree);
    tree.truncate(first_argument);
    locations.resize(first_argument);
    return add(FoldedConstant{*value, std::move(text)}, location);
  }

  // All . in the same expression refer to the same symbol.
  const std::string &location_counter(LocationInterval location) {
    if (_location_counter) return *_location_counter;
    else if (!_name_location_counter) throw Error{location, NullaryError::LocationCounter_Unavailable};
    return *(_location_counter = _name_location_counter());
  }

  // Consume the Punct token p and return its location, otherwise throw err.
  LocationInterval expect_punct(Punct p, NullaryError err) {
    const auto token = _cursor.peek();
    if (!token.is_punct(p)) throw Error{token.location.span, err};
    _cursor.advance();
    return token.location.span;
  }

  // Called after an operator or '(' when no operand follows it.
  [[noreturn]] void expected_operand() {
    throw Error{_cursor.peek().location.span, NullaryError::Syntax_ExpectedOperand};
  }

  Cursor &_cursor;
  const Options &_options;
  const NameLocationCounter &_name_location_counter;
  // What the host knows of symbols so far, for ConstEval calls.
  const ValueOf &_constant_of;
  std::optional<std::string> _location_counter;
};
} // namespace

pepp::tc::expr::ParseResult pepp::tc::expr::parse(support::SeekableData cursor, const Options &options,
                                                  const NameLocationCounter &location_counter,
                                                  const ValueOf &constant_of) {
  // The lexer reads one token past the end of the expression, but we need to return a cursor pointing immediately after
  // the last token of the expression.
  auto after = cursor;
  ExpressionLexer lexer(std::move(cursor), options);
  Cursor tokens(lexer);
  Parser parser(tokens, options, location_counter, constant_of);
  try {
    const auto root = parser.expression(0);
    if (!root) return NoExpression{};
    // Step over the consumed text, which may span lines when newlines are whitespace.
    const auto first = after.end();
    while (after.location() < parser.end() && after.input_remains()) {
      const bool newline = after.peek() == '\n';
      after.skip(1);
      if (newline) after.newline();
    }
    return Parsed{std::move(parser.tree), std::move(parser.locations), after.end() - first, std::move(after)};
  } catch (const Error &error) {
    return error;
  }
}

pepp::tc::expr::ParseResult pepp::tc::expr::parse(std::string_view text, support::Location origin,
                                                  const Options &options, const NameLocationCounter &location_counter,
                                                  const ValueOf &constant_of) {
  return parse(support::SeekableData(std::string(text), origin), options, location_counter, constant_of);
}

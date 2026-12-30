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
#include "core/langs/c/ast/printer.hpp"
#include <string_view>
#include <utility>
#include <vector>
#include "core/langs/c/context.hpp"
#include "core/langs/c/types/integer_value.hpp"
#include "core/macros.hpp"
#include "core/math/bitmanip/strings.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {

namespace {

// Markers printed in place of a tree's bad parts (e.g., a missing operand).
constexpr const char *null_node = "<<NULL NODE>>";
constexpr const char *null_site = "<<NULL SITE>>";

struct TextTree {
  std::string line;
  std::vector<TextTree> children = {};
};

// Appends the tree, starting each line after the first with the prefix.
void append_tree(std::string &out, const TextTree &tree, const std::string &prefix) {
  out += tree.line + '\n';
  for (const auto &child : tree.children) {
    const bool is_last = &child == &tree.children.back();
    out += prefix + (is_last ? "`-" : "|-");
    append_tree(out, child, prefix + (is_last ? "  " : "| "));
  }
}

TextTree labeled(std::string_view field, TextTree tree) {
  tree.line = fmt::format("{}: {}", field, tree.line);
  return tree;
}

// Returns a C string literal, with octal escapes since a hexadecimal escape would absorb a following digit.
std::string quoted(std::string_view bytes) {
  std::string text = "\"";
  for (const char byte : bytes) {
    if (byte == '"' || byte == '\\') text += {'\\', byte};
    else if (bits::is_ascii_print(byte)) text += byte;
    else text += fmt::format("\\{:03o}", static_cast<u8>(byte));
  }
  return text + '"';
}

// Returns the one-based line and column of the start of the site.
std::string to_string(const SourceSite &site) {
  const auto start = site.location.span.lower();
  return start.valid() ? fmt::format("<{}:{}>", start.row + 1, start.column + 1) : null_site;
}

std::string_view to_string(StorageDuration duration) {
  switch (duration) {
  case StorageDuration::Automatic: return "automatic";
  case StorageDuration::Static: return "static";
  case StorageDuration::Thread: return "thread";
  }
  PEPP_UNREACHABLE();
}

// Returns the declaration's storage duration after a space, or nothing for a function (C23 6.2.4p1).
std::string duration_text(const Declaration &declaration) {
  return is_function(declaration.type.type) ? "" : fmt::format(" duration={}", to_string(declaration.duration));
}

// Returns the storage-class specifier after a space, or nothing for None.
std::string_view storage_text(StorageClass storage) {
  switch (storage) {
  case StorageClass::None: return "";
  case StorageClass::Extern: return " extern";
  case StorageClass::Static: return " static";
  case StorageClass::Register: return " register";
  }
  PEPP_UNREACHABLE();
}

std::string_view to_string(Linkage linkage) {
  switch (linkage) {
  case Linkage::None: return "none";
  case Linkage::Internal: return "internal";
  case Linkage::External: return "external";
  }
  PEPP_UNREACHABLE();
}

std::string_view to_string(DefinitionKind definition) {
  switch (definition) {
  case DefinitionKind::DeclarationOnly: return "declaration";
  case DefinitionKind::TentativeDefinition: return "tentative definition";
  case DefinitionKind::Definition: return "definition";
  }
  PEPP_UNREACHABLE();
}

std::string_view to_string(ConversionKind kind) {
  switch (kind) {
  case ConversionKind::Implicit: return "implicit";
  case ConversionKind::Explicit: return "explicit";
  case ConversionKind::Decay: return "decay";
  }
  PEPP_UNREACHABLE();
}

// Returns the value category after a space, or nothing for an rvalue.
std::string_view category_text(ValueCategory category) {
  switch (category) {
  case ValueCategory::RValue: return "";
  case ValueCategory::LValue: return " lvalue";
  case ValueCategory::FunctionDesignator: return " function designator";
  }
  PEPP_UNREACHABLE();
}

// Returns the operator and its position beside the operand.
std::string_view to_string(IncrementOp op) {
  switch (op) {
  case IncrementOp::PrefixIncrement: return "prefix '++'";
  case IncrementOp::PrefixDecrement: return "prefix '--'";
  case IncrementOp::PostfixIncrement: return "postfix '++'";
  case IncrementOp::PostfixDecrement: return "postfix '--'";
  }
  PEPP_UNREACHABLE();
}

// Returns the alignment after a space, or nothing if no alignment specifier applies.
std::string alignment_text(u32 alignment) { return alignment ? fmt::format(" align={}", alignment) : ""; }

class TreeBuilder {
public:
  explicit TreeBuilder(const CompileContext &ctx) : _ctx(ctx) {}

  TextTree tree_of(const TranslationUnit &unit) const {
    TextTree tree{"TranslationUnit"};
    for (const auto &declaration : unit.declarations) tree.children.push_back(tree_of(declaration));
    for (const auto &definition : unit.tentative_definitions)
      tree.children.push_back(labeled("tentative_definition", tree_of(definition)));
    return tree;
  }

private:
  // The parts of a node's tree that differ between alternatives.
  struct NodeText {
    std::string_view name;
    std::string fields = {};
    std::vector<TextTree> children = {};
  };

  // Returns the quoted name with any other canonical name after a ':' (e.g., "'u16':'unsigned short'").
  std::string type_text(const QualifiedType &type) const {
    const auto canonical = canonical_type_name(type, _ctx.idents());
    return fmt::format("'{}'{}", to_string(type, _ctx.idents()), canonical ? fmt::format(":'{}'", *canonical) : "");
  }
  std::string type_text(TypeRef type) const { return type_text(QualifiedType{type, {}}); }
  std::string name_text(IdentID name) const {
    return name ? fmt::format("'{}'", _ctx.idents().text(name)) : "(unnamed)";
  }

  TextTree tree_of(const Parameter &parameter) const {
    TextTree tree{fmt::format("Parameter {} {} #{} {}", to_string(parameter.site), name_text(parameter.name),
                              parameter.entity.value, type_text(parameter.type))};
    if (parameter.typeof_operand) tree.children.push_back(labeled("typeof", tree_of(parameter.typeof_operand)));
    return tree;
  }

  TextTree tree_of(const Declaration &declaration) const {
    TextTree tree{fmt::format("Declaration {} {} #{} {}{} linkage={}{}{}{}{}{} {}", to_string(declaration.name_site),
                              name_text(declaration.name), declaration.entity.value, type_text(declaration.type),
                              storage_text(declaration.storage), to_string(declaration.linkage),
                              duration_text(declaration), alignment_text(declaration.alignment),
                              declaration.is_inline ? " inline" : "",
                              declaration.is_inline_definition ? " inline_definition" : "",
                              declaration.is_noinline ? " noinline" : "", to_string(declaration.definition))};
    for (const auto &parameter : declaration.parameters) tree.children.push_back(tree_of(parameter));
    if (declaration.initializer) tree.children.push_back(tree_of(*declaration.initializer));
    if (declaration.body) tree.children.push_back({"CompoundStatement", text_of(*declaration.body).children});
    return tree;
  }

  TextTree tree_of(const Initializer &initializer) const {
    if (initializer.valueless_by_exception()) return {null_node};
    else if (const auto *expression = std::get_if<Expression>(&initializer)) return tree_of(*expression);
    TextTree tree{"InitializerList"};
    for (const auto &element : std::get<InitializerList>(initializer).elements)
      tree.children.push_back(labeled(fmt::format("[{}]", element.index), tree_of(element.value)));
    return tree;
  }

  TextTree tree_of(const Expression &expression) const {
    if (expression.node.valueless_by_exception()) return {null_node};
    auto [name, fields, children] =
        std::visit([&](const auto &node) { return text_of(node, expression.type.type); }, expression.node);
    return {fmt::format("{} {} {}{}{}", name, to_string(expression.site), type_text(expression.type),
                        category_text(expression.category), fields),
            std::move(children)};
  }

  TextTree tree_of(const Statement &statement) const {
    if (statement.node.valueless_by_exception()) return {null_node};
    auto [name, fields, children] = std::visit([&](const auto &node) { return text_of(node); }, statement.node);
    return {fmt::format("{} {}{}", name, to_string(statement.site), fields), std::move(children)};
  }

  template <class T> TextTree tree_of(const T *node) const { return node ? tree_of(*node) : TextTree{null_node}; }

  std::string computation_text(TypeRef lhs, TypeRef result) const {
    return fmt::format(" ComputeLHSTy={} ComputeResultTy={}", type_text(lhs), type_text(result));
  }

  static std::string integer_text(u64 bits, TypeRef type) {
    const IntegerValue value{bits, type};
    return is_negative(value) ? fmt::format("{}", as_signed(value)) : fmt::format("{}", bits);
  }

  NodeText text_of(const IntegerConstant &constant, TypeRef type) const {
    return {"IntegerConstant", " " + integer_text(constant.value, type)};
  }
  NodeText text_of(const EnumerationConstant &constant, TypeRef type) const {
    return {"EnumerationConstant", fmt::format(" {} {}", name_text(constant.name), integer_text(constant.value, type))};
  }
  NodeText text_of(const FloatingConstant &constant, TypeRef) const {
    return {"FloatingConstant", fmt::format(" {}", constant.value)};
  }
  NodeText text_of(const NullptrConstant &, TypeRef) const { return {"NullptrConstant"}; }
  NodeText text_of(const StringLiteral &literal, TypeRef) const {
    return {"StringLiteral", fmt::format(" {} unit={}", quoted(literal.bytes), type_text(literal.unit))};
  }
  NodeText text_of(const EmbedExpression &embed, TypeRef) const {
    return {"EmbedExpression", " " + quoted(embed.bytes)};
  }
  NodeText text_of(const IdentifierReference &reference, TypeRef) const {
    return {"IdentifierReference", fmt::format(" {} #{}{}", name_text(reference.name), reference.entity.value,
                                               reference.named_constant ? " constexpr" : "")};
  }
  NodeText text_of(const UnaryExpression &unary, TypeRef) const {
    return {"UnaryExpression", fmt::format(" '{}'", expr::to_string(unary.op)), {tree_of(unary.operand)}};
  }
  NodeText text_of(const ParenthesizedExpression &group, TypeRef) const {
    return {"ParenthesizedExpression", "", {tree_of(group.inner)}};
  }
  NodeText text_of(const BinaryExpression &binary, TypeRef) const {
    return {"BinaryExpression",
            fmt::format(" '{}'", expr::to_string(binary.op)),
            {tree_of(binary.lhs), tree_of(binary.rhs)}};
  }
  NodeText text_of(const ConditionalExpression &conditional, TypeRef) const {
    return {"ConditionalExpression",
            "",
            {tree_of(conditional.condition), tree_of(conditional.when_true), tree_of(conditional.when_false)}};
  }
  NodeText text_of(const AssignmentExpression &assignment, TypeRef) const {
    const auto fields = assignment.op
                            ? fmt::format(" '{}='{}", expr::to_string(*assignment.op),
                                          computation_text(assignment.computation_lhs, assignment.computation_result))
                            : " '='";
    return {"AssignmentExpression", fields, {tree_of(assignment.target), tree_of(assignment.value)}};
  }
  NodeText text_of(const CommaExpression &comma, TypeRef) const {
    return {"CommaExpression", "", {tree_of(comma.lhs), tree_of(comma.rhs)}};
  }
  void append_typeof_operand(NodeText &text, const Expression *operand) const {
    if (operand) text.children.push_back(labeled("typeof", tree_of(operand)));
  }
  NodeText text_of(const SizeofAlignofExpression &expression, TypeRef) const {
    NodeText text{"SizeofAlignofExpression",
                  fmt::format(" {} {}{}", expression.op == SizeofAlignofOp::Sizeof ? "sizeof" : "alignof",
                              type_text(expression.operand_type),
                              expression.value ? fmt::format(" {}", *expression.value) : "")};
    if (expression.operand) text.children.push_back(tree_of(expression.operand));
    append_typeof_operand(text, expression.typeof_operand);
    return text;
  }
  NodeText text_of(const AddressOfExpression &address, TypeRef) const {
    return {"AddressOfExpression", "", {tree_of(address.operand)}};
  }
  NodeText text_of(const IndirectionExpression &indirection, TypeRef) const {
    return {"IndirectionExpression", "", {tree_of(indirection.operand)}};
  }
  NodeText text_of(const MemberAccessExpression &access, TypeRef) const {
    const auto member = access.member ? name_text(access.member->name) : null_node;
    return {"MemberAccessExpression", " " + member, {tree_of(access.operand)}};
  }
  NodeText text_of(const CallExpression &call, TypeRef) const {
    NodeText text{"CallExpression", "", {tree_of(call.callee)}};
    for (const auto *argument : call.arguments) text.children.push_back(tree_of(argument));
    return text;
  }
  NodeText text_of(const VaStartExpression &start, TypeRef) const {
    return {"VaStartExpression", "", {tree_of(start.list)}};
  }
  NodeText text_of(const VaArgExpression &node, TypeRef) const {
    NodeText text{"VaArgExpression", "", {tree_of(node.list)}};
    append_typeof_operand(text, node.typeof_operand);
    return text;
  }
  NodeText text_of(const VaEndExpression &end, TypeRef) const { return {"VaEndExpression", "", {tree_of(end.list)}}; }
  NodeText text_of(const VaCopyExpression &copy, TypeRef) const {
    return {"VaCopyExpression", "", {tree_of(copy.destination), tree_of(copy.source)}};
  }
  NodeText text_of(const IncrementExpression &increment, TypeRef) const {
    return {"IncrementExpression",
            fmt::format(" {}{}", to_string(increment.op),
                        computation_text(increment.computation_lhs, increment.computation_result)),
            {tree_of(increment.operand)}};
  }
  NodeText text_of(const Conversion &conversion, TypeRef) const {
    NodeText text{"Conversion", fmt::format(" <{}>", to_string(conversion.kind)), {tree_of(conversion.operand)}};
    append_typeof_operand(text, conversion.typeof_operand);
    return text;
  }
  NodeText text_of(const GenericSelectionExpression &selection, TypeRef) const {
    return {"GenericSelectionExpression", "", {tree_of(selection.result)}};
  }
  NodeText text_of(const CompoundLiteral &literal, TypeRef) const {
    NodeText text{"CompoundLiteral",
                  fmt::format(" #{} duration={}{}{}{}", literal.entity.value, to_string(literal.duration),
                              storage_text(literal.storage), alignment_text(literal.alignment),
                              literal.named_constant ? " constexpr" : ""),
                  {tree_of(literal.initializer)}};
    append_typeof_operand(text, literal.typeof_operand);
    return text;
  }

  NodeText text_of(const ReturnStatement &statement) const {
    if (statement.value) return {"ReturnStatement", "", {tree_of(*statement.value)}};
    else return {"ReturnStatement"};
  }
  NodeText text_of(const CompoundStatement &block) const {
    NodeText text{"CompoundStatement"};
    for (const auto &statement : block.statements) text.children.push_back(tree_of(statement));
    return text;
  }
  NodeText text_of(const DeclarationStatement &statement) const {
    NodeText text{"DeclarationStatement"};
    append_typeof_operand(text, statement.typeof_operand);
    for (const TypeRef type : statement.typedef_types) text.children.push_back({"Typedef " + type_text(type)});
    for (const auto &declaration : statement.declarations) text.children.push_back(tree_of(declaration));
    return text;
  }
  NodeText text_of(const ExpressionStatement &statement) const {
    if (statement.expression) return {"ExpressionStatement", "", {tree_of(*statement.expression)}};
    else return {"ExpressionStatement"};
  }
  NodeText text_of(const IfStatement &statement) const {
    NodeText text{"IfStatement", "", {tree_of(statement.condition), tree_of(statement.when_true)}};
    if (statement.when_false) text.children.push_back(tree_of(statement.when_false));
    return text;
  }
  NodeText text_of(const SwitchStatement &statement) const {
    return {"SwitchStatement", "", {tree_of(statement.condition), tree_of(statement.body)}};
  }
  NodeText text_of(const LabeledStatement &statement) const {
    NodeText text{"LabeledStatement", " " + label_text(statement.label)};
    if (statement.substatement) text.children.push_back(tree_of(statement.substatement));
    return text;
  }
  NodeText text_of(const WhileStatement &statement) const {
    return {"WhileStatement", "", {tree_of(statement.condition), tree_of(statement.body)}};
  }
  NodeText text_of(const DoStatement &statement) const {
    return {"DoStatement", "", {tree_of(statement.body), tree_of(statement.condition)}};
  }
  NodeText text_of(const ForStatement &statement) const {
    NodeText text{"ForStatement"};
    if (statement.init) text.children.push_back(labeled("init", tree_of(statement.init)));
    if (statement.condition) text.children.push_back(labeled("condition", tree_of(*statement.condition)));
    if (statement.increment) text.children.push_back(labeled("increment", tree_of(*statement.increment)));
    text.children.push_back(labeled("body", tree_of(statement.body)));
    return text;
  }
  NodeText text_of(const GotoStatement &statement) const { return {"GotoStatement", " " + name_text(statement.label)}; }
  NodeText text_of(const BreakStatement &) const { return {"BreakStatement"}; }
  NodeText text_of(const ContinueStatement &) const { return {"ContinueStatement"}; }

  std::string label_text(const Label &label) const {
    if (const auto *value = std::get_if<CaseLabel>(&label))
      return "case " + integer_text(value->value.bits, value->value.type);
    else if (const auto *name = std::get_if<IdentID>(&label)) return name_text(*name);
    else return "default";
  }

  const CompileContext &_ctx;
};

} // namespace

std::string to_string(const TranslationUnit &unit, const CompileContext &ctx) {
  std::string out;
  append_tree(out, TreeBuilder(ctx).tree_of(unit), "");
  return out;
}

} // namespace pepp::tc::c

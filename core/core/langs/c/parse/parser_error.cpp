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

#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/diagnostic.hpp"
#include "core/langs/c/lex/constant_integer.hpp"
#include "core/langs/c/parse/parser_state.hpp"
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/types/bit_int.hpp"
#include "core/macros.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {

namespace {

ParseErrorCode code_of(ConstantErrorCode code) noexcept {
  switch (code) {
  case ConstantErrorCode::NotConstant: return ParseErrorCode::NotConstant;
  case ConstantErrorCode::NotConstantInitializer: return ParseErrorCode::NotConstantInitializer;
  case ConstantErrorCode::NotRepresentable: return ParseErrorCode::ConstexprNotRepresentable;
  case ConstantErrorCode::NotNullPointerConstant: return ParseErrorCode::ConstexprPointerNotNull;
  case ConstantErrorCode::DivisionByZero: return ParseErrorCode::ConstantDivisionByZero;
  case ConstantErrorCode::Overflow: return ParseErrorCode::ConstantOverflow;
  case ConstantErrorCode::ShiftOutOfRange: return ParseErrorCode::ConstantShiftOutOfRange;
  }
  PEPP_UNREACHABLE();
}

} // namespace

std::string to_string(ParseErrorCode code, std::string_view quoted_text) {
  switch (code) {
  case ParseErrorCode::ExpectedSpecifier: return "expected declaration specifier";
  case ParseErrorCode::DeclaresNothing: return "declaration does not declare anything";
  case ParseErrorCode::UnsupportedSpecifier: return "unsupported declaration specifier";
  case ParseErrorCode::UnsupportedAttribute: return fmt::format("unsupported attribute '{}'", quoted_text);
  case ParseErrorCode::AttributeTakesNoArguments:
    return fmt::format("'{}' attribute does not take any arguments", quoted_text);
  case ParseErrorCode::ExpectedType: return "expected type specifier in declaration";
  case ParseErrorCode::ConflictingTypes: return "conflicting type specifiers";
  case ParseErrorCode::ConflictingStorage: return "multiple storage class specifiers";
  case ParseErrorCode::LongLongRequiresC99: return "'long long' requires C99";
  case ParseErrorCode::RestrictedObject: return "'restrict' requires a pointer to an object type";
  case ParseErrorCode::VoidObject: return "object cannot have type 'void'";
  case ParseErrorCode::UnknownStorageSize: return fmt::format("storage size of '{}' isn't known", quoted_text);
  case ParseErrorCode::RedeclaredKind: return fmt::format("'{}' redeclared as a different kind of symbol", quoted_text);
  case ParseErrorCode::IncompatibleRedeclaration: return fmt::format("conflicting types for '{}'", quoted_text);
  case ParseErrorCode::ConflictingLinkage: return fmt::format("'{}' redeclared with a different linkage", quoted_text);
  case ParseErrorCode::ThreadLocalFollowsNonThreadLocal:
    return fmt::format("thread-local declaration of '{}' follows non-thread-local declaration", quoted_text);
  case ParseErrorCode::NonThreadLocalFollowsThreadLocal:
    return fmt::format("non-thread-local declaration of '{}' follows thread-local declaration", quoted_text);
  case ParseErrorCode::ConflictingTypedef: return fmt::format("conflicting types for typedef '{}'", quoted_text);
  case ParseErrorCode::TypedefRedefinitionRequiresC11:
    return fmt::format("redefinition of typedef '{}' requires C11", quoted_text);
  case ParseErrorCode::ExpectedName: return "expected identifier";
  case ParseErrorCode::ExpectedSemicolon: return "expected ';'";
  case ParseErrorCode::ExpectedRightParen: return "expected ')'";
  case ParseErrorCode::ExpectedRightBracket: return "expected ']'";
  case ParseErrorCode::IncompleteElement: return "array element cannot have an incomplete type";
  case ParseErrorCode::NonIntegerArrayBound: return "size of array has non-integer type";
  case ParseErrorCode::InvalidArrayBound: return "array bound must be a positive integer constant";
  case ParseErrorCode::FunctionElement: return "array element cannot be a function";
  case ParseErrorCode::InvalidReturnType: return "function cannot return an array or a function";
  case ParseErrorCode::QualifiedFunction: return "function type cannot be qualified";
  case ParseErrorCode::FileScopeRegister: return "'register' is not allowed at file scope";
  case ParseErrorCode::FileScopeAuto: return "'auto' is not allowed at file scope";
  case ParseErrorCode::StaticBlockFunction:
    return "function declared in block scope cannot have 'static' storage class";
  case ParseErrorCode::IllegalFunctionStorage: return "illegal storage class on function";
  case ParseErrorCode::ThreadLocalFunction: return "'thread_local' is only allowed on variable declarations";
  case ParseErrorCode::ThreadLocalNonGlobal: return "'thread_local' variables must have global storage";
  case ParseErrorCode::ParameterStorage: return "'register' is the only storage class allowed on a parameter";
  case ParseErrorCode::ConstexprNotVariable: return "'constexpr' can only be used in variable declarations";
  case ParseErrorCode::ConstexprInvalidType: return "'constexpr' variables cannot be volatile or restrict qualified";
  case ParseErrorCode::ConstexprVariablyModified: return "'constexpr' object has variably modified type";
  case ParseErrorCode::ConstexprRequiresInitializer: return "'constexpr' variables require an initializer";
  case ParseErrorCode::AutoRequiresInitializer:
    return fmt::format("declaration of '{}' with inferred type requires an initializer", quoted_text);
  case ParseErrorCode::AutoRequiresIdentifier: return "'auto' requires a plain identifier as the declarator";
  case ParseErrorCode::AutoMultipleDeclarators: return "'auto' may only be used with a single declarator";
  case ParseErrorCode::AutoBitField: return "cannot infer a type from a bit-field";
  case ParseErrorCode::AppearsInOwnInitializer:
    return fmt::format("variable '{}' cannot appear in its own initializer", quoted_text);
  case ParseErrorCode::TagInUnderspecifiedDeclaration:
    return "an underspecified declaration cannot declare a struct, union or enum type";
  case ParseErrorCode::ConstexprNotRepresentable:
    return "'constexpr' initializer is not exactly representable in the variable's type";
  case ParseErrorCode::ConstexprPointerNotNull: return "'constexpr' pointer initializer is not a null pointer constant";
  case ParseErrorCode::InlineNonFunction: return "'inline' can only appear on functions";
  case ParseErrorCode::NoreturnNonFunction: return "'_Noreturn' can only appear on functions";
  case ParseErrorCode::UndefinedInline: return fmt::format("inline function '{}' is not defined", quoted_text);
  case ParseErrorCode::StaticLocalInExternInline:
    return "an inline definition cannot contain a modifiable static or thread-local variable";
  case ParseErrorCode::AlignasInTypeName: return "a type name cannot have an alignment specifier";
  case ParseErrorCode::AlignmentNotPowerOfTwo: return "requested alignment is not a power of 2";
  case ParseErrorCode::AlignmentTooLarge: return "requested alignment is larger than the target's maximum";
  case ParseErrorCode::AlignasUnderaligned: return "requested alignment is less than the type's alignment";
  case ParseErrorCode::AlignasWrongDeclType: return "'alignas' only applies to variables and members";
  case ParseErrorCode::AlignasRegister:
    return "'alignas' cannot be applied to a variable with 'register' storage class";
  case ParseErrorCode::AlignasParameter: return "'alignas' cannot be applied to a function parameter";
  case ParseErrorCode::AlignasBitField: return "'alignas' cannot be applied to a bit-field";
  case ParseErrorCode::AlignasMismatch:
    return fmt::format("redeclaration of '{}' has a different alignment requirement", quoted_text);
  case ParseErrorCode::AlignasMissingOnDefinition:
    return fmt::format("'alignas' must be specified on the definition of '{}' if it is specified on any declaration",
                       quoted_text);
  case ParseErrorCode::StarOutsidePrototype: return "'[*]' not allowed in other than function prototype scope";
  case ParseErrorCode::VariablyModifiedAtFileScope:
    return fmt::format("variably modified '{}' at file scope", quoted_text);
  case ParseErrorCode::VariablyModifiedWithLinkage: return "object with variably modified type must have no linkage";
  case ParseErrorCode::VariablyModifiedMember:
    return "a member of a structure or union cannot have a variably modified type";
  case ParseErrorCode::VariablyModifiedTypedefRedefinition:
    return fmt::format("redefinition of typedef '{}' with variably modified type", quoted_text);
  case ParseErrorCode::StaticVariableLengthArray:
    return fmt::format("storage size of '{}' isn't constant", quoted_text);
  case ParseErrorCode::UnsupportedVariableLengthArray:
    return fmt::format("variable length array '{}' is not supported", quoted_text);
  case ParseErrorCode::StaticWithoutBound: return "'static' in array brackets requires an array bound";
  case ParseErrorCode::MisplacedBracketKeyword:
    return "'static' and qualifiers in array brackets apply only to a parameter's outermost array";
  case ParseErrorCode::BracketKeywordRequiresC99: return "'static' and qualifiers in array brackets require C99";
  case ParseErrorCode::VoidParameter: return "'void' must be the only parameter, unnamed and unqualified";
  case ParseErrorCode::DuplicateParameter: return fmt::format("redefinition of parameter '{}'", quoted_text);
  case ParseErrorCode::ExpectedExpression: return "expected expression";
  case ParseErrorCode::InvalidNumber: return fmt::format("invalid number '{}'", quoted_text);
  case ParseErrorCode::IntegerConstantTooLarge: return std::string(to_string(IntegerConstantError::TooLarge));
  case ParseErrorCode::UnknownIdentifier: return fmt::format("use of undeclared identifier '{}'", quoted_text);
  case ParseErrorCode::TypedefAsExpression:
    return fmt::format("'{}' is a typedef name, not an object or function", quoted_text);
  case ParseErrorCode::InvalidBinaryOperands: return fmt::format("invalid operands to binary '{}'", quoted_text);
  case ParseErrorCode::InvalidOperand: return fmt::format("invalid operand to unary '{}'", quoted_text);
  case ParseErrorCode::AddressOfRegister: return "address of register variable requested";
  case ParseErrorCode::ExpectedColon: return "expected ':'";
  case ParseErrorCode::InvalidCondition: return "the condition of '?' must have scalar type";
  case ParseErrorCode::InvalidConditionalOperands: return "invalid operands to conditional '?:'";
  case ParseErrorCode::InvalidSubscript:
    return "one subscript operand must be a pointer to a complete object type and the other an integer";
  case ParseErrorCode::NotAssignable: return "the operand must be a modifiable lvalue";
  case ParseErrorCode::InvalidAssignment: return "incompatible types in assignment or initialization";
  case ParseErrorCode::NotCallable: return "the called object is not a function or a pointer to a function";
  case ParseErrorCode::TooFewArguments: return "too few arguments in function call";
  case ParseErrorCode::TooManyArguments: return "too many arguments in function call";
  case ParseErrorCode::InvalidArgument: return "incompatible argument type in function call";
  case ParseErrorCode::NotVaList: return fmt::format("operand of '{}' is not a modifiable va_list", quoted_text);
  case ParseErrorCode::VaStartInFixedFunction: return "'va_start' used in function with fixed arguments";
  case ParseErrorCode::InvalidVaArgType: return "'va_arg' requires a complete object type other than an array";
  case ParseErrorCode::ExpectedTypeName: return "expected a type name";
  case ParseErrorCode::StorageInTypeName: return "a type name cannot have a storage-class specifier";
  case ParseErrorCode::NameInTypeName: return fmt::format("unexpected name '{}' in a type name", quoted_text);
  case ParseErrorCode::InvalidSizeOperand:
    return fmt::format("invalid application of '{}' to a function or incomplete type", quoted_text);
  case ParseErrorCode::ArrayTooLarge: return "array is too large for the target";
  case ParseErrorCode::InvalidCast:
    return "a cast converts a scalar to a scalar type or 'void', and never a pointer to or from a floating type";
  case ParseErrorCode::NotConstant: return "expression is not an integer constant expression";
  case ParseErrorCode::ConstantOverflow: return "integer overflow in a constant expression";
  case ParseErrorCode::ConstantDivisionByZero: return "division by zero in a constant expression";
  case ParseErrorCode::ConstantShiftOutOfRange: return "shift count is out of range in a constant expression";
  case ParseErrorCode::NotInitializable: return "only an object can have an initializer";
  case ParseErrorCode::BlockExternInitializer:
    return "declaration of block scope identifier with linkage cannot have an initializer";
  case ParseErrorCode::UnsupportedInitializer: return "unsupported initializer";
  case ParseErrorCode::VariableSizeCompoundLiteral: return "compound literal has variable size";
  case ParseErrorCode::InvalidCompoundLiteralType:
    return "compound literal must have a complete object type or an array of unknown size";
  case ParseErrorCode::ExcessInitializers: return fmt::format("excess elements in {} initializer", quoted_text);
  case ParseErrorCode::TooManyBracesAroundScalar: return "too many braces around scalar initializer";
  case ParseErrorCode::ArrayDesignatorTooLarge: return "array index in initializer exceeds array bounds";
  case ParseErrorCode::ArrayDesignatorNegative: return "array designator value is negative";
  case ParseErrorCode::DesignatorForScalar: return "array index in non-array initializer";
  case ParseErrorCode::MemberNotInRecord: return "field name not in record or union initializer";
  case ParseErrorCode::ExpectedEqualOrDesignator: return "expected '=' or another designator";
  case ParseErrorCode::ArrayInitializerNotList:
    return "array initializer must be an initializer list or string literal";
  case ParseErrorCode::NarrowStringIntoWideChar: return "initializing wide char array with non-wide string literal";
  case ParseErrorCode::WideStringIntoChar: return "initializing char array with wide string literal";
  case ParseErrorCode::IncompatibleWideStringIntoWideChar:
    return "initializing wide char array with incompatible wide string literal";
  case ParseErrorCode::InitializerStringTooLong: return "initializer-string for char array is too long";
  case ParseErrorCode::ExpectedLeftParen: return "expected '('";
  case ParseErrorCode::ExpectedStringLiteral: return "expected a string literal";
  case ParseErrorCode::StaticAssertFailed:
    return quoted_text.empty() ? "static assertion failed" : fmt::format("static assertion failed: {}", quoted_text);
  case ParseErrorCode::StaticAssertWithoutMessageRequiresC23:
    return "a static assertion without a message requires C23";
  case ParseErrorCode::BitIntTooNarrow: return "the width of a _BitInt must be at least 1, or 2 if signed";
  case ParseErrorCode::BitIntTooWide: return fmt::format("the width of a _BitInt cannot exceed {}", max_bit_int_width);
  case ParseErrorCode::BitIntRequiresC23: return "'_BitInt' requires C23";
  case ParseErrorCode::EmptyInitializerRequiresC23: return "an empty initializer requires C23";
  case ParseErrorCode::NotConstantInitializer: return "initializer element is not constant";
  case ParseErrorCode::InvalidFloatSuffix:
    return fmt::format("invalid suffix '{}' on a floating constant", quoted_text);
  case ParseErrorCode::FloatOutOfRange:
    return fmt::format("floating constant '{}' is out of range for its type", quoted_text);
  case ParseErrorCode::UnsupportedFloatFormat: return "the target format of this floating type is unsupported";
  case ParseErrorCode::MixedStringPrefixes: return "adjacent string literals have different encoding prefixes";
  case ParseErrorCode::UnconvertibleString:
    return "a string literal cannot be encoded with the prefix of the adjacent literals";
  case ParseErrorCode::ExpectedComma: return "expected ','";
  case ParseErrorCode::DuplicateDefaultAssociation: return "duplicate default generic association";
  case ParseErrorCode::CompatibleAssociationTypes:
    return "generic association type is compatible with the type of an earlier association";
  case ParseErrorCode::VariablyModifiedAssociationType: return "'_Generic' association has variable length type";
  case ParseErrorCode::IncompleteAssociationType: return "type in generic association is incomplete";
  case ParseErrorCode::NonObjectAssociationType: return "type in generic association is not an object type";
  case ParseErrorCode::MultipleMatchingAssociations: return "'_Generic' selector matches multiple associations";
  case ParseErrorCode::NoMatchingAssociation:
    return "the type of the controlling expression is compatible with no generic association";
  case ParseErrorCode::Redefinition: return fmt::format("redefinition of '{}'", quoted_text);
  case ParseErrorCode::IncompleteMember: return fmt::format("member '{}' has an incomplete type", quoted_text);
  case ParseErrorCode::FunctionMember: return fmt::format("member '{}' cannot be a function", quoted_text);
  case ParseErrorCode::DuplicateMember: return fmt::format("duplicate member '{}'", quoted_text);
  case ParseErrorCode::RecordTooLarge: return "structure or union is too large for the target";
  case ParseErrorCode::NoNamedMembers: return "structure or union has no named members";
  case ParseErrorCode::IncompleteReturn: return "the function has an incomplete return type";
  case ParseErrorCode::IncompatibleRedefinition:
    return fmt::format("type '{}' has incompatible definitions", quoted_text);
  case ParseErrorCode::FlexibleArrayNotAtEnd:
    return fmt::format("flexible array member '{}' is not at the end of the structure", quoted_text);
  case ParseErrorCode::FlexibleArrayEmptyStruct:
    return fmt::format("flexible array member '{}' is in an otherwise empty structure", quoted_text);
  case ParseErrorCode::FlexibleArrayInStruct:
    return quoted_text.empty()
               ? "an anonymous member of a structure may not have a flexible array member"
               : fmt::format("a structure may not contain '{}', whose type has a flexible array member", quoted_text);
  case ParseErrorCode::FlexibleArrayInArray: return "an array element may not have a flexible array member";
  case ParseErrorCode::FlexibleArrayInitialization: return "initialization of a flexible array member";
  case ParseErrorCode::NotIntegralTypeBitField: return "a bit-field must have an integer type";
  case ParseErrorCode::BitFieldHasNegativeWidth: return "a bit-field cannot have a negative width";
  case ParseErrorCode::BitFieldWidthExceedsTypeWidth: return "a bit-field cannot be wider than its type";
  case ParseErrorCode::BitFieldHasZeroWidth: return fmt::format("bit-field '{}' cannot have a width of 0", quoted_text);
  case ParseErrorCode::ExpectedRightBrace: return "expected '}'";
  case ParseErrorCode::ForwardReferenceToEnum:
    return fmt::format("'enum {}' is referenced before its definition is complete", quoted_text);
  case ParseErrorCode::EnumeratorNotInt:
    return fmt::format("value of enumerator '{}' is outside the range of 'int'", quoted_text);
  case ParseErrorCode::EnumeratorIncrementTooLarge:
    return fmt::format("incremented value of enumerator '{}' is not representable in the largest integer type",
                       quoted_text);
  case ParseErrorCode::EnumTooLarge: return "enumeration values exceed range of largest integer";
  case ParseErrorCode::ExpectedLeftBrace: return "expected '{'";
  case ParseErrorCode::EnumFixedUnderlyingTypeRequiresC23: return "a fixed underlying type requires C23";
  case ParseErrorCode::EnumInvalidUnderlying: return "invalid underlying type of an enumeration";
  case ParseErrorCode::EnumeratorTooLarge:
    return fmt::format("value of enumerator '{}' is not representable in the underlying type", quoted_text);
  case ParseErrorCode::EnumeratorWrapped:
    return fmt::format("incremented value of enumerator '{}' is not representable in the underlying type", quoted_text);
  case ParseErrorCode::EnumRedeclareTypeMismatch:
    return fmt::format("'enum {}' is redeclared with a different underlying type", quoted_text);
  case ParseErrorCode::EnumRedeclareFixedMismatch:
    return fmt::format("'enum {}' is declared both with and without a fixed underlying type", quoted_text);
  case ParseErrorCode::EnumBaseInTypeSpecifier:
    return "an enum type specifier without an enumerator list is allowed only as a whole declaration";
  case ParseErrorCode::InvalidMemberAccess:
    return "'.' requires a complete structure or union, and '->' a pointer to one";
  case ParseErrorCode::UnknownMember: return fmt::format("no member named '{}'", quoted_text);
  case ParseErrorCode::SizeofTypeofBitField:
    return fmt::format("invalid application of '{}' to bit-field", quoted_text);
  case ParseErrorCode::IncompleteParameter: return "a parameter of a function definition has an incomplete type";
  case ParseErrorCode::ReturnMissingExpression: return "a non-void function must return a value";
  case ParseErrorCode::ReturnHasExpression: return "a void function cannot return a value";
  case ParseErrorCode::InvalidReturnValue: return "incompatible types in return statement";
  case ParseErrorCode::StatementRequiresScalar: return "statement requires expression of scalar type";
  case ParseErrorCode::StatementRequiresInteger: return "statement requires expression of integer type";
  case ParseErrorCode::ExpectedWhile: return "expected 'while' in do/while loop";
  case ParseErrorCode::BreakNotInLoopOrSwitch: return "'break' statement not in loop or switch statement";
  case ParseErrorCode::ContinueNotInLoop: return "'continue' statement not in loop statement";
  case ParseErrorCode::ForDeclarationRequiresC99: return "a declaration in a 'for' statement requires C99";
  case ParseErrorCode::NonLocalVariableInFor: return "declaration of non-local variable in 'for' loop";
  case ParseErrorCode::NonVariableDeclarationInFor: return "non-variable declaration in 'for' loop";
  case ParseErrorCode::CaseNotInSwitch: return "'case' statement not in switch statement";
  case ParseErrorCode::DefaultNotInSwitch: return "'default' statement not in switch statement";
  case ParseErrorCode::DuplicateCase: return "duplicate case value";
  case ParseErrorCode::MultipleDefaultLabels: return "multiple default labels in one switch";
  case ParseErrorCode::LabelFollowedByDeclarationRequiresC23: return "a label followed by a declaration requires C23";
  case ParseErrorCode::LabelEndOfCompoundStatementRequiresC23:
    return "a label at the end of a compound statement requires C23";
  case ParseErrorCode::LabelRedefinition: return fmt::format("redefinition of label '{}'", quoted_text);
  case ParseErrorCode::UndeclaredLabel: return fmt::format("use of undeclared label '{}'", quoted_text);
  case ParseErrorCode::GotoIntoVariablyModifiedScope:
    return "jump into scope of identifier with variably modified type";
  case ParseErrorCode::SwitchIntoVariablyModifiedScope:
    return "switch jumps into scope of identifier with variably modified type";
  case ParseErrorCode::BracketDepthExceeded:
    return fmt::format("bracket nesting level exceeded maximum of {}", max_bracket_depth);
  case ParseErrorCode::CaseLabelDepthExceeded:
    return fmt::format("case label nesting level exceeded maximum of {}", max_case_label_depth);
  }
  PEPP_UNREACHABLE();
}

ParseError missing_syntax(ParseErrorCode code, SourceSite site) {
  ParseError error(code, site);
  error.prefer_token_diagnostic = true;
  return error;
}

ParseError to_parse_error(const ConstantError &error) { return ParseError{code_of(error.code), error.site}; }

SourceSite site_after_token(SourceSite site) {
  site.location.span = support::LocationInterval(site.location.span.upper());
  return site;
}

SourceSite site_from_offset(const Token &token, std::size_t offset) {
  SourceSite site(token);
  const auto lower = site.location.span.lower();
  const auto upper = site.location.span.upper();
  if (lower.row == upper.row && upper.column - lower.column == token.text.size())
    site.location.span =
        support::LocationInterval(support::Location(lower.row, lower.column + static_cast<u32>(offset)), upper);
  return site;
}

void report_error(CompileContext &ctx, const ParseError &error, const Token &token) {
  if (error.prefer_token_diagnostic && report_if_invalid(token, ctx)) return;
  std::vector<DiagnosticNote> notes;
  if (error.code == ParseErrorCode::GotoIntoVariablyModifiedScope ||
      error.code == ParseErrorCode::SwitchIntoVariablyModifiedScope)
    notes.push_back({error.previous_site.location, fmt::format("'{}' declared here", error.argument)});
  else if (error.previous_site)
    notes.push_back(
        {error.previous_site.location, fmt::format("previous declaration of '{}' is here", error.argument)});
  report_diagnostic(ctx, error.site(), Severity::Error, to_string(error.code, error.argument), std::move(notes));
}

} // namespace pepp::tc::c

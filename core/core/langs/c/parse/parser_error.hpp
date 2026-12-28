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

#include <cstddef>
#include <expected>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include "core/compile/diagnostic/parse_error.hpp"
#include "core/langs/c/source_site.hpp"

namespace pepp::tc::c {

class CompileContext;
struct ConstantError;

enum class ParseErrorCode {
  ExpectedSpecifier,
  DeclaresNothing,
  UnsupportedSpecifier,
  ExpectedType,
  ConflictingTypes,
  ConflictingStorage,
  LongLongRequiresC99,
  RestrictedObject,
  VoidObject,
  UnknownStorageSize,
  RedeclaredKind,
  IncompatibleRedeclaration,
  ConflictingLinkage,
  ThreadLocalFollowsNonThreadLocal,
  NonThreadLocalFollowsThreadLocal,
  ConflictingTypedef,
  TypedefRedefinitionRequiresC11,
  ExpectedName,
  ExpectedSemicolon,
  ExpectedRightParen,
  ExpectedRightBracket,
  IncompleteElement,
  InvalidArrayBound,
  FunctionElement,
  InvalidReturnType,
  QualifiedFunction,
  FileScopeRegister,
  FileScopeAuto,
  StaticBlockFunction,
  IllegalFunctionStorage,
  ThreadLocalFunction,
  ThreadLocalNonGlobal,
  ParameterStorage,
  ConstexprNotVariable,
  ConstexprInvalidType,
  ConstexprRequiresInitializer,
  AutoRequiresInitializer,
  AutoRequiresIdentifier,
  AutoMultipleDeclarators,
  AutoBitField,
  AppearsInOwnInitializer,
  TagInUnderspecifiedDeclaration,
  ConstexprNotRepresentable,
  ConstexprPointerNotNull,
  InlineNonFunction,
  NoreturnNonFunction,
  UndefinedInline,
  StaticLocalInExternInline,
  AlignmentNotPowerOfTwo,
  AlignmentTooBig,
  AlignasUnderaligned,
  AlignasWrongDeclType,
  AlignasRegister,
  AlignasParameter,
  AlignasBitField,
  AlignasMismatch,
  AlignasMissingOnDefinition,
  StaticWithoutBound,
  MisplacedBracketKeyword,
  BracketKeywordRequiresC99,
  VoidParameter,
  DuplicateParameter,
  ExpectedExpression,
  InvalidNumber,
  UnknownIdentifier,
  TypedefAsExpression,
  InvalidOperands,
  InvalidOperand,
  AddressOfRegister,
  ExpectedColon,
  InvalidCondition,
  InvalidConditionalOperands,
  InvalidSubscript,
  NotAssignable,
  InvalidAssignment,
  NotCallable,
  TooFewArguments,
  TooManyArguments,
  InvalidArgument,
  ExpectedTypeName,
  StorageInTypeName,
  AlignasInTypeName,
  NameInTypeName,
  InvalidSizeOperand,
  ArrayTooLarge,
  InvalidCast,
  NotConstant,
  ConstantOverflow,
  ConstantDivisionByZero,
  ConstantShiftOutOfRange,
  NotInitializable,
  BlockExternInitializer,
  UnsupportedInitializer,
  InvalidCompoundLiteralType,
  ExcessInitializers,
  TooManyBracesAroundScalar,
  ArrayDesignatorTooLarge,
  ArrayDesignatorNegative,
  DesignatorForScalar,
  FieldNameNotInRecord,
  ExpectedEqualOrDesignator,
  ArrayInitializerNotList,
  NarrowStringIntoWideChar,
  WideStringIntoChar,
  IncompatibleWideStringIntoWideChar,
  InitializerStringTooLong,
  ExpectedLeftParen,
  ExpectedStringLiteral,
  StaticAssertFailed,
  StaticAssertMessageRequiresC23,
  BitIntWidthTooSmall,
  BitIntWidthTooLarge,
  BitIntRequiresC23,
  EmptyInitializerRequiresC23,
  NotConstantInitializer,
  InvalidFloatSuffix,
  FloatOutOfRange,
  UnsupportedFloatFormat,
  MixedStringPrefixes,
  UnconvertibleString,
  ExpectedComma,
  DuplicateDefaultAssociation,
  CompatibleAssociationTypes,
  IncompleteAssociationType,
  NonObjectAssociationType,
  NoMatchingAssociation,
  Redefinition,
  IncompleteMember,
  FunctionMember,
  DuplicateMember,
  RecordTooLarge,
  NoNamedMembers,
  IncompleteReturn,
  IncompatibleRedefinition,
  FlexibleArrayNotAtEnd,
  FlexibleArrayEmptyStruct,
  FlexibleArrayInStruct,
  FlexibleArrayInArray,
  FlexibleArrayInitialization,
  NotIntegralTypeBitField,
  BitFieldHasNegativeWidth,
  BitFieldWidthExceedsTypeWidth,
  BitFieldHasZeroWidth,
  ExpectedRightBrace,
  ForwardReferenceToEnum,
  EnumValueNotInt,
  EnumeratorIncrementTooLarge,
  EnumTooLarge,
  ExpectedLeftBrace,
  EnumFixedUnderlyingTypeRequiresC23,
  EnumInvalidUnderlying,
  EnumeratorTooLarge,
  EnumeratorWrapped,
  EnumRedeclareTypeMismatch,
  EnumRedeclareFixedMismatch,
  EnumBaseInTypeSpecifier,
  InvalidMemberAccess,
  UnknownMember,
  SizeofTypeofBitField,
  IncompleteParameter,
  ReturnMissingExpression,
  ReturnHasExpression,
  InvalidReturnValue,
  StatementRequiresScalar,
  StatementRequiresInteger,
  ExpectedWhile,
  BreakNotInLoopOrSwitch,
  ContinueNotInLoop,
  ForDeclarationRequiresC99,
  NonLocalVariableInFor,
  NonVariableDeclarationInFor,
  CaseNotInSwitch,
  DefaultNotInSwitch,
  DuplicateCase,
  MultipleDefaultLabels,
  LabelFollowedByDeclarationRequiresC23,
  LabelEndOfCompoundStatementRequiresC23,
  LabelRedefinition,
  UndeclaredLabel,
};

// Returns the diagnostic's message. Some messages insert the given text (e.g., a redeclared identifier).
std::string to_string(ParseErrorCode code, std::string_view quoted_text = {});

// A C syntax or constraint error.
struct ParseError : pepp::tc::ParseError<ParseErrorCode> {
  ParseError(ParseErrorCode code, SourceSite site, std::string_view argument = {}, SourceSite previous_site = {})
      : pepp::tc::ParseError<ParseErrorCode>(code, site.location, argument), expansion(site.expansion),
        previous_site(previous_site) {}
  SourceSite site() const { return {location, expansion}; }

  ExpansionID expansion;
  // The name's earlier declaration or definition. Set only for a redeclaration, a redefinition, or a duplicate
  // parameter or member.
  SourceSite previous_site;
  // If set, an invalid token's lexical diagnostic replaces this error.
  bool prefer_token_diagnostic = false;
};

// Returns an error for syntax missing at the site, with prefer_token_diagnostic set.
ParseError missing_syntax(ParseErrorCode code, SourceSite site);
ParseError to_parse_error(const ConstantError &error);

template <class T> T value_or_throw(std::expected<T, ParseError> result) {
  if (!result) throw result.error();
  else if constexpr (!std::is_void_v<T>) return *std::move(result);
}

// Return an empty site just past the token, keeping its file and expansion.
SourceSite site_after_token(SourceSite site);
// Return the site of the token's text after skipping a number of leading bytes (e.g., skipping 3 bytes of 1.5x leaves
// the x). If the span does not match the text (e.g., after a macro paste), return the site of the whole token.
SourceSite site_from_offset(const Token &token, std::size_t offset);
// Report one diagnostic for a failed declaration. Pass the token where reading stopped.
void report_parse_error(CompileContext &ctx, const ParseError &error, const Token &token);

} // namespace pepp::tc::c

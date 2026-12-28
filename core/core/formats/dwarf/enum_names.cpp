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

#include "core/formats/dwarf/enum_names.hpp"
#include <fmt/format.h>
#include <string_view>
#include "core/math/bitmanip/enums.hpp"

std::string pepp::bts::to_string(Tags value) {
  using enum Tags;
  switch (value) {
  case DW_TAG_array_type: return "DW_TAG_array_type";
  case DW_TAG_class_type: return "DW_TAG_class_type";
  case DW_TAG_entry_point: return "DW_TAG_entry_point";
  case DW_TAG_enumeration_type: return "DW_TAG_enumeration_type";
  case DW_TAG_formal_parameter: return "DW_TAG_formal_parameter";
  case DW_TAG_imported_declaration: return "DW_TAG_imported_declaration";
  case DW_TAG_label: return "DW_TAG_label";
  case DW_TAG_lexical_block: return "DW_TAG_lexical_block";
  case DW_TAG_member: return "DW_TAG_member";
  case DW_TAG_pointer_type: return "DW_TAG_pointer_type";
  case DW_TAG_reference_type: return "DW_TAG_reference_type";
  case DW_TAG_compile_unit: return "DW_TAG_compile_unit";
  case DW_TAG_string_type: return "DW_TAG_string_type";
  case DW_TAG_structure_type: return "DW_TAG_structure_type";
  case DW_TAG_subroutine_type: return "DW_TAG_subroutine_type";
  case DW_TAG_typedef: return "DW_TAG_typedef";
  case DW_TAG_union_type: return "DW_TAG_union_type";
  case DW_TAG_unspecified_parameters: return "DW_TAG_unspecified_parameters";
  case DW_TAG_variant: return "DW_TAG_variant";
  case DW_TAG_common_block: return "DW_TAG_common_block";
  case DW_TAG_common_inclusion: return "DW_TAG_common_inclusion";
  case DW_TAG_inheritance: return "DW_TAG_inheritance";
  case DW_TAG_inlined_subroutine: return "DW_TAG_inlined_subroutine";
  case DW_TAG_module: return "DW_TAG_module";
  case DW_TAG_ptr_to_member_type: return "DW_TAG_ptr_to_member_type";
  case DW_TAG_set_type: return "DW_TAG_set_type";
  case DW_TAG_subrange_type: return "DW_TAG_subrange_type";
  case DW_TAG_with_stmt: return "DW_TAG_with_stmt";
  case DW_TAG_access_declaration: return "DW_TAG_access_declaration";
  case DW_TAG_base_type: return "DW_TAG_base_type";
  case DW_TAG_catch_block: return "DW_TAG_catch_block";
  case DW_TAG_const_type: return "DW_TAG_const_type";
  case DW_TAG_constant: return "DW_TAG_constant";
  case DW_TAG_enumerator: return "DW_TAG_enumerator";
  case DW_TAG_file_type: return "DW_TAG_file_type";
  case DW_TAG_friend: return "DW_TAG_friend";
  case DW_TAG_namelist: return "DW_TAG_namelist";
  case DW_TAG_namelist_item: return "DW_TAG_namelist_item";
  case DW_TAG_packed_type: return "DW_TAG_packed_type";
  case DW_TAG_subprogram: return "DW_TAG_subprogram";
  case DW_TAG_template_type_parameter: return "DW_TAG_template_type_parameter";
  case DW_TAG_template_value_parameter: return "DW_TAG_template_value_parameter";
  case DW_TAG_thrown_type: return "DW_TAG_thrown_type";
  case DW_TAG_try_block: return "DW_TAG_try_block";
  case DW_TAG_variant_part: return "DW_TAG_variant_part";
  case DW_TAG_variable: return "DW_TAG_variable";
  case DW_TAG_volatile_type: return "DW_TAG_volatile_type";
  case DW_TAG_dwarf_procedure: return "DW_TAG_dwarf_procedure";
  case DW_TAG_restrict_type: return "DW_TAG_restrict_type";
  case DW_TAG_interface_type: return "DW_TAG_interface_type";
  case DW_TAG_namespace: return "DW_TAG_namespace";
  case DW_TAG_imported_module: return "DW_TAG_imported_module";
  case DW_TAG_unspecified_type: return "DW_TAG_unspecified_type";
  case DW_TAG_partial_unit: return "DW_TAG_partial_unit";
  case DW_TAG_imported_unit: return "DW_TAG_imported_unit";
  case DW_TAG_condition: return "DW_TAG_condition";
  case DW_TAG_shared_type: return "DW_TAG_shared_type";
  case DW_TAG_type_unit: return "DW_TAG_type_unit";
  case DW_TAG_rvalue_reference_type: return "DW_TAG_rvalue_reference_type";
  case DW_TAG_template_alias: return "DW_TAG_template_alias";
  case DW_TAG_coarray_type: return "DW_TAG_coarray_type";
  case DW_TAG_generic_subrange: return "DW_TAG_generic_subrange";
  case DW_TAG_dynamic_type: return "DW_TAG_dynamic_type";
  case DW_TAG_atomic_type: return "DW_TAG_atomic_type";
  case DW_TAG_call_site: return "DW_TAG_call_site";
  case DW_TAG_call_site_parameter: return "DW_TAG_call_site_parameter";
  case DW_TAG_skeleton_unit: return "DW_TAG_skeleton_unit";
  case DW_TAG_immutable_type: return "DW_TAG_immutable_type";
  default:
    return fmt::format("{} TAG value: {:#x}", value < DW_TAG_lo_user ? "Unknown" : "User", bits::to_underlying(value));
  }
}

std::string pepp::bts::to_string(AttributeNames value) {
  using enum AttributeNames;
  if (value == AttributeNames{}) return "DW_AT value: 0";
  switch (value) {
  case DW_AT_sibling: return "DW_AT_sibling";
  case DW_AT_location: return "DW_AT_location";
  case DW_AT_name: return "DW_AT_name";
  case DW_AT_ordering: return "DW_AT_ordering";
  case DW_AT_byte_size: return "DW_AT_byte_size";
  case DW_AT_bit_size: return "DW_AT_bit_size";
  case DW_AT_stmt_list: return "DW_AT_stmt_list";
  case DW_AT_low_pc: return "DW_AT_low_pc";
  case DW_AT_high_pc: return "DW_AT_high_pc";
  case DW_AT_language: return "DW_AT_language";
  case DW_AT_discr: return "DW_AT_discr";
  case DW_AT_discr_value: return "DW_AT_discr_value";
  case DW_AT_visibility: return "DW_AT_visibility";
  case DW_AT_import: return "DW_AT_import";
  case DW_AT_string_length: return "DW_AT_string_length";
  case DW_AT_common_reference: return "DW_AT_common_reference";
  case DW_AT_comp_dir: return "DW_AT_comp_dir";
  case DW_AT_const_value: return "DW_AT_const_value";
  case DW_AT_containing_type: return "DW_AT_containing_type";
  case DW_AT_default_value: return "DW_AT_default_value";
  case DW_AT_inline: return "DW_AT_inline";
  case DW_AT_is_optional: return "DW_AT_is_optional";
  case DW_AT_lower_bound: return "DW_AT_lower_bound";
  case DW_AT_producer: return "DW_AT_producer";
  case DW_AT_prototyped: return "DW_AT_prototyped";
  case DW_AT_return_addr: return "DW_AT_return_addr";
  case DW_AT_start_scope: return "DW_AT_start_scope";
  case DW_AT_bit_stride: return "DW_AT_bit_stride";
  case DW_AT_upper_bound: return "DW_AT_upper_bound";
  case DW_AT_abstract_origin: return "DW_AT_abstract_origin";
  case DW_AT_accessibility: return "DW_AT_accessibility";
  case DW_AT_address_class: return "DW_AT_address_class";
  case DW_AT_artificial: return "DW_AT_artificial";
  case DW_AT_base_types: return "DW_AT_base_types";
  case DW_AT_calling_convention: return "DW_AT_calling_convention";
  case DW_AT_count: return "DW_AT_count";
  case DW_AT_data_member_location: return "DW_AT_data_member_location";
  case DW_AT_decl_column: return "DW_AT_decl_column";
  case DW_AT_decl_file: return "DW_AT_decl_file";
  case DW_AT_decl_line: return "DW_AT_decl_line";
  case DW_AT_declaration: return "DW_AT_declaration";
  case DW_AT_discr_list: return "DW_AT_discr_list";
  case DW_AT_encoding: return "DW_AT_encoding";
  case DW_AT_external: return "DW_AT_external";
  case DW_AT_frame_base: return "DW_AT_frame_base";
  case DW_AT_friend: return "DW_AT_friend";
  case DW_AT_identifier_case: return "DW_AT_identifier_case";
  case DW_AT_namelist_item: return "DW_AT_namelist_item";
  case DW_AT_priority: return "DW_AT_priority";
  case DW_AT_segment: return "DW_AT_segment";
  case DW_AT_specification: return "DW_AT_specification";
  case DW_AT_static_link: return "DW_AT_static_link";
  case DW_AT_type: return "DW_AT_type";
  case DW_AT_use_location: return "DW_AT_use_location";
  case DW_AT_variable_parameter: return "DW_AT_variable_parameter";
  case DW_AT_virtuality: return "DW_AT_virtuality";
  case DW_AT_vtable_elem_location: return "DW_AT_vtable_elem_location";
  case DW_AT_allocated: return "DW_AT_allocated";
  case DW_AT_associated: return "DW_AT_associated";
  case DW_AT_data_location: return "DW_AT_data_location";
  case DW_AT_byte_stride: return "DW_AT_byte_stride";
  case DW_AT_entry_pc: return "DW_AT_entry_pc";
  case DW_AT_use_UTF8: return "DW_AT_use_UTF8";
  case DW_AT_extension: return "DW_AT_extension";
  case DW_AT_ranges: return "DW_AT_ranges";
  case DW_AT_trampoline: return "DW_AT_trampoline";
  case DW_AT_call_column: return "DW_AT_call_column";
  case DW_AT_call_file: return "DW_AT_call_file";
  case DW_AT_call_line: return "DW_AT_call_line";
  case DW_AT_description: return "DW_AT_description";
  case DW_AT_binary_scale: return "DW_AT_binary_scale";
  case DW_AT_decimal_scale: return "DW_AT_decimal_scale";
  case DW_AT_small: return "DW_AT_small";
  case DW_AT_decimal_sign: return "DW_AT_decimal_sign";
  case DW_AT_digit_count: return "DW_AT_digit_count";
  case DW_AT_picture_string: return "DW_AT_picture_string";
  case DW_AT_mutable: return "DW_AT_mutable";
  case DW_AT_threads_scaled: return "DW_AT_threads_scaled";
  case DW_AT_explicit: return "DW_AT_explicit";
  case DW_AT_object_pointer: return "DW_AT_object_pointer";
  case DW_AT_endianity: return "DW_AT_endianity";
  case DW_AT_elemental: return "DW_AT_elemental";
  case DW_AT_pure: return "DW_AT_pure";
  case DW_AT_recursive: return "DW_AT_recursive";
  case DW_AT_signature: return "DW_AT_signature";
  case DW_AT_main_subprogram: return "DW_AT_main_subprogram";
  case DW_AT_data_bit_offset: return "DW_AT_data_bit_offset";
  case DW_AT_const_expr: return "DW_AT_const_expr";
  case DW_AT_enum_class: return "DW_AT_enum_class";
  case DW_AT_linkage_name: return "DW_AT_linkage_name";
  case DW_AT_string_length_bit_size: return "DW_AT_string_length_bit_size";
  case DW_AT_string_length_byte_size: return "DW_AT_string_length_byte_size";
  case DW_AT_rank: return "DW_AT_rank";
  case DW_AT_str_offsets_base: return "DW_AT_str_offsets_base";
  case DW_AT_addr_base: return "DW_AT_addr_base";
  case DW_AT_rnglists_base: return "DW_AT_rnglists_base";
  case DW_AT_dwo_name: return "DW_AT_dwo_name";
  case DW_AT_reference: return "DW_AT_reference";
  case DW_AT_rvalue_reference: return "DW_AT_rvalue_reference";
  case DW_AT_macros: return "DW_AT_macros";
  case DW_AT_call_all_calls: return "DW_AT_call_all_calls";
  case DW_AT_call_all_source_calls: return "DW_AT_call_all_source_calls";
  case DW_AT_call_all_tail_calls: return "DW_AT_call_all_tail_calls";
  case DW_AT_call_return_pc: return "DW_AT_call_return_pc";
  case DW_AT_call_value: return "DW_AT_call_value";
  case DW_AT_call_origin: return "DW_AT_call_origin";
  case DW_AT_call_parameter: return "DW_AT_call_parameter";
  case DW_AT_call_pc: return "DW_AT_call_pc";
  case DW_AT_call_tail_call: return "DW_AT_call_tail_call";
  case DW_AT_call_target: return "DW_AT_call_target";
  case DW_AT_call_target_clobbered: return "DW_AT_call_target_clobbered";
  case DW_AT_call_data_location: return "DW_AT_call_data_location";
  case DW_AT_call_data_value: return "DW_AT_call_data_value";
  case DW_AT_noreturn: return "DW_AT_noreturn";
  case DW_AT_alignment: return "DW_AT_alignment";
  case DW_AT_export_symbols: return "DW_AT_export_symbols";
  case DW_AT_deleted: return "DW_AT_deleted";
  case DW_AT_defaulted: return "DW_AT_defaulted";
  case DW_AT_loclists_base: return "DW_AT_loclists_base";
  default: return fmt::format("Unknown AT value: {:x}", bits::to_underlying(value));
  }
}

std::string pepp::bts::to_string(AttributeForms value) {
  using enum AttributeForms;
  if (value == AttributeForms{}) return "DW_FORM value: 0";
  switch (value) {
  case DW_FORM_addr: return "DW_FORM_addr";
  case DW_FORM_block2: return "DW_FORM_block2";
  case DW_FORM_block4: return "DW_FORM_block4";
  case DW_FORM_data2: return "DW_FORM_data2";
  case DW_FORM_data4: return "DW_FORM_data4";
  case DW_FORM_data8: return "DW_FORM_data8";
  case DW_FORM_string: return "DW_FORM_string";
  case DW_FORM_block: return "DW_FORM_block";
  case DW_FORM_block1: return "DW_FORM_block1";
  case DW_FORM_data1: return "DW_FORM_data1";
  case DW_FORM_flag: return "DW_FORM_flag";
  case DW_FORM_sdata: return "DW_FORM_sdata";
  case DW_FORM_strp: return "DW_FORM_strp";
  case DW_FORM_udata: return "DW_FORM_udata";
  case DW_FORM_ref_addr: return "DW_FORM_ref_addr";
  case DW_FORM_ref1: return "DW_FORM_ref1";
  case DW_FORM_ref2: return "DW_FORM_ref2";
  case DW_FORM_ref4: return "DW_FORM_ref4";
  case DW_FORM_ref8: return "DW_FORM_ref8";
  case DW_FORM_ref_udata: return "DW_FORM_ref_udata";
  case DW_FORM_indirect: return "DW_FORM_indirect";
  case DW_FORM_sec_offset: return "DW_FORM_sec_offset";
  case DW_FORM_exprloc: return "DW_FORM_exprloc";
  case DW_FORM_flag_present: return "DW_FORM_flag_present";
  case DW_FORM_strx: return "DW_FORM_strx";
  case DW_FORM_addrx: return "DW_FORM_addrx";
  case DW_FORM_ref_sup4: return "DW_FORM_ref_sup4";
  case DW_FORM_strp_sup: return "DW_FORM_strp_sup";
  case DW_FORM_data16: return "DW_FORM_data16";
  case DW_FORM_line_strp: return "DW_FORM_line_strp";
  case DW_FORM_ref_sig8: return "DW_FORM_ref_sig8";
  case DW_FORM_implicit_const: return "DW_FORM_implicit_const";
  case DW_FORM_loclistx: return "DW_FORM_loclistx";
  case DW_FORM_rnglistx: return "DW_FORM_rnglistx";
  case DW_FORM_ref_sup8: return "DW_FORM_ref_sup8";
  case DW_FORM_strx1: return "DW_FORM_strx1";
  case DW_FORM_strx2: return "DW_FORM_strx2";
  case DW_FORM_strx3: return "DW_FORM_strx3";
  case DW_FORM_strx4: return "DW_FORM_strx4";
  case DW_FORM_addrx1: return "DW_FORM_addrx1";
  case DW_FORM_addrx2: return "DW_FORM_addrx2";
  case DW_FORM_addrx3: return "DW_FORM_addrx3";
  case DW_FORM_addrx4: return "DW_FORM_addrx4";
  default: return fmt::format("Unknown FORM value: {:x}", bits::to_underlying(value));
  }
}

std::string pepp::bts::to_string(UnitTypes value) {
  using enum UnitTypes;
  switch (value) {
  case DW_UT_compile: return "DW_UT_compile";
  case DW_UT_type: return "DW_UT_type";
  case DW_UT_partial: return "DW_UT_partial";
  case DW_UT_skeleton: return "DW_UT_skeleton";
  case DW_UT_split_compile: return "DW_UT_split_compile";
  case DW_UT_split_type: return "DW_UT_split_type";
  default: return "unknown";
  }
}

std::string pepp::bts::to_string(Languages value) {
  using enum Languages;
  switch (value) {
  case DW_LANG_C89: return "ANSI C";
  case DW_LANG_C: return "non-ANSI C";
  case DW_LANG_Ada83: return "Ada";
  case DW_LANG_C_plus_plus: return "C++";
  case DW_LANG_Cobol74: return "Cobol 74";
  case DW_LANG_Cobol85: return "Cobol 85";
  case DW_LANG_Fortran77: return "FORTRAN 77";
  case DW_LANG_Fortran90: return "Fortran 90";
  case DW_LANG_Pascal83: return "ANSI Pascal";
  case DW_LANG_Modula2: return "Modula 2";
  case DW_LANG_Java: return "Java";
  case DW_LANG_C99: return "ANSI C99";
  case DW_LANG_Ada95: return "ADA 95";
  case DW_LANG_Fortran95: return "Fortran 95";
  case DW_LANG_PLI: return "PLI";
  case DW_LANG_ObjC: return "Objective C";
  case DW_LANG_ObjC_plus_plus: return "Objective C++";
  case DW_LANG_UPC: return "Unified Parallel C";
  case DW_LANG_D: return "D";
  case DW_LANG_Python: return "Python";
  case DW_LANG_OpenCL: return "OpenCL";
  case DW_LANG_Go: return "Go";
  case DW_LANG_Modula3: return "Modula 3";
  case DW_LANG_Haskell: return "Haskell";
  case DW_LANG_C_plus_plus_03: return "C++03";
  case DW_LANG_C_plus_plus_11: return "C++11";
  case DW_LANG_OCaml: return "OCaml";
  case DW_LANG_Rust: return "Rust";
  case DW_LANG_C11: return "C11";
  case DW_LANG_Swift: return "Swift";
  case DW_LANG_Julia: return "Julia";
  case DW_LANG_Dylan: return "Dylan";
  case DW_LANG_C_plus_plus_14: return "C++14";
  case DW_LANG_Fortran03: return "Fortran 03";
  case DW_LANG_Fortran08: return "Fortran 08";
  case DW_LANG_RenderScript: return "RenderScript";
  case DW_LANG_Assembler: return "MIPS assembler";
  default:
    return fmt::format("{}: {:#x}", value < DW_LANG_lo_user ? "unknown" : "implementation defined",
                       bits::to_underlying(value));
  }
}

std::string pepp::bts::to_string(BaseTypeEncodings value) {
  using enum BaseTypeEncodings;
  switch (value) {
  case DW_ATE_address: return "machine address";
  case DW_ATE_boolean: return "boolean";
  case DW_ATE_complex_float: return "complex float";
  case DW_ATE_float: return "float";
  case DW_ATE_signed: return "signed";
  case DW_ATE_signed_char: return "signed char";
  case DW_ATE_unsigned: return "unsigned";
  case DW_ATE_unsigned_char: return "unsigned char";
  case DW_ATE_imaginary_float: return "imaginary float";
  case DW_ATE_packed_decimal: return "packed_decimal";
  case DW_ATE_numeric_string: return "numeric_string";
  case DW_ATE_edited: return "edited";
  case DW_ATE_signed_fixed: return "signed_fixed";
  case DW_ATE_unsigned_fixed: return "unsigned_fixed";
  case DW_ATE_decimal_float: return "decimal float";
  case DW_ATE_UTF: return "unicode string";
  case DW_ATE_UCS: return "UCS";
  case DW_ATE_ASCII: return "ASCII";
  default: return value < DW_ATE_lo_user ? "unknown type" : "user defined type";
  }
}

std::string pepp::bts::to_string(Operations value) {
  using enum Operations;
  // Operations declares only the first and last of the lit, reg and breg ranges.
  const auto in = [&](Operations first, Operations last) { return first <= value && value <= last; };
  const auto numbered = [&](std::string_view name, Operations first) {
    return fmt::format("{}{}", name, bits::to_underlying(value) - bits::to_underlying(first));
  };
  if (in(DW_OP_lit0, DW_OP_lit31)) return numbered("DW_OP_lit", DW_OP_lit0);
  else if (in(DW_OP_reg0, DW_OP_reg31)) return numbered("DW_OP_reg", DW_OP_reg0);
  else if (in(DW_OP_breg0, DW_OP_breg31)) return numbered("DW_OP_breg", DW_OP_breg0);
  switch (value) {
  case DW_OP_addr: return "DW_OP_addr";
  case DW_OP_deref: return "DW_OP_deref";
  case DW_OP_const1u: return "DW_OP_const1u";
  case DW_OP_const1s: return "DW_OP_const1s";
  case DW_OP_const2u: return "DW_OP_const2u";
  case DW_OP_const2s: return "DW_OP_const2s";
  case DW_OP_const4u: return "DW_OP_const4u";
  case DW_OP_const4s: return "DW_OP_const4s";
  case DW_OP_const8u: return "DW_OP_const8u";
  case DW_OP_const8s: return "DW_OP_const8s";
  case DW_OP_constu: return "DW_OP_constu";
  case DW_OP_consts: return "DW_OP_consts";
  case DW_OP_dup: return "DW_OP_dup";
  case DW_OP_drop: return "DW_OP_drop";
  case DW_OP_over: return "DW_OP_over";
  case DW_OP_pick: return "DW_OP_pick";
  case DW_OP_swap: return "DW_OP_swap";
  case DW_OP_rot: return "DW_OP_rot";
  case DW_OP_xderef: return "DW_OP_xderef";
  case DW_OP_abs: return "DW_OP_abs";
  case DW_OP_and: return "DW_OP_and";
  case DW_OP_div: return "DW_OP_div";
  case DW_OP_minus: return "DW_OP_minus";
  case DW_OP_mod: return "DW_OP_mod";
  case DW_OP_mul: return "DW_OP_mul";
  case DW_OP_neg: return "DW_OP_neg";
  case DW_OP_not: return "DW_OP_not";
  case DW_OP_or: return "DW_OP_or";
  case DW_OP_plus: return "DW_OP_plus";
  case DW_OP_plus_uconst: return "DW_OP_plus_uconst";
  case DW_OP_shl: return "DW_OP_shl";
  case DW_OP_shr: return "DW_OP_shr";
  case DW_OP_shra: return "DW_OP_shra";
  case DW_OP_xor: return "DW_OP_xor";
  case DW_OP_bra: return "DW_OP_bra";
  case DW_OP_eq: return "DW_OP_eq";
  case DW_OP_ge: return "DW_OP_ge";
  case DW_OP_gt: return "DW_OP_gt";
  case DW_OP_le: return "DW_OP_le";
  case DW_OP_lt: return "DW_OP_lt";
  case DW_OP_ne: return "DW_OP_ne";
  case DW_OP_skip: return "DW_OP_skip";
  case DW_OP_regx: return "DW_OP_regx";
  case DW_OP_fbreg: return "DW_OP_fbreg";
  case DW_OP_bregx: return "DW_OP_bregx";
  case DW_OP_piece: return "DW_OP_piece";
  case DW_OP_deref_size: return "DW_OP_deref_size";
  case DW_OP_xderef_size: return "DW_OP_xderef_size";
  case DW_OP_nop: return "DW_OP_nop";
  case DW_OP_push_object_address: return "DW_OP_push_object_address";
  case DW_OP_call2: return "DW_OP_call2";
  case DW_OP_call4: return "DW_OP_call4";
  case DW_OP_call_ref: return "DW_OP_call_ref";
  case DW_OP_form_tls_address: return "DW_OP_form_tls_address";
  case DW_OP_call_frame_cfa: return "DW_OP_call_frame_cfa";
  case DW_OP_bit_piece: return "DW_OP_bit_piece";
  case DW_OP_implicit_value: return "DW_OP_implicit_value";
  case DW_OP_stack_value: return "DW_OP_stack_value";
  case DW_OP_implicit_pointer: return "DW_OP_implicit_pointer";
  case DW_OP_addrx: return "DW_OP_addrx";
  case DW_OP_constx: return "DW_OP_constx";
  case DW_OP_entry_value: return "DW_OP_entry_value";
  case DW_OP_const_type: return "DW_OP_const_type";
  case DW_OP_regval_type: return "DW_OP_regval_type";
  case DW_OP_deref_type: return "DW_OP_deref_type";
  case DW_OP_xderef_type: return "DW_OP_xderef_type";
  case DW_OP_convert: return "DW_OP_convert";
  case DW_OP_reinterpret: return "DW_OP_reinterpret";
  default: return fmt::format("(Unknown location op {:#x})", bits::to_underlying(value));
  }
}

std::string pepp::bts::to_string(CallFrameOpcodes value) {
  using enum CallFrameOpcodes;
  switch (value) {
  case DW_CFA_nop: return "DW_CFA_nop";
  case DW_CFA_set_loc: return "DW_CFA_set_loc";
  case DW_CFA_advance_loc1: return "DW_CFA_advance_loc1";
  case DW_CFA_advance_loc2: return "DW_CFA_advance_loc2";
  case DW_CFA_advance_loc4: return "DW_CFA_advance_loc4";
  case DW_CFA_offset_extended: return "DW_CFA_offset_extended";
  case DW_CFA_restore_extended: return "DW_CFA_restore_extended";
  case DW_CFA_undefined: return "DW_CFA_undefined";
  case DW_CFA_same_value: return "DW_CFA_same_value";
  case DW_CFA_register: return "DW_CFA_register";
  case DW_CFA_remember_state: return "DW_CFA_remember_state";
  case DW_CFA_restore_state: return "DW_CFA_restore_state";
  case DW_CFA_def_cfa: return "DW_CFA_def_cfa";
  case DW_CFA_def_cfa_register: return "DW_CFA_def_cfa_register";
  case DW_CFA_def_cfa_offset: return "DW_CFA_def_cfa_offset";
  case DW_CFA_def_cfa_expression: return "DW_CFA_def_cfa_expression";
  case DW_CFA_expression: return "DW_CFA_expression";
  case DW_CFA_offset_extended_sf: return "DW_CFA_offset_extended_sf";
  case DW_CFA_def_cfa_sf: return "DW_CFA_def_cfa_sf";
  case DW_CFA_def_cfa_offset_sf: return "DW_CFA_def_cfa_offset_sf";
  case DW_CFA_val_offset: return "DW_CFA_val_offset";
  case DW_CFA_val_offset_sf: return "DW_CFA_val_offset_sf";
  case DW_CFA_val_expression: return "DW_CFA_val_expression";
  case DW_CFA_advance_loc: return "DW_CFA_advance_loc";
  case DW_CFA_offset: return "DW_CFA_offset";
  case DW_CFA_restore: return "DW_CFA_restore";
  default: return fmt::format("(Unknown call frame op {:#x})", bits::to_underlying(value));
  }
}

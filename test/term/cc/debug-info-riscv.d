#name: cc gives RISC-V parameters and local variables no location
#run: cc -march=rv32i -O0 -c -g flat_profile.c
#run: readelf --debug-dump=info flat_profile.o

#...
 <2><[0-9a-f]+>: Abbrev Number: [0-9]+ \(DW_TAG_formal_parameter\)
 +<[0-9a-f]+> +DW_AT_name +: count
 +<[0-9a-f]+> +DW_AT_decl_file +: 1
 +<[0-9a-f]+> +DW_AT_decl_line +: 18
 +<[0-9a-f]+> +DW_AT_type +: .*
 <2><[0-9a-f]+>: Abbrev Number: [0-9]+ \(DW_TAG_variable\)
 +<[0-9a-f]+> +DW_AT_name +: sum
 +<[0-9a-f]+> +DW_AT_decl_file +: 1
 +<[0-9a-f]+> +DW_AT_decl_line +: 19
 +<[0-9a-f]+> +DW_AT_type +: .*
 <2><[0-9a-f]+>: .*
#...

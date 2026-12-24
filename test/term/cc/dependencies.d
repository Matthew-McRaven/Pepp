#name: cc writes make rules under GCC's default names and includes files before the source
#run: cc -c -MMD -MP -include dependencies.h -o divide.obj divide.c
#cmp: divide.d dependencies.expected.mk
#run: cc -MMD -MP -MT divide.obj -include dependencies.h divide.c
#cmp: a-divide.d dependencies.expected.mk
# -M drops the warning.
#run: cc -M -c -MQ "a b" -MT c divide.c quadruple.pep warning.c
#run: cc -E -P -MD -MF - -include dependencies.h macros.c
#run: not cc -c -MF divide.d divide.c

c a\\ b: divide\.c
c a\\ b: warning\.c
macros\.o: macros\.c dependencies\.h
int from_header;
FIRST SECOND
error: '-MF', '-MT', '-MQ' and '-MP' require '-M', '-MM', '-MD' or '-MMD'

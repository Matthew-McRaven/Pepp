// 'sizeof' and 'alignof' give a size_t. An array operand of 'sizeof' does not decay.
typedef int *Row[2];
const restrict Row row;
int one;

unsigned long sizes[] = {
    sizeof(int (*)[3]), sizeof row, alignof(long), sizeof(Row) * 2, sizeof(one) + 1,
};

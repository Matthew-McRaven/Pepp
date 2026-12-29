extern int a, b, c;

// || and ! branch to the join block without testing a 0 or 1 again, and '!' swaps the successors of the brif.
int f(void) { return !a && (b || !c); }

// The outer ?: passes the value of the nested ?: on to a second join block.
int h(void) { return a ? a > 2 ? 1 : 2 : 3; }

// Both arms of the ?: branch to the successors of the &&, and the constant comparison folds.
int k(void) { return (a ? b : sizeof(int) == 1) && b; }

struct pair {
  int first, second[2];
};
struct pair make(void);

// A '?:' with record operands passes an address to the join block, and one with void operands passes nothing.
void m(struct pair *p) {
  *p = a ? *p : make();
  b ? (void)f() : (void)0;
}

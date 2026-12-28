extern int a, b, c;

// || and ! branch to the join block without testing a 0 or 1 again, and '!' swaps the successors of the brif.
int f(void) { return !a && (b || !c); }

// The outer ?: passes the value of the nested ?: on to a second join block.
int h(void) { return a ? a > 2 ? 1 : 2 : 3; }

// Both arms of the ?: branch to the successors of the &&, and the constant comparison folds.
int k(void) { return (a ? b : sizeof(int) == 1) && b; }

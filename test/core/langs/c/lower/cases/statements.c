extern int c, n;

// 'continue' and the end of the body jump to the header, and 'break' jumps to the end block, which comes last.
void w(void) { while (c) { if (c > 2) continue; if (c < 0) break; c = c - 1; } }

void g(void) { if (c) n = 1; else n = 2; }

// 'continue' jumps to the increment block, where the left operand of the comma stores before the right one loads.
int s(void) { for (int i = 0; i < n; ++i, ++c) { if (i > 2) continue; c = 5; } return (++n, c); }

// A 'continue' in a 'do' jumps to the condition block.
void d(void) { do { if (c > 2) continue; c = 1; } while (c); }

// A labeled statement starts a block with the name of the label.
void l(void) { top: if (n <= 0) goto done; n -= 1; goto top; done:; }

// (void)x still loads the volatile object.
int keep(void) { volatile int x = 1; (void)x; return x; }

// Case 0 falls through into case 1, 'break' jumps to the epilog, and the switch lists the cases in source order.
void dense(void) { switch (c) { case 2: n = 3; break; case 0: n = 1; case 1: n = 2; break; default: n = 9; } }

// Without a default, the switch jumps to the epilog when no case matches. A negative case value prints with its sign.
int sparse(void) { switch (c) { case -5: return 1; case 1000: return 3; } return 0; }

// A switch on a constant becomes a jump to the matching case, and lowering drops the others.
int folded(void) { switch (2) { case 1: return 1; case 2: return 5; default: return 7; } return 0; }

// 'continue' inside a switch jumps to the header of the enclosing loop.
int skipped(void) { for (;;) { switch (--n) { case 1: continue; default: return n; } } }

// x has its alloc in the entry block, although the switch jumps past the declaration.
int jumped(void) { switch (n) { int x; case 1: x = 5; return x; default: return x; } }

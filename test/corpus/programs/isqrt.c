// Programs for computing the integer square root.
// Max line length is 57, to fit in hacker.book.

/* Modified for Pepp by Matthew McRaven on 2026-12-26, from isqrt.c.txt of https://github.com/hcs0/Hackers-Delight at
   commit 2bcb559da638, under the terms in data/about/dep/hackers-delight.txt. The first version of this file in Pepp's
   git history is the unmodified original.

   - Removed the #include directives and the functions nlz, nbits, isqrt2, isqrt3, isqrt4 and isqrt5, with their
     comments and tests. Each of these functions needs an unsigned of 32 bits, and Pep/10's has 16.
   - Removed the test pairs above 65535 and the line of isqrt1 for such values.
   - Replaced error and the global errors with a count local to main. Removed the output to stdout.
   - main takes void, and divides the size of the test table by the size of an element instead of 4.
   - main returns the sum of the roots, or the negated count of errors if any root is wrong.
   - Added a description of the program. */

// Computes integer square roots by Newton's method, with 16-bit unsigned division and shifts by a variable count.

// ------------------------------ cut1 ---------------------------------
int isqrt1(unsigned x) {
   unsigned x1;
   int s, g0, g1;

   if (x <= 1) return x;
   s = 1;
   x1 = x - 1;
   if (x1 > 255)   {s = s + 4; x1 = x1 >> 8;}
   if (x1 > 15)    {s = s + 2; x1 = x1 >> 4;}
   if (x1 > 3)     {s = s + 1;}

   g0 = 1 << s;                // g0 = 2**s.
   g1 = (g0 + (x >> s)) >> 1;  // g1 = (g0 + x/g0)/2.

   while (g1 < g0) {           // Do while approximations
      g0 = g1;                 // strictly decrease.
      g1 = (g0 + (x/g0)) >> 1;
   }
   return g0;
}
// ------------------------------ cut1 ---------------------------------

int main(void) {
   int i, r, n, errors, sum;
   static unsigned test[] = {0,0, 1,1, 2,1, 3,1, 4,2, 5,2,
      6,2, 7,2, 8,2, 9,3, 10,3, 11,3, 12,3, 13,3, 14,3,
      15,3, 16,4, 17,4, 18,4, 19,4, 20,4, 21,4, 22,4, 23,4,
      24,4, 25,5, 26,5, 27,5, 28,5, 29,5, 30,5, 31,5,
      32,5, 33,5, 34,5, 35,5, 36,6, 37,6, 38,6, 39,6, 40,6,
      99,9, 100,10, 101,10, 289,17, 65535,255};

   n = sizeof(test)/sizeof(test[0]);
   errors = 0;
   sum = 0;

   for (i = 0; i < n; i += 2) {
      r = isqrt1(test[i]);
      if (r != test[i+1]) errors = errors + 1;
      sum = sum + r;}

   return errors == 0 ? sum : -errors;
}

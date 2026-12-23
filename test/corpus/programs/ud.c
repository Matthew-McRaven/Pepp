/* BEEBS ud benchmark

   This version, copyright (C) 2014-2019 Embecosm Limited and University of
   Bristol

   Contributor James Pallister <james.pallister@bristol.ac.uk>
   Contributor Jeremy Bennett <jeremy.bennett@embecosm.com>

   This file is part of Embench and was formerly part of the Bristol/Embecosm
   Embedded Benchmark Suite.

   SPDX-License-Identifier: GPL-3.0-or-later */

/* Modified for Pepp by Matthew McRaven on 2026-12-22, from src/ud/libud.c of
   https://github.com/embench/embench-iot at commit 09c2ed8c3b70.

   - Removed `#include <string.h>`, `#include "support.h"`, the macro LOCAL_SCALE_FACTOR, the variable
     `volatile int chkerr`, the commented-out function fabs and the editor settings at the end.
   - Removed the functions verify_benchmark, initialise_benchmark, warm_caches and benchmark, and the prototype of
     benchmark_body.
   - Changed benchmark_body: replaced the parameters lsf and gsf with `void`, and removed the two loops repeating the
     body and `__attribute__((noinline))`. Replaced `chkerr = ludcmp(nmax, n);` and `return chkerr;` with
     `return ludcmp(nmax, n);`, and removed the commented-out `chkerr = ludcmp(nmax, n, eps);`.
   - Added main. It replaces the comparison in verify_benchmark with a checksum of x and of the result of
     benchmark_body.
   - Added a description of the program.
   - The body of ludcmp, the loops filling a and b, and the declarations of a, b, x and ludcmp are unchanged.
   - Reformatted with clang-format. */

// Solves six linear equations by LU decomposition, with `long` multiplication and division in nested loops.

/* MDH WCET BENCHMARK SUITE. */

/*************************************************************************/
/*                                                                       */
/*   SNU-RT Benchmark Suite for Worst Case Timing Analysis               */
/*   =====================================================               */
/*                              Collected and Modified by S.-S. Lim      */
/*                                           sslim@archi.snu.ac.kr       */
/*                                         Real-Time Research Group      */
/*                                        Seoul National University      */
/*                                                                       */
/*                                                                       */
/*        < Features > - restrictions for our experimental environment   */
/*                                                                       */
/*          1. Completely structured.                                    */
/*               - There are no unconditional jumps.                     */
/*               - There are no exit from loop bodies.                   */
/*                 (There are no 'break' or 'return' in loop bodies)     */
/*          2. No 'switch' statements.                                   */
/*          3. No 'do..while' statements.                                */
/*          4. Expressions are restricted.                               */
/*               - There are no multiple expressions joined by 'or',     */
/*                'and' operations.                                      */
/*          5. No library calls.                                         */
/*               - All the functions needed are implemented in the       */
/*                 source file.                                          */
/*                                                                       */
/*                                                                       */
/*************************************************************************/
/*                                                                       */
/*  FILE: ludcmp.c                                                       */
/*  SOURCE : Turbo C Programming for Engineering                         */
/*                                                                       */
/*  DESCRIPTION :                                                        */
/*                                                                       */
/*     Simultaneous linear equations by LU decomposition.                */
/*     The arrays a[][] and b[] are input and the array x[] is output    */
/*     row vector.                                                       */
/*     The variable n is the number of equations.                        */
/*     The input arrays are initialized in function main.                */
/*                                                                       */
/*                                                                       */
/*  REMARK :                                                             */
/*                                                                       */
/*  EXECUTION TIME :                                                     */
/*                                                                       */
/*                                                                       */
/*************************************************************************/

/*************************************************************************
 *  This file:
 *
 *  - Name changed to "ud.c"
 *  - Modified for use with Uppsala/Paderborn tool
 *    : doubles changed to int
 *    : some tests removed
 *  - Program is much more linear, all loops will run to end
 *  - Purpose: test the effect of conditional flows
 *
 *************************************************************************/

/*
** Benchmark Suite for Real-Time Applications, by Sung-Soo Lim
**
**    III-4. ludcmp.c : Simultaneous Linear Equations by LU Decomposition
**                 (from the book C Programming for EEs by Hyun Soon Ahn)
*/

long int a[20][20], b[20], x[20];

int ludcmp(int nmax, int n);

static int benchmark_body(void) {
  int i, j, nmax = 20, n = 5;
  long int /* eps, */ w;

  /* eps = 1.0e-6; */

  /* Init loop */
  for (i = 0; i <= n; i++) {
    w = 0; /* data to fill in cells */
    for (j = 0; j <= n; j++) {
      a[i][j] = (i + 1) + (j + 1);
      if (i == j) /* only once per loop pass */
        a[i][j] *= 2;
      w += a[i][j];
    }
    b[i] = w;
  }

  return ludcmp(nmax, n);
}

int ludcmp(int nmax, int n) {
  int i, j, k;
  long w, y[100];

  /* if(n > 99 || eps <= 0.0) return(999); */
  for (i = 0; i < n; i++) {
    /* if(fabs(a[i][i]) <= eps) return(1); */
    for (j = i + 1; j <= n; j++) /* triangular loop vs. i */
    {
      w = a[j][i];
      if (i != 0) /* sub-loop is conditional, done
                     all iterations except first of the
                     OUTER loop */
        for (k = 0; k < i; k++) w -= a[j][k] * a[k][i];
      a[j][i] = w / a[i][i];
    }
    for (j = i + 1; j <= n; j++) /* triangular loop vs. i */
    {
      w = a[i + 1][j];
      for (k = 0; k <= i; k++) /* triangular loop vs. i */
        w -= a[i + 1][k] * a[k][j];
      a[i + 1][j] = w;
    }
  }
  y[0] = b[0];
  for (i = 1; i <= n; i++) /* iterates n times */
  {
    w = b[i];
    for (j = 0; j < i; j++) /* triangular sub loop */
      w -= a[i][j] * y[j];
    y[i] = w;
  }
  x[n] = y[n] / a[n][n];
  for (i = n - 1; i >= 0; i--) /* iterates n times */
  {
    w = y[i];
    for (j = i + 1; j <= n; j++) /* triangular sub loop */
      w -= a[i][j] * x[j];
    x[i] = w / a[i][i];
  }
  return (0);
}

int main(void) {
  const int result = benchmark_body();
  unsigned short checksum = (unsigned short)result;
  for (int i = 0; i < 20; ++i) checksum = (unsigned short)(checksum * 31 + x[i]);
  return checksum & 0x7FFF;
}

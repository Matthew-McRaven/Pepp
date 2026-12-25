/* BEEBS edn benchmark

   This version, copyright (C) 2014-2019 Embecosm Limited and University of
   Bristol

   Contributor James Pallister <james.pallister@bristol.ac.uk>
   Contributor Jeremy Bennett <jeremy.bennett@embecosm.com>

   This file is part of Embench and was formerly part of the Bristol/Embecosm
   Embedded Benchmark Suite.

   SPDX-License-Identifier: GPL-3.0-or-later

   Original code from: WCET Benchmarks,
       http://www.mrtc.mdh.se/projects/wcet/benchmarks.html

   Permission to license under GPL obtained by email from Björn Lisper */

/* Modified for Pepp by Matthew McRaven on 2026-12-22, from src/edn/libedn.c of
   https://github.com/embench/embench-iot at commit 09c2ed8c3b70.

   - Removed `#include <string.h>`, `#include "support.h"`, the editor settings at the end of the file, and the macro
     LOCAL_SCALE_FACTOR with its comment.
   - Removed the functions initialise_benchmark, warm_caches, benchmark and verify_benchmark, and the prototype of
     benchmark_body.
   - Changed benchmark_body: replaced the parameters lsf and gsf with `void`, and removed the two loops repeating the
     body, `__attribute__((noinline))` and the unused variable j.
   - Changed the type of the variable e from `int` to `long int`, since codebook returns a value wider than 16 bits.
   - Replaced `scaler * x[i]` with `(long)scaler * x[i]` in vec_mpy1.
   - Replaced `b[i] * a[i]` with `(long)b[i] * a[i]`, and `b[i] * b[i]` with `(long)b[i] * b[i]`, in mac.
   - Replaced `array1[i + j] * coeff[j]` with `(long)array1[i + j] * coeff[j]` in fir.
   - Replaced `x0 * h0`, `x1 * h0`, `x1 * h1` and `x0 * h1` with `(long)x0 * h0`, `(long)x1 * h0`, `(long)x1 * h1` and
     `(long)x0 * h1` in fir_no_red_ld.
   - Replaced `b[n - 1] * k[n - 1]` with `(long)b[n - 1] * k[n - 1]`, and `b[i] * k[i]` with `(long)b[i] * k[i]`, in
     latsynth.
   - Replaced `d[k * j] - d[k * (7 - j)]` with `(long)d[k * j] - d[k * (7 - j)]` in jpegdct, where the difference
     reaches 43480.
   - Inserted `(long)` before the `(short)` cast in each multiplication by an element of r, in the assignments to t[0],
     t[1], t[2], t[3] and t[8] in jpegdct.
   - Inserted `(long)` before the `(short)` cast of each value shifted right by n, in the assignments to d[1 * k],
     d[3 * k], d[5 * k] and d[7 * k] in jpegdct, since n reaches 16.
   - Replaced `d -= 64` with `d -= 8 * p`, placed before `p -= 7`, in jpegdct. Each pass advances d by 8 * p elements
     (64, then 8), so upstream's `d -= 64` left d 56 elements before the array.
   - Added fold and main. main replaces the comparison in verify_benchmark with a checksum of output, c, d and e, and of
     a, which jpegdct writes and verify_benchmark ignores.
   - Added a description of the program.
   - The bodies of iir1 and codebook, the prototypes of the kernels, the macros N and ORDER, the values of in_a and
     in_b, and the declarations of a, b, c, d and output are unchanged.
   - Reformatted with clang-format, which also wrapped the long line of the latsynth banner and started the new line
     with `*`. */

// Runs signal-processing kernels on `short` arrays, including FIR, IIR and lattice filters, a dot product and a JPEG
// discrete cosine transform.

/*
 * MDH WCET BENCHMARK SUITE.
 */

/************************************************************************
 *	Simple vector multiply				*
 ************************************************************************/

/*
 * Changes: JG 2005/12/22: Inserted prototypes, changed type of main to int
 * etc. Added parenthesis in expressions in jpegdct. Removed unused variable
 * dx. Changed int to long to avoid problems when compiling to 16 bit target
 * Indented program.
 * JG 2006-01-27: Removed code in codebook
 */

#define N 100
#define ORDER 50

void vec_mpy1(short y[], const short x[], short scaler);
long int mac(const short *a, const short *b, long int sqr, long int *sum);
void fir(const short array1[], const short coeff[], long int output[]);
void fir_no_red_ld(const short x[], const short h[], long int y[]);
long int latsynth(short b[], const short k[], long int n, long int f);
void iir1(const short *coefs, const short *input, long int *optr, long int *state);
long int codebook(long int mask, long int bitchanged, long int numbasis, long int codeword, long int g, const short *d,
                  short ddim, short theta);
void jpegdct(short *d, short *r);

void vec_mpy1(short y[], const short x[], short scaler) {
  long int i;

  for (i = 0; i < 150; i++) y[i] += (((long)scaler * x[i]) >> 15);
}

/*****************************************************
 *			Dot Product	      *
 *****************************************************/
long int mac(const short *a, const short *b, long int sqr, long int *sum) {
  long int i;
  long int dotp = *sum;

  for (i = 0; i < 150; i++) {
    dotp += (long)b[i] * a[i];
    sqr += (long)b[i] * b[i];
  }

  *sum = dotp;
  return sqr;
}

/*****************************************************
 *		FIR Filter		     *
 *****************************************************/
void fir(const short array1[], const short coeff[], long int output[]) {
  long int i, j, sum;

  for (i = 0; i < N - ORDER; i++) {
    sum = 0;
    for (j = 0; j < ORDER; j++) {
      sum += (long)array1[i + j] * coeff[j];
    }
    output[i] = sum >> 15;
  }
}

/****************************************************
*	FIR Filter with Redundant Load Elimination

By doing two outer loops simultaneously, you can potentially  reuse data (depending on the DSP architecture).
x and h  only  need to be loaded once, therefore reducing redundant loads.
This reduces memory bandwidth and power.
*****************************************************/
void fir_no_red_ld(const short x[], const short h[], long int y[]) {
  long int i, j;
  long int sum0, sum1;
  short x0, x1, h0, h1;
  for (j = 0; j < 100; j += 2) {
    sum0 = 0;
    sum1 = 0;
    x0 = x[j];
    for (i = 0; i < 32; i += 2) {
      x1 = x[j + i + 1];
      h0 = h[i];
      sum0 += (long)x0 * h0;
      sum1 += (long)x1 * h0;
      x0 = x[j + i + 2];
      h1 = h[i + 1];
      sum0 += (long)x1 * h1;
      sum1 += (long)x0 * h1;
    }
    y[j] = sum0 >> 15;
    y[j + 1] = sum1 >> 15;
  }
}

/*******************************************************
 *	Lattice Synthesis	           *
 * This function doesn't follow the typical DSP multiply two  vector operation, but it will point out the compiler's
 *flexibility   ********************************************************/
long int latsynth(short b[], const short k[], long int n, long int f) {
  long int i;

  f -= (long)b[n - 1] * k[n - 1];
  for (i = n - 2; i >= 0; i--) {
    f -= (long)b[i] * k[i];
    b[i + 1] = b[i] + ((k[i] * (f >> 16)) >> 16);
  }
  b[0] = f >> 16;
  return f;
}

/*****************************************************
 *			IIR Filter		     *
 *****************************************************/
void iir1(const short *coefs, const short *input, long int *optr, long int *state) {
  long int x;
  long int t;
  long int n;

  x = input[0];
  for (n = 0; n < 50; n++) {
    t = x + ((coefs[2] * state[0] + coefs[3] * state[1]) >> 15);
    x = t + ((coefs[0] * state[0] + coefs[1] * state[1]) >> 15);
    state[1] = state[0];
    state[0] = t;
    coefs += 4; /* point to next filter coefs  */
    state += 2; /* point to next filter states */
  }
  *optr++ = x;
}

/*****************************************************
 *	Vocoder Codebook Search 	     *
 *****************************************************/
long int codebook(long int mask, long int bitchanged, long int numbasis, long int codeword, long int g, const short *d,
                  short ddim, short theta)
/*
 * dfm (mask=d  bitchanged=1 numbasis=17  codeword=e[0] , g=d, d=a, ddim=c,
 * theta =1
 */
{
  long int j;

  /*
   * Remove along with the code below.
   *
   long int        tmpMask;

   tmpMask = mask << 1;
   */
  for (j = bitchanged + 1; j <= numbasis; j++) {

    /*
     * The following code is removed since it gave a memory access exception.
     * It is OK since the return value does not control the flow.
     * The loop always iterates a fixed number of times independent of the loop body.

        if (theta == !(!(codeword & tmpMask)))
          g += *(d + bitchanged * ddim + j);
        else
          g -= *(d + bitchanged * ddim + j);
        tmpMask <<= 1;
    */
  }
  return g;
}

/*****************************************************
 *		JPEG Discrete Cosine Transform 		     *
 *****************************************************/
void jpegdct(short *d, short *r) {
  long int t[12];
  short i, j, k, m, n, p;
  for (k = 1, m = 0, n = 13, p = 8; k <= 8; k += 7, m += 3, n += 3, d -= 8 * p, p -= 7) {
    for (i = 0; i < 8; i++, d += p) {
      for (j = 0; j < 4; j++) {
        t[j] = d[k * j] + d[k * (7 - j)];
        t[7 - j] = (long)d[k * j] - d[k * (7 - j)];
      }
      t[8] = t[0] + t[3];
      t[9] = t[0] - t[3];
      t[10] = t[1] + t[2];
      t[11] = t[1] - t[2];
      d[0] = (t[8] + t[10]) >> m;
      d[4 * k] = (t[8] - t[10]) >> m;
      t[8] = (long)(short)(t[11] + t[9]) * r[10];
      d[2 * k] = t[8] + (short)((t[9] * r[9]) >> n);
      d[6 * k] = t[8] + (short)((t[11] * r[11]) >> n);
      t[0] = (long)(short)(t[4] + t[7]) * r[2];
      t[1] = (long)(short)(t[5] + t[6]) * r[0];
      t[2] = t[4] + t[6];
      t[3] = t[5] + t[7];
      t[8] = (long)(short)(t[2] + t[3]) * r[8];
      t[2] = (long)(short)t[2] * r[1] + t[8];
      t[3] = (long)(short)t[3] * r[3] + t[8];
      d[7 * k] = (long)(short)(t[4] * r[4] + t[0] + t[2]) >> n;
      d[5 * k] = (long)(short)(t[5] * r[6] + t[1] + t[3]) >> n;
      d[3 * k] = (long)(short)(t[6] * r[5] + t[1] + t[2]) >> n;
      d[1 * k] = (long)(short)(t[7] * r[7] + t[0] + t[3]) >> n;
    }
  }
}

static short a[200];
static short b[200];
static short c;
static long int d;
static long int e;
static long int output[200];

static int benchmark_body(void) {
  short unsigned int in_a[200] = {
      0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800, 0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800,
      0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800, 0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800,
      0x0200, 0xf800, 0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800, 0xf300, 0x0400, 0x0000, 0x07ff,
      0x0c00, 0x0800, 0x0200, 0xf800, 0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800, 0xf300, 0x0400,
      0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800, 0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800,
      0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800, 0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800,
      0x0200, 0xf800, 0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800, 0xf300, 0x0400, 0x0000, 0x07ff,
      0x0c00, 0x0800, 0x0200, 0xf800, 0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800, 0xf300, 0x0400,
      0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800, 0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800,
      0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800, 0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800,
      0x0200, 0xf800, 0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800, 0xf300, 0x0400, 0x0000, 0x07ff,
      0x0c00, 0x0800, 0x0200, 0xf800, 0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800, 0xf300, 0x0400,
      0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800, 0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800,
      0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800, 0x0200, 0xf800, 0xf300, 0x0400, 0x0000, 0x07ff, 0x0c00, 0x0800,
      0x0200, 0xf800, 0xf300, 0x0400};
  short unsigned int in_b[200] = {
      0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400, 0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400,
      0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400, 0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00,
      0xf600, 0xf400, 0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400, 0xf200, 0xf000, 0x0c60, 0x0c40,
      0x0c20, 0x0c00, 0xf600, 0xf400, 0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400, 0xf200, 0xf000,
      0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400, 0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400,
      0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400, 0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00,
      0xf600, 0xf400, 0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400, 0xf200, 0xf000, 0x0c60, 0x0c40,
      0x0c20, 0x0c00, 0xf600, 0xf400, 0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400, 0xf200, 0xf000,
      0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400, 0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400,
      0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400, 0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00,
      0xf600, 0xf400, 0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400, 0xf200, 0xf000, 0x0c60, 0x0c40,
      0x0c20, 0x0c00, 0xf600, 0xf400, 0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400, 0xf200, 0xf000,
      0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400, 0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400,
      0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00, 0xf600, 0xf400, 0xf200, 0xf000, 0x0c60, 0x0c40, 0x0c20, 0x0c00,
      0xf600, 0xf400, 0xf200, 0xf000};
  c = 0x3;
  d = 0xAAAA;
  e = 0xEEEE;

  for (int i = 0; i < 200; i++) {
    a[i] = in_a[i];
    b[i] = in_b[i];
  }
  /*
   * Declared as memory variable so it doesn't get optimized out
   */

  vec_mpy1(a, b, c);
  c = mac(a, b, (long int)c, (long int *)output);
  fir(a, b, output);
  fir_no_red_ld(a, b, output);
  d = latsynth(a, b, N, d);
  iir1(a, b, &output[100], output);
  e = codebook(d, 1, 17, e, d, a, c, 1);
  jpegdct(a, b);

  return 0;
}

static unsigned short fold(unsigned short checksum, long value) {
  checksum = (unsigned short)(checksum * 31 + (unsigned short)value);
  return (unsigned short)(checksum * 31 + (unsigned short)(value >> 16));
}

int main(void) {
  benchmark_body();
  unsigned short checksum = 0;
  for (int i = 0; i < 200; ++i) checksum = fold(checksum, output[i]);
  checksum = fold(checksum, c);
  checksum = fold(checksum, d);
  checksum = fold(checksum, e);
  for (int i = 0; i < 200; ++i) checksum = fold(checksum, a[i]);
  return checksum & 0x7FFF;
}

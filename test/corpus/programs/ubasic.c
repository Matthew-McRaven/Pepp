/*
 * Copyright (c) 2006, Adam Dunkels
 * Copyright (c) 2013, Danyil Bohdan
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the author nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 */

/* Modified for Pepp by Matthew McRaven on 2026-12-22, from tests.c of https://github.com/adamdunkels/ubasic at commit
   cc07193c231e. The first version of this file in Pepp's git history is the unmodified original.

   - Replaced the #include directives. The file now includes the library functions from core/crt/libc and the
     interpreter from ubasic/, and defines NULL.
   - Added a checksum, and record and record_string, which update it.
   - Lowered the loop limits of program_loop from 126, 126 and 10 to 2, 2 and 1. 126 * 126 * 10 exceeds a 16-bit int.
   - Added program_gosub, copied from use-ubasic.c in the same commit, and program_primes.
   - Removed the timing and the messages from run.
   - Replaced each assertion with a call of record. Added calls which run the new programs and record the result of
     program_primes. main returns the low 15 bits of the checksum.
   - Added a description of the program. */

// Interprets BASIC source text with a recursive-descent parser, and looks up jump targets in a linked list.

#include "../../../core/crt/libc/atoi.c"
#include "../../../core/crt/libc/isdigit.c"
#include "../../../core/crt/libc/memcpy.c"
#include "../../../core/crt/libc/strchr.c"
#include "../../../core/crt/libc/strlen.c"
#include "../../../core/crt/libc/strncmp.c"

#define NULL ((void *)0)

static unsigned short checksum;

static void record(int value) {
  checksum = (unsigned short)(checksum * 31 + value);
}

static void record_string(const char *text) {
  for(; *text != 0; ++text) {
    record(*text);
  }
}

#include "ubasic/tokenizer.c"
#include "ubasic/ubasic.c"

static const char program_let[] =
"10 let a = 42\n\
20 end\n";

static const char program_goto[] =
"10 goto 50\n\
20 goto 40\n\
30 goto 60\n\
40 goto 30\n\
50 goto 20\n\
60 let c = 108\n\
70 end\n";

static const char program_loop[] =
"10 for i = 0 to 2\n\
20 for j = 0 to 2\n\
30 for k = 0 to 1\n\
40 let a = i * j * k\n\
rem 45 print a, i, j, k\n\
50 next k\n\
60 next j\n\
70 next i\n\
80 end\n";

static const char program_fibs[] =
"20 let a = 1\n\
40 let b = 1\n\
60 for i = 0 to 8\n\
80 let b = a + b\n\
100 let a = b - a\n\
rem 120 print a, b\n\
140 next i\n\
160 end\n";

static const char program_peek_poke[] =
"10 peek 100 + 20 + 3, a\n\
20 peek 123, z\n\
30 poke 100 - 1, 99\n\
40 poke 0, 0\n\
50 end\n";

static const char program_gosub[] =
"10 gosub 100\n\
20 for i = 1 to 10\n\
30 print i\n\
40 next i\n\
50 print \"end\"\n\
60 end\n\
100 print \"subroutine\"\n\
110 return\n";

static const char program_primes[] =
"10 let c = 0\n\
20 let n = 2\n\
30 let d = 2\n\
40 if d * d > n then goto 80\n\
50 if n % d = 0 then goto 90\n\
60 let d = d + 1\n\
70 goto 40\n\
80 let c = c + (n - 1) * 2\n\
90 let n = n + 1\n\
100 if n < 14 then goto 30 else goto 110\n\
110 print \"sum\", c\n\
120 end\n";

/*---------------------------------------------------------------------------*/
VARIABLE_TYPE peek(VARIABLE_TYPE arg) {
    return arg;
}

/*---------------------------------------------------------------------------*/
void poke(VARIABLE_TYPE arg, VARIABLE_TYPE value) {
    record(arg == value);
}

/*---------------------------------------------------------------------------*/
void run(const char program[]) {
  ubasic_init_peek_poke(program, &peek, &poke);

  do {
    ubasic_run();
  } while(!ubasic_finished());
}

/*---------------------------------------------------------------------------*/
int
main(void)
{
  run(program_let);
  record(ubasic_get_variable(0));

  run(program_goto);
  record(ubasic_get_variable(2));

  run(program_loop);
  record(ubasic_get_variable(0));

  run(program_fibs);
  record(ubasic_get_variable(1));

  run(program_peek_poke);
  record(ubasic_get_variable(0));
  record(ubasic_get_variable(25));

  run(program_gosub);

  run(program_primes);
  record(ubasic_get_variable(2));

  return checksum & 0x7FFF;
}
/*---------------------------------------------------------------------------*/

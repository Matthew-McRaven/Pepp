/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
// Interprets stack machine bytecode that computes a greatest common divisor, a Fibonacci number and a prime count.
#define STACK_DEPTH 32
#define FRAME_DEPTH 16
#define LOCALS 3

// Operands follow their opcode. A jump or call target is an index into the code.
enum opcode {
  OP_HALT,
  OP_PUSH,  // value
  OP_LOAD,  // local
  OP_STORE, // local
  OP_ADD,
  OP_SUB,
  OP_MUL,
  OP_MOD,
  OP_LT,
  OP_LE,
  OP_EQ,
  OP_JMP,  // target
  OP_JZ,   // target
  OP_CALL, // target, argument count
  OP_RET,
};

struct frame {
  int return_pc;
  int locals[LOCALS];
};

struct machine {
  int stack[STACK_DEPTH];
  struct frame frames[FRAME_DEPTH];
  int sp;
  int fp;
};

// clang-format off
// Computes gcd(a, b). Local 0 holds a, and local 1 holds b.
static const unsigned char gcd_code[] = {
    /*  0 */ OP_LOAD, 1, OP_JZ, 21,                               // while b != 0
    /*  4 */ OP_LOAD, 0, OP_LOAD, 1, OP_MOD, OP_STORE, 2,         // t = a % b
    /* 11 */ OP_LOAD, 1, OP_STORE, 0, OP_LOAD, 2, OP_STORE, 1,    // a = b, b = t
    /* 19 */ OP_JMP, 0,
    /* 21 */ OP_LOAD, 0, OP_HALT,                                 // return a
};

// Computes fib(n). Local 0 holds n.
static const unsigned char fib_code[] = {
    /*  0 */ OP_LOAD, 0, OP_CALL, 6, 1, OP_HALT,
    // fib(n)
    /*  6 */ OP_LOAD, 0, OP_PUSH, 2, OP_LT, OP_JZ, 16,            // if n < 2
    /* 13 */ OP_LOAD, 0, OP_RET,                                  // return n
    /* 16 */ OP_LOAD, 0, OP_PUSH, 1, OP_SUB, OP_CALL, 6, 1,       // fib(n - 1)
    /* 24 */ OP_LOAD, 0, OP_PUSH, 2, OP_SUB, OP_CALL, 6, 1,       // fib(n - 2)
    /* 32 */ OP_ADD, OP_RET,
};

// Counts the primes up to n. Local 0 holds n.
static const unsigned char primes_code[] = {
    /*  0 */ OP_PUSH, 0, OP_STORE, 1, OP_PUSH, 2, OP_STORE, 2,    // count = 0, k = 2
    /*  8 */ OP_LOAD, 2, OP_LOAD, 0, OP_LE, OP_JZ, 34,            // while k <= n
    /* 15 */ OP_LOAD, 2, OP_CALL, 37, 1,                          // count += is_prime(k)
    /* 20 */ OP_LOAD, 1, OP_ADD, OP_STORE, 1,
    /* 25 */ OP_LOAD, 2, OP_PUSH, 1, OP_ADD, OP_STORE, 2,         // ++k
    /* 32 */ OP_JMP, 8,
    /* 34 */ OP_LOAD, 1, OP_HALT,                                 // return count
    // is_prime(k)
    /* 37 */ OP_PUSH, 2, OP_STORE, 1,                             // d = 2
    /* 41 */ OP_LOAD, 1, OP_LOAD, 1, OP_MUL, OP_LOAD, 0, OP_LE,   // while d * d <= k
    /* 49 */ OP_JZ, 73,
    /* 51 */ OP_LOAD, 0, OP_LOAD, 1, OP_MOD, OP_PUSH, 0, OP_EQ,   // if k % d == 0
    /* 59 */ OP_JZ, 64,
    /* 61 */ OP_PUSH, 0, OP_RET,                                  // return 0
    /* 64 */ OP_LOAD, 1, OP_PUSH, 1, OP_ADD, OP_STORE, 1,         // ++d
    /* 71 */ OP_JMP, 41,
    /* 73 */ OP_PUSH, 1, OP_RET,                                  // return 1
};
// clang-format on

static void push(struct machine *m, int value) { m->stack[m->sp++] = value; }

static int pop(struct machine *m) { return m->stack[--m->sp]; }

static int apply(enum opcode op, int lhs, int rhs) {
  switch (op) {
  case OP_ADD: return lhs + rhs;
  case OP_SUB: return lhs - rhs;
  case OP_MUL: return lhs * rhs;
  case OP_MOD: return lhs % rhs;
  case OP_LT: return lhs < rhs;
  case OP_LE: return lhs <= rhs;
  case OP_EQ: return lhs == rhs;
  default: return 0;
  }
}

// Runs the code with the arguments in locals 0 and 1, and returns the value on top of the stack at OP_HALT.
static int run(const unsigned char *code, int first, int second) {
  static struct machine m;
  m.sp = 0;
  m.fp = 0;
  m.frames[0].locals[0] = first;
  m.frames[0].locals[1] = second;
  int pc = 0;
  while (code[pc] != OP_HALT) {
    const enum opcode op = code[pc++];
    switch (op) {
    case OP_PUSH: push(&m, code[pc++]); break;
    case OP_LOAD: push(&m, m.frames[m.fp].locals[code[pc++]]); break;
    case OP_STORE: m.frames[m.fp].locals[code[pc++]] = pop(&m); break;
    case OP_JMP: pc = code[pc]; break;
    case OP_JZ: pc = pop(&m) ? pc + 1 : code[pc]; break;
    case OP_CALL: {
      const int target = code[pc++];
      int count = code[pc++];
      m.frames[++m.fp].return_pc = pc;
      while (count > 0) m.frames[m.fp].locals[--count] = pop(&m);
      pc = target;
      break;
    }
    case OP_RET: pc = m.frames[m.fp--].return_pc; break;
    default: {
      const int rhs = pop(&m);
      const int lhs = pop(&m);
      push(&m, apply(op, lhs, rhs));
      break;
    }
    }
  }
  return pop(&m);
}

int main(void) {
  const int gcd = run(gcd_code, 1071, 462);
  const int fibonacci = run(fib_code, 9, 0);
  const int prime_count = run(primes_code, 30, 0);
  return (gcd * 31 + fibonacci) * 31 + prime_count;
}

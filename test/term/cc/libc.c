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
#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Returns 1 if strtok finds the tokens of C23 7.26.5.9p8.
static int check_tokens(void) {
  static char text[] = "?a???b,,,#c";
  if (strcmp(strtok(text, "?"), "a") != 0 || strcmp(strtok(NULL, ","), "??b") != 0) return 0;
  return strcmp(strtok(NULL, "#,"), "c") == 0 && !strtok(NULL, "?") && !strtok(NULL, "c");
}

// Returns 1 if each function handles its boundary inputs (e.g., truncation, padding and the null character).
static int check_strings(void) {
  char copy[6] = "?????";
  const char *found = strrchr("abca", 'a');
  if (strcmp(strcpy(copy, "ab"), "ab") != 0 || strcmp("ab", "abc") >= 0 || strcmp("\xff", "a") <= 0) return 0;
  strncpy(copy, "xyz", 2);
  if (memcmp(copy, "xy\0??", 6) != 0) return 0;
  strncpy(copy, "z", 5);
  if (memcmp(copy, "z\0\0\0\0", 6) != 0) return 0;
  if (*found != 'a' || found[1] != '\0' || *strrchr("ab", '\0') != '\0' || strrchr("ab", 'c')) return 0;
  if (strspn("abca-", "cba") != 4 || strspn("ab", "ab") != 2 || strcspn("ab-", "-+") != 2 || strcspn("ab", "") != 2)
    return 0;
  if (strcmp(strstr("aabaac", "aac"), "aac") != 0 || strstr("aab", "abc") || strcmp(strstr("ab", ""), "ab") != 0)
    return 0;
  strcat(strcpy(copy, "a"), "b");
  if (strcmp(strncat(copy, "cd", 1), "abc") != 0 || strcmp(strncat(copy, "d", 3), "abcd") != 0) return 0;
  if (memccpy(copy, "x\xffz", 0xff, 3) != copy + 2 || memccpy(copy, "yz", 'z', 1) ||
      memcmp(copy,
             "y\xff"
             "cd",
             5) != 0)
    return 0;
  if (memset_explicit(copy, 'e', 2) != copy || strcmp(copy, "eecd") != 0) return 0;
  if (strcmp(strpbrk("abcd", "dc"), "cd") != 0 || strpbrk("ab", "c")) return 0;
  if (memchr("abc", 'c', 2) || *(char *)memchr("a\0c", 'c', 3) != 'c') return 0;
  return check_tokens() && abs(-3) == 3 && isprint(' ') && isprint('~') && !isprint('\n') && !isprint(127);
}

// Returns 1 if the blocks are aligned, distinct and zeroed by calloc, and if oversized requests fail.
static int check_allocation(void) {
  char *odd = malloc(3);
  char *empty = malloc(0);
  long *zeros = calloc(2, sizeof *zeros);
  if (!odd || !empty || !zeros || odd == empty || (char *)zeros == empty) return 0;
  if (((size_t)odd | (size_t)empty | (size_t)zeros) % __BIGGEST_ALIGNMENT__ != 0) return 0;
  if (zeros[0] != 0 || zeros[1] != 0) return 0;
  if (memalignment(odd) < __BIGGEST_ALIGNMENT__ || memalignment(odd + 1) != 1 || memalignment(NULL) != 0) return 0;
  free(odd);
  free(NULL);
  // The product passed to calloc wraps around to 0.
  return !malloc((size_t)-1) && !calloc((size_t)-1 / 2 + 1, 2);
}

// Returns 1 if snprintf and sprintf format each accepted conversion, and snprintf truncates the text to fit.
static int check_formats(void) {
  char text[64];
  const int length = snprintf(text, sizeof text, "%d %i %u %ld %lx %#o %#x %hhd %hhu %c%s", -5, 0, 60000u,
                              -2147483647L - 1, 0xBEEFCAFEul, 8, 255, 511, 300, 'c', "str");
  if (length != 51 || strcmp(text, "-5 0 60000 -2147483648 beefcafe 010 0xff -1 44 cstr") != 0) return 0;
  if (snprintf(text, 4, "%s", "abcdef") != 6 || strcmp(text, "abc") != 0) return 0;
  return snprintf(NULL, 0, "%p", (void *)text) > 2 && sprintf(text, "%s", "") == 0 && text[0] == '\0';
}

int main(int argc, char *argv[]) {
  char number[4];
  size_t length;
  if (argc != 1 || argv[1]) return 2;
#ifndef __riscv
  if (argv[0][0] != '\0') return 2;
#endif
  memcpy(number, "65x", sizeof number);
  length = strlen(number);
  printf("%c%d", atoi(number), (int)length);
  printf("%c", isdigit(number[0]) && !isdigit(number[2]) ? 'y' : 'n');
  printf("%c", check_strings() ? 'y' : 'n');
  printf("%c", check_allocation() ? 'y' : 'n');
  printf("%c", check_formats() ? 'y' : 'n');
  if (__builtin_printf(" %s", "out") != 4 || fprintf(stderr, " %d", 7) != 2) return 1;
  puts("");
  return 0;
}

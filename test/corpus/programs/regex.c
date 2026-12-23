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
// Matches regular expressions against strings by backtracking, and checksums each leftmost match's start and length.
#define UNBOUNDED 0x7fff
#define COUNT(array) ((int)(sizeof(array) / sizeof(array[0])))

struct match {
  int start;
  int length;
};

static const char *match_here(const char *pattern, const char *text);

// Returns the length of the atom starting the pattern, either one character or a bracketed set.
static int atom_length(const char *pattern) {
  if (*pattern != '[') return 1;
  int length = pattern[1] == '^' ? 2 : 1;
  while (pattern[length] != ']') ++length;
  return length + 1;
}

// Returns true if the set starting at the '[' accepts the character.
static bool in_set(const char *set, char c) {
  ++set;
  const bool negated = *set == '^';
  if (negated) ++set;
  bool found = false;
  while (*set != ']') {
    if (set[1] == '-' && set[2] != ']') {
      if (c >= set[0] && c <= set[2]) found = true;
      set += 3;
    } else if (*set++ == c) found = true;
  }
  return found != negated;
}

// Returns true if the atom accepts the character. Rejecting the terminating null stops repetition at the end.
static bool match_atom(const char *atom, char c) {
  if (c == '\0') return false;
  else if (*atom == '.') return true;
  else if (*atom == '[') return in_set(atom, c);
  else return *atom == c;
}

// Returns the end of a match of the repeated atom and then the rest of the pattern, or null if there is none.
// Tries the most repetitions first.
static const char *match_repeat(const char *atom, const char *rest, const char *text, int min, int max) {
  int count = 0;
  while (count < max && match_atom(atom, text[count])) ++count;
  while (count >= min) {
    const char *end = match_here(rest, text + count);
    if (end) return end;
    --count;
  }
  return nullptr;
}

// Returns the end of the pattern's match at the start of the text, or null if there is none.
static const char *match_here(const char *pattern, const char *text) {
  if (*pattern == '\0') return text;
  else if (pattern[0] == '$' && pattern[1] == '\0') return *text == '\0' ? text : nullptr;
  const char *rest = pattern + atom_length(pattern);
  switch (*rest) {
  case '*': return match_repeat(pattern, rest + 1, text, 0, UNBOUNDED);
  case '+': return match_repeat(pattern, rest + 1, text, 1, UNBOUNDED);
  case '?': return match_repeat(pattern, rest + 1, text, 0, 1);
  default: return match_atom(pattern, *text) ? match_here(rest, text + 1) : nullptr;
  }
}

// Returns true if the text contains a match, and reports the leftmost one. A leading '^' allows only the start.
static bool search(const char *pattern, const char *text, struct match *found) {
  const bool anchored = *pattern == '^';
  if (anchored) ++pattern;
  const char *start = text;
  do {
    const char *end = match_here(pattern, start);
    if (end) {
      found->start = (int)(start - text);
      found->length = (int)(end - start);
      return true;
    }
  } while (!anchored && *start++ != '\0');
  return false;
}

static const char *const patterns[] = {
    "o.o", "^[A-Z][a-z]+", "[0-9]+$", "colou?r", "[a-z0-9_]+@[a-z]+", "a.*c", "x+y*z", "[^a-z ]+", "^$", "[a-c-]+d?$",
};

static const char *const texts[] = {
    "the brown fox", "Colour, color: 1024", "mail bob_7@pep now", "xxz abc-cab-d", "",
};

int main(void) {
  long sum = 0;
  int matches = 0;
  for (int i = 0; i < COUNT(patterns); ++i) {
    for (int j = 0; j < COUNT(texts); ++j) {
      struct match found;
      int match_value = 0;
      if (search(patterns[i], texts[j], &found)) {
        match_value = 1 + found.start * 100 + found.length;
        ++matches;
      }
      sum = (sum * 31 + match_value) % 32749;
    }
  }
  return (int)((sum + matches * 257L) % 32749);
}

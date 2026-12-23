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
// Parses `long` integers in bases 2, 10 and 16, formats each valid one, and checks that parsing the result returns the
// same value.
#define LONG_LIMIT 2147483647L
#define TEXT_SIZE 40
#define MODULUS 32749
#define COUNT(array) ((int)(sizeof(array) / sizeof(array[0])))

enum parse_error { PARSE_OK, PARSE_NO_DIGITS, PARSE_BAD_DIGIT, PARSE_RANGE };

struct input {
  const char *text;
  int base;
};

struct format {
  int base;
  int width;
  char pad;
};

static const struct input inputs[] = {
    {"0", 10},
    {"  42", 10},
    {"-17", 10},
    {"+2147483647", 10},
    {"-2147483648", 10},
    {"2147483648", 10},
    {"-2147483649", 10},
    {"7fffffff", 16},
    {"-80000000", 16},
    {"80000000", 16},
    {"1A2b", 16},
    {"-deadbee", 16},
    {"101101", 2},
    {"-1111111111111111", 2},
    {"100000000000000000000000000000000", 2},
    {"  +00099999", 10},
    {"", 10},
    {"  -", 10},
    {"- 5", 10},
    {"12a", 10},
    {"102", 2},
    {"4096 ", 10},
};

static const struct format formats[] = {
    {2, 0, ' '},
    {10, 14, ' '},
    {10, 12, '0'},
    {16, 10, '0'},
};

// Returns the value of a hexadecimal digit, or -1 for any other character.
static int digit_value(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  else if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  else if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  else return -1;
}

// Reads optional spaces, an optional sign and digits up to the end of the string. Writes the value only on success.
static enum parse_error parse_long(const char *text, int base, long *value) {
  while (*text == ' ') ++text;
  const bool negative = *text == '-';
  if (*text == '-' || *text == '+') ++text;
  if (*text == '\0') return PARSE_NO_DIGITS;

  // The magnitude of the most negative long is LONG_LIMIT + 1.
  const unsigned long limit = negative ? LONG_LIMIT + 1UL : LONG_LIMIT;
  unsigned long magnitude = 0;
  for (; *text != '\0'; ++text) {
    const int digit = digit_value(*text);
    if (digit < 0 || digit >= base) return PARSE_BAD_DIGIT;
    else if (magnitude > (limit - digit) / base) return PARSE_RANGE;
    magnitude = magnitude * base + digit;
  }

  // LONG_LIMIT + 1 does not fit in a long, so negate one less than the magnitude.
  if (negative && magnitude != 0) *value = -(long)(magnitude - 1) - 1;
  else *value = (long)magnitude;
  return PARSE_OK;
}

// Writes the number left-padded to at least the requested width and returns the count of characters. A '0' pad follows
// the minus sign, while any other pad precedes it.
static int format_long(char *out, long value, int base, int width, char pad) {
  const bool negative = value < 0;
  unsigned long magnitude = negative ? 0UL - (unsigned long)value : (unsigned long)value;
  char digits[32];
  int count = 0;
  do {
    digits[count++] = "0123456789abcdef"[magnitude % base];
    magnitude /= base;
  } while (magnitude != 0);

  int length = 0;
  int fill = width - count - (negative ? 1 : 0);
  if (negative && pad == '0') out[length++] = '-';
  while (fill-- > 0) out[length++] = pad;
  if (negative && pad != '0') out[length++] = '-';
  while (count > 0) out[length++] = digits[--count];
  out[length] = '\0';
  return length;
}

static long mix(long sum, long value) { return (sum * 31 + value % MODULUS) % MODULUS; }

static long check_round_trip(long sum, long value, const struct format *format) {
  char text[TEXT_SIZE];
  const int length = format_long(text, value, format->base, format->width, format->pad);
  for (int i = 0; i < length; ++i) sum = mix(sum, text[i]);
  long parsed = 0;
  const bool same = parse_long(text, format->base, &parsed) == PARSE_OK && parsed == value;
  return mix(sum, same ? length : -length);
}

int main(void) {
  long sum = 0;
  for (int i = 0; i < COUNT(inputs); ++i) {
    long value = 0;
    const enum parse_error error = parse_long(inputs[i].text, inputs[i].base, &value);
    sum = mix(sum, error);
    if (error == PARSE_OK) {
      sum = mix(mix(sum, value / MODULUS), value);
      for (int j = 0; j < COUNT(formats); ++j) sum = check_round_trip(sum, value, &formats[j]);
    }
  }
  return (int)sum;
}

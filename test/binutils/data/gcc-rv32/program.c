// Each construct makes GCC write a different directive or relocation.
extern int external(int);
static int hits;
static int history[8];
int shared __attribute__((common));
char buffer[4096];
int table[4] = {1, 2, 3, 4};
const char *names[] = {"first", "\0012\033[0m"};
static const double ratio = 1.5;
double scale(void) { return ratio; }
__attribute__((weak)) int adjust(int value) { return value + hits; }
extern int adjusted(int) __attribute__((alias("adjust")));

int record(int value, int limit) {
  history[hits++ & 7] = value;
  if (value > limit) return external(value);
  return table[limit & 3] + adjust(limit) + shared;
}

int is_above(unsigned value, unsigned limit) { return value > limit; }

int select(int key) {
  switch (key) {
  case 0: return 5;
  case 1: return external(9);
  case 2: return 77;
  case 3: return external(1);
  case 4: return hits;
  case 5: return buffer[key];
  }
  return 0;
}

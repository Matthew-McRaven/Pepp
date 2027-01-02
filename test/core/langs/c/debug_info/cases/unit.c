extern int imported, unused;
int imported_function(char *text);
void unused_function(void);
int tentative;
int tentative;
static const char hidden = 'x';
int *address = &imported;
_Thread_local int per_thread;
#line 40 "other.c"
static int count(int step, const char *name) {
  static int total;
  extern int imported;
  { static int total = 2; int copy = total; tentative = copy; }
  total += step;
  return total + name[0] + hidden;
}
int main(void) {
  count(imported_function(0), "a");
  // The 'for' gets a DW_TAG_lexical_block. Its body gets none, since 'extern' declares no local.
  for (int i = 0; i < 2; ++i) { extern int imported; tentative += imported; }
  return 0;
}
int variadic(int n, char (*rows)[n], ...) { return rows[0][n - 1]; }

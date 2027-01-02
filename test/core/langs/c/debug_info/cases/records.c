struct Node {
  struct Node *next;
  char tag;
  int value;
} list;
union Number {
  char bytes[4];
  long whole;
} number;
struct {
  unsigned char kind;
  unsigned low : 3;
  unsigned : 2;
  unsigned middle : 6;
  unsigned high : 9;
  _Bool last : 1;
  union {
    int a;
    char b;
  };
  const char rest[];
} fields;

// An initializer converts to the object's type, and a function designator decays to a pointer.
int fn(void);
int one = 42, two = 1wb;
int (*fp)(void) = fn;

// Parentheses keep the type and category of the expression inside.
int grouped = (1 + 2) * 3;
void parentheses(void) { (one); }

typeof(nullptr) null = (nullptr);
int *null_pointer = nullptr;
_Bool from_null = nullptr, t = true, f = false;
char bound[true + 1];

// A controlling expression loses qualifiers and decays. The selection takes its result expression's type and category.
int arr[3];
const int cn = 1;
double d;
void selections(void) {
  _Generic(arr, int *: one, default: d);
  _Generic(cn, int: one, default: d);
  _Generic(cn, const int: one, default: d);
}
// '_Generic' evaluates neither the controlling expression nor an unselected association, so the bound is constant.
char selected_bound[_Generic(one++, int: 2, default: 1 / 0)];
int *selected_null = _Generic(1, int: 0, default: one);
double selected_double = _Generic(1, int: 2.5, default: 3.5);

// The tree drops va_start's second argument, which is optional.
void variadic(int n, ...) {
  __builtin_va_list list, copy;
  __builtin_va_start(list, n);
  __builtin_va_start(list);
  __builtin_va_copy(copy, list);
  __builtin_va_arg(copy, const long *const);
  __builtin_va_end(copy);
}

// Every use in one function designates one array, and the other function has its own.
unsigned own_name(void) { return __func__ == __FUNCTION__ ? sizeof __func__ : 0; }
const char *other_name(void) { return __func__; }

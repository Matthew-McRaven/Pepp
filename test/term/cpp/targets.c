#ifdef __pep10__
int target = __SIZEOF_INT__;
#elif defined(__riscv)
int target = __riscv_xlen;
#endif

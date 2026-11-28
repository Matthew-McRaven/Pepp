/* The vectors end at 0xFFFF, and every other section is placed directly below the one after it. */
SECTIONS {
  memvec 0xFFFF - (6*2) : { *(memvec) }
  text ADDR(memvec) - SIZEOF(text) : { *(text) }
  stack ADDR(text) - SIZEOF(stack) : { *(stack) }
}

/* The vectors end at the address of .BURN, and every other section is placed directly below the one after it. */
SECTIONS {
  memvec .BURN + 1 - SIZEOF(memvec) : { *(memvec) }
  text ADDR(memvec) - SIZEOF(text) : { *(text) }
  stack ADDR(text) - SIZEOF(stack) : { *(stack) }
}

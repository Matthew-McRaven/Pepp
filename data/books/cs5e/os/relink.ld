/* os.ld with "os." on each output section, below a user program at 0. Used to build an image for the old simulator. */
SECTIONS {
  /DISCARD/ : { *(.debug*) }
  usr.text 0 : { user.*(*) }
  os.memvec .BURN + 1 - SIZEOF(os.memvec) : { os.elf(memvec) }
  os.text ADDR(os.memvec) - SIZEOF(os.text) : { os.elf(text) }
  os.stack ADDR(os.text) - SIZEOF(os.stack) : { os.elf(stack) }
}

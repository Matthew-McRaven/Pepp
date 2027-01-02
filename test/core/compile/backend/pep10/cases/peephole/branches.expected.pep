;BR c stays because data precedes c, BRNE done because no RET is conditional, BR far because no line declares far, and
;BR loop because it leads to itself.
a:
b:
         NOTA
         BR      c
         .WORD   5
c:
         NOTA
         BRNE    done
         RET
         NOTA
done:
         RET
         BR      far
         BRLT    done
         RET
fwd:
         NOTA
back:
         BR      fwd
hop:
         RET
loop:
         BR      loop

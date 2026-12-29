;BR c stays because data precedes c, BRNE done because no RET is conditional, BR far because no line declares far, and
;BR loop because it leads to itself.
         BREQ    a,i
a:
b:
         NOTA
         BR      c,i
         .WORD   5
c:
         NOTA
         BRNE    done,i
         BR      done,i
         NOTA
done:
         RET
         BR      far,i
         BRLT    hop,i
         BR      hop,i
         BRGE    back,i
fwd:
         NOTA
back:
         BR      fwd,i
hop:
         BR      done,i
loop:
         BR      loop,i

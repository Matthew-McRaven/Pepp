#name: a 15-character name fits in the header, a 16-character one does not
#run: ar rcsD lib.a members/fifteen_chars.o members/sixteen__chars.o
#run: ar t lib.a
#cmp: lib.a name-lengths.a.expected

fifteen_chars\.o
sixteen__chars\.o

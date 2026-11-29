#name: ld rejects a malformed --section-start
#ld: --section-start=.text main.o lib.a
#error: is not name=address

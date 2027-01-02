#name: ardump prints errors to stderr and exits with 1
#stream: stderr
#run: not ardump errors.d
# The symbol index of bad-index.a counts more entries than it holds.
#run: not ardump bad-index.a

error at 0x0: not an ar archive
error at 0x44: symbol index offsets extend past its end

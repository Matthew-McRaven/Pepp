// '?:', '&&' and '||' leave each '1 / 0' unevaluated.
extern char ba[1 + 2 * 3], bb[(3 > 2) && (0 || 5)], bc[1 ? 2 : 1 / 0], bd[1 || 1 / 0], be[-1u > 0];
extern char bf[(unsigned char)300], bg[sizeof(long) * 2], bh[7 % 3 << 1], bi[~0u >> 4], bj[5 > 3 ? 10 : 20];
extern char bk[2][3][2 * 2], bm[1 + (0 && 1 / 0)];
// A bit-precise sum wraps at its own width.
extern char bn[1 + (1uwb + 1uwb)];
// A cast truncates a floating constant, even inside parentheses.
extern char bp[(int)2.9 + 1], bq[(int)(2.9)];

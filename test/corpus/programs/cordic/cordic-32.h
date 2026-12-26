//Cordic in 32 bit signed fixed point math
//Function is valid for arguments in range -pi/2 -- pi/2
//for values pi/2--pi: value = half_pi-(theta-half_pi) and similarly for values -pi---pi/2
//
// 1.0 = 1073741824
// 1/k = 0.6072529350088812561694
// pi = 3.1415926536897932384626

/* Modified for Pepp by Matthew McRaven on 2026-12-26, from generated/cordic-32.h of https://github.com/johnhw/cordic at
   commit b32d0fae7bbf, under the MIT license in data/about/dep/cordic.txt. The first version of this file in Pepp's git
   history is the unmodified original.

   - Added the suffix _32 to the function, the table and the macros, since cordic-16.h defines the same names.
   - Changed int to int32_t, except for the loop index and the count of iterations, since Pep/10's int has 16 bits. The
     including file must define int32_t. */

//Constants
#define cordic_1K_32 0x26DD3B6A
#define half_pi_32 0x6487ED51
#define MUL_32 1073741824.000000
#define CORDIC_NTAB_32 32
int32_t cordic_ctab_32 [] = {0x3243F6A8, 0x1DAC6705, 0x0FADBAFC, 0x07F56EA6, 0x03FEAB76, 0x01FFD55B, 0x00FFFAAA, 0x007FFF55, 0x003FFFEA, 0x001FFFFD, 0x000FFFFF, 0x0007FFFF, 0x0003FFFF, 0x0001FFFF, 0x0000FFFF, 0x00007FFF, 0x00003FFF, 0x00001FFF, 0x00000FFF, 0x000007FF, 0x000003FF, 0x000001FF, 0x000000FF, 0x0000007F, 0x0000003F, 0x0000001F, 0x0000000F, 0x00000008, 0x00000004, 0x00000002, 0x00000001, 0x00000000, };

void cordic_32(int32_t theta, int32_t *s, int32_t *c, int n)
{
  int k;
  int32_t d, tx, ty, tz;
  int32_t x=cordic_1K_32,y=0,z=theta;
  n = (n>CORDIC_NTAB_32) ? CORDIC_NTAB_32 : n;
  for (k=0; k<n; ++k)
  {
    d = z>>31;
    //get sign. for other architectures, you might want to use the more portable version
    //d = z>=0 ? 0 : -1;
    tx = x - (((y>>k) ^ d) - d);
    ty = y + (((x>>k) ^ d) - d);
    tz = z - ((cordic_ctab_32[k] ^ d) - d);
    x = tx; y = ty; z = tz;
  }  
 *c = x; *s = y;
}

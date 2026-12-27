/* BEEBS tarai benchmark

   Copyright (C) 2014 Embecosm Limited and University of Bristol

   Contributor James Pallister <james.pallister@bristol.ac.uk>

   This file is part of the Bristol/Embecosm Embedded Benchmark Suite.

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program. If not, see <http://www.gnu.org/licenses/>. */

/* Modified for Pepp by Matthew McRaven on 2026-12-26, from src/tarai/libtarai.c of
   https://github.com/mageec/beebs at commit 049ded9f3aeb. The first version of this file in Pepp's git history
   is the unmodified original.

   - Removed the #include directive of support.h, and the macro SCALE_FACTOR with its comment.
   - Replaced the functions benchmark, initialise_benchmark and verify_benchmark by main, which returns the sum of 100
     results of tarai. The variables x, y and z have initializers instead of the assignments in initialise_benchmark.
   - Added a description of the program. */

// Computes the Takeuchi function, which calls itself two or three times in each pass of a loop.

int tarai(int x, int y, int z)
{
    int ox = x;
    int oy = y;

    while (x > y)
    {
        ox = x;
        oy = y;

        x = tarai(x - 1, y, z);
        y = tarai(y - 1, z, ox);

        if (x <= y)
            break;

        z = tarai(z - 1, ox, oy);
    }

    return y;
}

int x = 9, y = 6, z = 3;

int main(void) {
    // One run makes only 19 calls, too few beside the other benchmarks.
    int sum = 0;
    for (int i = 0; i < 100; i++)
        sum += tarai(x, y, z);
    return sum;
}

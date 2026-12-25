/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
// Rereads globals, and record fields through a pointer, with stores and calls between the reads.
struct account {
  int balance;
  int deposits;
  int withdrawals;
};

static struct account accounts[3] = {{100, 0, 0}, {250, 0, 0}, {40, 0, 0}};
static const int amounts[9] = {50, 75, -60, -30, 120, 25, 200, -400, 90};
static int net;
static int checksum;

static void log_amount(int amount) { net += amount; }

static void apply(struct account *account, int amount) {
  if (amount >= 0) {
    account->balance += amount;
    account->deposits += 1;
  } else if (account->balance + amount >= 0) {
    account->balance += amount;
    account->withdrawals += 1;
  }
  log_amount(amount);
  if (account->balance > 300) account->balance -= account->balance / 10;
}

int main(void) {
  for (int i = 0; i < 9; ++i) apply(&accounts[i % 3], amounts[i]);
  for (int i = 0; i < 3; ++i) checksum = checksum * 3 + accounts[i].balance + accounts[i].withdrawals;
  return checksum + net;
}

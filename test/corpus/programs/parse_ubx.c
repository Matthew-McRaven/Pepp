/*
   Paparazzi mcu0 $Id: gps_ubx.c,v 1.4 2011-01-25 09:40:36 plazar Exp $

   Copyright (C) 2003  Pascal Brisset, Antoine Drouin

   This file is part of paparazzi.

   paparazzi is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2, or (at your option)
   any later version.

   paparazzi is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with paparazzi; see the file COPYING.  If not, write to
   the Free Software Foundation, 59 Temple Place - Suite 330,
   Boston, MA 02111-1307, USA.

*/

/* Modified for Pepp by Matthew McRaven on 2026-12-22, from
   bench/parallel/PapaBench/sw/airborne/autopilot/gps_ubx.c of https://github.com/tacle/tacle-bench at commit
   c6a0d73e47bb.

   - Removed every #include, the variables gps_ftow, gps_falt, gps_fspeed, gps_fclimb, gps_fcourse, gps_utm_east,
     gps_utm_north, gps_east, gps_north, gps_mode, gps_pos_available, utm_east0 and utm_north0, and the macro
     RadianOfDeg.
   - Removed the simulator code under `#ifdef SIMUL`, the function parse_gps_msg, which uses float, the commented-out
     switch version of parse_ubx with its `#endif`, and the UART receive macros.
   - Removed the UART setup from gps_init.
   - Added the types uint8_t, uint16_t and bool_t, and the macros TRUE, FALSE, UBX_SYNC1 and UBX_SYNC2, which upstream
     takes from headers.
   - Replaced `( c << 8 )` with `( (uint16_t)c << 8 )` in parse_ubx, since shifting a high byte of 128 or more
     overflows a 16-bit int.
   - Added the byte stream, POLL_PERIOD, fold, main, and fold_msg in place of parse_gps_msg.
   - Added a description of the program.
   - Reformatted with clang-format. */

// Feeds a byte stream to an autopilot's u-blox message parser, and checks for a received message every POLL_PERIOD
// bytes.

typedef unsigned char uint8_t;
typedef unsigned short uint16_t;
typedef uint8_t bool_t;
#define TRUE 1
#define FALSE 0

#define UBX_SYNC1 0xB5
#define UBX_SYNC2 0x62

volatile bool_t gps_msg_received;
#define UBX_MAX_PAYLOAD 255
static uint8_t ubx_msg_buf[UBX_MAX_PAYLOAD];

#define UNINIT 0
#define GOT_SYNC1 1
#define GOT_SYNC2 2
#define GOT_CLASS 3
#define GOT_ID 4
#define GOT_LEN1 5
#define GOT_LEN2 6
#define GOT_PAYLOAD 7
#define GOT_CHECKSUM1 8

static uint8_t ubx_status;
static uint16_t ubx_len;
static uint8_t ubx_msg_idx;
// was static
uint8_t ck_a, ck_b, ubx_id, ubx_class;

void gps_init(void) { ubx_status = UNINIT; }

uint8_t gps_nb_ovrn;

static void parse_ubx(uint8_t c) {
  if (ubx_status < GOT_PAYLOAD) {
    ck_a += c;
    ck_b += ck_a;
  }
  if (ubx_status == UNINIT) {
    if (c == UBX_SYNC1) ubx_status++;
  } else if (ubx_status == GOT_SYNC1) {
    if (c != UBX_SYNC2) goto error;
    ck_a = 0;
    ck_b = 0;
    ubx_status++;
  } else if (ubx_status == GOT_SYNC2) {
    if (gps_msg_received) {
      /* Previous message has not yet been parsed: discard this one */
      gps_nb_ovrn++;
      goto error;
    }
    ubx_class = c;
    ubx_status++;
  } else if (ubx_status == GOT_CLASS) {
    ubx_id = c;
    ubx_status++;
  } else if (ubx_status == GOT_ID) {
    ubx_len = c;
    ubx_status++;
  } else if (ubx_status == GOT_LEN1) {
    ubx_len |= ((uint16_t)c << 8);
    if (ubx_len > UBX_MAX_PAYLOAD) goto error;
    ubx_msg_idx = 0;
    ubx_status++;
  } else if (ubx_status == GOT_LEN2) {
    ubx_msg_buf[ubx_msg_idx] = c;
    ubx_msg_idx++;
    if (ubx_msg_idx >= ubx_len) ubx_status++;
  } else if (ubx_status == GOT_PAYLOAD) {
    if (c != ck_a) goto error;
    ubx_status++;
  } else if (ubx_status == GOT_CHECKSUM1) {
    if (c != ck_b) goto error;
    gps_msg_received = TRUE;
    goto restart;
  } else {
  }
  return;
error:
restart:
  ubx_status = UNINIT;
  return;
}

// Simulated output of the GPS receiver.
// clang-format off
static const uint8_t stream[] = {
    // The start of an NMEA sentence
    0x24, 0x47, 0x50, 0x47, 0x47, 0x41, 0x2c, 0x30, 0x39, 0x34, 0x37,
    // NAV-STATUS
    0xb5, 0x62, 0x01, 0x03, 0x10, 0x00, 0x03, 0x29, 0x51, 0x7b, 0xa7, 0xd5, 0x0a, 0x3c, 0x70, 0xa6,
    0xde, 0x1d, 0x59, 0x97, 0xd7, 0x1e, 0xc4, 0xf0,
    // Noise with a lone first sync byte
    0x00, 0xb5, 0x00, 0xff, 0x62,
    // NAV-POSUTM
    0xb5, 0x62, 0x01, 0x08, 0x12, 0x00, 0x5a, 0x80, 0xa8, 0xd2, 0x03, 0x31, 0x61, 0x93, 0xc7, 0x02,
    0x3a, 0x74, 0xb0, 0xee, 0x33, 0x75, 0xb9, 0x04, 0x11, 0x87,
    // NAV-STATUS with a wrong first checksum byte
    0xb5, 0x62, 0x01, 0x03, 0x10, 0x00, 0x29, 0x4f, 0x77, 0xa1, 0xcd, 0x00, 0x30, 0x62, 0x96, 0xcc,
    0x09, 0x43, 0x7f, 0xbd, 0x02, 0x44, 0x32, 0x7f,
    // NAV-VELNED
    0xb5, 0x62, 0x01, 0x12, 0x24, 0x00, 0xc8, 0xee, 0x1b, 0x45, 0x71, 0x9f, 0xcf, 0x06, 0x3a, 0x70,
    0xa8, 0xe2, 0x23, 0x61, 0xa1, 0xe3, 0x2c, 0x72, 0xba, 0x09, 0x55, 0xa3, 0xf3, 0x4a, 0x9e, 0xf4,
    0x51, 0xab, 0x0c, 0x6a, 0xca, 0x31, 0x95, 0x00, 0x68, 0xd2, 0xd2, 0xec,
    // ACK-ACK, which the parser discards because the previous message is still pending
    0xb5, 0x62, 0x05, 0x01, 0x02, 0x00, 0x01, 0x12, 0x1b, 0x3f,
    // ACK-ACK
    0xb5, 0x62, 0x05, 0x01, 0x02, 0x00, 0x06, 0x24, 0x32, 0x5b,
    // Noise
    0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88,
    // NAV-POSUTM with a wrong second checksum byte
    0xb5, 0x62, 0x01, 0x08, 0x12, 0x00, 0x07, 0x2d, 0x55, 0x7f, 0xab, 0xd9, 0x0e, 0x40, 0x74, 0xaa,
    0xe2, 0x21, 0x5d, 0x9b, 0xdb, 0x22, 0x66, 0xac, 0x1d, 0x20,
    // A header whose length, 300, exceeds UBX_MAX_PAYLOAD
    0xb5, 0x62, 0x02, 0x10, 0x2c, 0x01, 0x07, 0x08, 0x09,
    // A header with a corrupted high length byte, giving a length of 0x9010
    0xb5, 0x62, 0x01, 0x03, 0x10, 0x90, 0x0a, 0x0b,
    // NAV-VELNED
    0xb5, 0x62, 0x01, 0x12, 0x24, 0x00, 0x37, 0x5d, 0x85, 0xaf, 0xdb, 0x0e, 0x3e, 0x70, 0xa4, 0xda,
    0x17, 0x51, 0x8d, 0xcb, 0x10, 0x52, 0x96, 0xdc, 0x29, 0x73, 0xbf, 0x12, 0x62, 0xb4, 0x0d, 0x63,
    0xbb, 0x1a, 0x76, 0xd4, 0x39, 0x9b, 0x04, 0x6a, 0xd2, 0x41, 0x0f, 0xdc,
    // Noise
    0x0d, 0x0a, 0x24,
    // MON-VER with a long payload
    0xb5, 0x62, 0x0a, 0x04, 0x46, 0x00, 0x80, 0xa6, 0xce, 0xf8, 0x29, 0x57, 0x87, 0xb9, 0xed, 0x28,
    0x60, 0x9a, 0xd6, 0x19, 0x59, 0x9b, 0xdf, 0x2a, 0x72, 0xbc, 0x0d, 0x5b, 0xab, 0x02, 0x56, 0xac,
    0x09, 0x63, 0xbf, 0x22, 0x82, 0xe4, 0x4d, 0xb3, 0x20, 0x8a, 0xf6, 0x69, 0xd9, 0x50, 0xc4, 0x3f,
    0xb7, 0x36, 0xb2, 0x35, 0xb5, 0x3c, 0xc0, 0x4b, 0xd3, 0x62, 0xee, 0x81, 0x16, 0xa8, 0x41, 0xd7,
    0x74, 0x13, 0xaf, 0x52, 0xf2, 0x99, 0x42, 0xe8, 0x95, 0x44, 0xf0, 0xa3, 0x1b, 0x24,
    // NAV-STATUS
    0xb5, 0x62, 0x01, 0x03, 0x10, 0x00, 0xfa, 0x25, 0x4d, 0x77, 0xa3, 0xd1, 0x06, 0x38, 0x6c, 0xa2,
    0xda, 0x19, 0x55, 0x93, 0xd3, 0x1a, 0x7f, 0x80,
    // A header cut off by the end of the stream
    0xb5, 0x62, 0x01, 0x08, 0x02,
};
// clang-format on

// The number of bytes parsed between two checks for a received message.
#define POLL_PERIOD 6

static uint16_t fold(uint16_t checksum, uint16_t value) { return (uint16_t)(checksum * 31 + value); }

// Returns the checksum extended with the received message's class, identifier, length and payload. Clears
// gps_msg_received, which lets the parser accept the next message.
static uint16_t fold_msg(uint16_t checksum) {
  checksum = fold(checksum, ubx_class);
  checksum = fold(checksum, ubx_id);
  checksum = fold(checksum, ubx_len);
  for (uint16_t i = 0; i < ubx_len; ++i) checksum = fold(checksum, ubx_msg_buf[i]);
  gps_msg_received = FALSE;
  return checksum;
}

int main(void) {
  uint16_t checksum = 0;
  gps_init();
  for (uint16_t i = 0; i < sizeof stream; ++i) {
    parse_ubx(stream[i]);
    checksum = fold(checksum, ubx_status);
    if (i % POLL_PERIOD == 0 && gps_msg_received) checksum = fold_msg(checksum);
  }
  if (gps_msg_received) checksum = fold_msg(checksum);
  checksum = fold(checksum, gps_nb_ovrn);
  checksum = fold(checksum, ck_a);
  checksum = fold(checksum, ck_b);
  checksum = fold(checksum, ubx_len);
  checksum = fold(checksum, ubx_msg_idx);
  return checksum & 0x7FFF;
}

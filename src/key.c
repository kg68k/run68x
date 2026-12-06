// run68x - Human68k CUI Emulator based on run68
// Copyright (C) 2026 TcbnErik
//
// Contributors recorded in the original CVS history:
//   masamic, yfujii
//
// This program is free software; you can redistribute it and /or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110 - 1301 USA.

#include <stdio.h>
#include <string.h>

#include "run68.h"

static char fnc_key1[20][32] = {"", "", "", "", "", "", "", "", "", "",
                                "", "", "", "", "", "", "", "", "", ""};
static char fnc_key2[12][6] = {"", "", "", "", "", "", "", "", "", "", "", ""};

static void put_fnckey1(int, char *);
static void put_fnckey2(int, char *);

/*
 　機能：ファンクションキーに割り当てた文字列を得る
 戻り値：なし
*/
void get_fnckey(int no, char *p) {
  if (no == 0) {
    size_t size1 = (size_t)20 * 32;  // FNO=1～20 (F01～F10、SHIFT+F01～F10)
    size_t size2 = (size_t)12 * 6;   // FNO=21～32 (Fnn以外のキー)
    memcpy(p, fnc_key1, size1);
    memcpy(p + size1, fnc_key2, size2);
  }
  if (no >= 1 && no <= 20) memcpy(p, fnc_key1[no - 1], 32);
  if (no >= 21 && no <= 32) memcpy(p, fnc_key2[no - 21], 6);
}

/*
 　機能：ファンクションキーに文字列を割り当てる
 戻り値：なし
*/
void put_fnckey(int no, char *p) {
  int i;

  if (no == 0) {
    for (i = 0; i < 20; i++, p += 32) put_fnckey1(i, p);
    for (i = 0; i < 12; i++, p += 6) put_fnckey2(i, p);
  }
  if (no >= 1 && no <= 20) put_fnckey1(no - 1, p);
  if (no >= 21 && no <= 32) put_fnckey2(no - 21, p);
}

/*
 　機能：個々のファンクションキーに文字列を割り当てる(その1)
 戻り値：なし
*/
void put_fnckey1(int no, char *p) {
  int kno;
  int i;

  if (*p == (char)0xFE) {
    memcpy(fnc_key1[no], p, 8);
    p += 8;
    strcpy(&(fnc_key1[no][8]), p);
  } else {
    strcpy(fnc_key1[no], p);
  }
  if (no < 10)
    kno = 0x3B + no;
  else
    kno = 0x54 + no - 10;
  if (*p == '\0') {
    printf("%c[0;%d;\"%c%c\"p", 0x1B, kno, 0, kno);
  } else {
    for (i = 0; p[i] != '\0'; i++) {
      if (p[i] == 0x1A) return;
    }
    printf("%c[0;%d;\"%s\"p", 0x1B, kno, p);
  }
}

/*
 　機能：個々のファンクションキーに文字列を割り当てる(その2)
 戻り値：なし
*/
void put_fnckey2(int no, char *p) {
  int kno;
  int i;

  strcpy(fnc_key2[no], p);
  switch (no) {
    case 0:       /* ROLL UP */
      kno = 0x51; /* PAGE DOWN */
      break;
    case 1:       /* ROLL DOWN */
      kno = 0x49; /* PAGE UP */
      break;
    case 2: /* INS */
      kno = 0x52;
      break;
    case 3: /* DEL */
      kno = 0x53;
      break;
    case 4: /* ↑ */
      kno = 0x48;
      break;
    case 5: /* ← */
      kno = 0x4B;
      break;
    case 6: /* → */
      kno = 0x4D;
      break;
    case 7: /* ↓ */
      kno = 0x50;
      break;
    case 8:       /* CLR */
      kno = 0x97; /* ALT+HOME */
      break;
    case 9:       /* HELP */
      kno = 0x86; /* F12 */
      break;
    case 10: /* HOME */
      kno = 0x47;
      break;
    default:      /* UNDO */
      kno = 0x4F; /* END */
      break;
  }
  if (*p == '\0') {
    printf("%c[0;%d;\"%c%c\"p", 0x1B, kno, 0, kno);
  } else {
    for (i = 0; p[i] != '\0'; i++) {
      if (p[i] == 0x1A) return;
    }
    printf("%c[0;%d;\"%s\"p", 0x1B, kno, p);
  }
}

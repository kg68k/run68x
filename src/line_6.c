// run68x - Human68k CUI Emulator based on run68
// Copyright (C) 2026 TcbnErik
//
// Contributors recorded in the original CVS history:
//   masamic, yfujii, masamichi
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

#include <stdbool.h>
#include <stdio.h>

#include "operate.h"
#include "run68.h"

/*
 　機能：6ライン命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
bool line6(char* pc_ptr) {
  int cond = (*pc_ptr & 0x0f);
  Byte disp8 = *(pc_ptr + 1);
  mpuregs.pc += 2;

  if (cond == 0x01) {  // bsr
    mpuregs.ra[7] -= 4;
    if (disp8 == 0) {
      Word disp16 = imi_get_word();
      mem_set(mpuregs.ra[7], mpuregs.pc, S_LONG);
      mpuregs.pc += extl(disp16) - 2;
    } else {
      mem_set(mpuregs.ra[7], mpuregs.pc, S_LONG);
      mpuregs.pc += extbl(disp8);
    }
    return false;
  }

  if (get_cond(cond)) {
    if (disp8 == 0) {
      Word disp16 = imi_get_word();
      mpuregs.pc += extl(disp16) - 2;
    } else {
      mpuregs.pc += extbl(disp8);
    }
  } else {
    // Bcc.W の分岐不成立ならワードディスプレースメントを飛ばす
    if (disp8 == 0) mpuregs.pc += 2;
  }

  return false;
}

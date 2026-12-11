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

#include "mem.h"
#include "run68.h"

/*
 　機能：7ライン命令(moveq)を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
bool line7(char* pc_ptr) {
  char code = *(pc_ptr++);
  mpuregs.pc += 2;
  if ((code & 0x01) != 0) return IllegalInstruction();

  int reg = (code >> 1) & 0x07;
  mpuregs.rd[reg] = extbl((Byte)*pc_ptr);

  /* フラグの変化 */
  general_conditions(mpuregs.rd[reg], S_LONG);

#ifdef TRACE
  printf("trace: moveq    src=%d PC=%06lX\n", data, mpuregs.pc);
#endif

  return false;
}

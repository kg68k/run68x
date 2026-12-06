// run68x - Human68k CUI Emulator based on run68
// Copyright (C) 2026 TcbnErik
//
// Contributors recorded in the original CVS history:
//   masamic, TRAP, yfujii, masamichi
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

#include "run68.h"

/*
 　機能：1/2/3ライン命令(move / movea)を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
bool line2(char *pc_ptr) {
  char src_mode;
  char dst_mode;
  char src_reg;
  char dst_reg;
  char code1, code2;
  Long src_data;
  int size;

  code1 = *(pc_ptr++);
  code2 = *pc_ptr;
  pc += 2;
  dst_reg = ((code1 & 0x0E) >> 1);
  dst_mode = (((code1 & 0x01) << 2) | ((code2 >> 6) & 0x03));
  src_mode = ((code2 & 0x38) >> 3);
  src_reg = (code2 & 0x07);

  /* アクセスサイズの決定 */
  switch ((code1 >> 4) & 0x03) {
    case 1:
      size = S_BYTE;
      break;
    case 3:
      size = S_WORD;
      break;
    case 2:
      size = S_LONG;
      break;
    default:
      return IllegalInstruction();
  }

  /* ソースのアドレッシングモードに応じた処理 */
  if (src_mode == EA_AD && size == S_BYTE)
    return IllegalInstruction();  // MOVE.B An,<ea>は不可
  if (get_data_at_ea(EA_All, src_mode, src_reg, size, &src_data)) return true;

  /* movea 実効時の処理 */
  if (dst_mode == EA_AD) {
    if (size == S_BYTE) return IllegalInstruction();  // MOVEA.B <ea>,Anは不可

    if (size == S_WORD) {
      if (src_data & 0x8000) {
        src_data |= 0xffff0000;
      } else {
        src_data &= 0x0000ffff;
      }
      size = S_LONG;
    }
  }

  /* ディスティネーションのアドレッシングモードに応じた処理 */
  if (set_data_at_ea(EA_VariableData | (1 << (EA_AI - 1)), dst_mode, dst_reg,
                     size, src_data)) {
    return true;
  }

  /* movea のときはフラグは変化しない */
  if (dst_mode != MD_AD) {
    /* フラグの変化 */
    general_conditions(src_data, size);
  }

  return false;
}


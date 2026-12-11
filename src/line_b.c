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
 　機能：cmp命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Cmp(char code1, char code2) {
  char size = ((code2 >> 6) & 0x03);
  char mode = ((code2 & 0x38) >> 3);
  char src_reg = (code2 & 0x07);
  char dst_reg = ((code1 & 0x0E) >> 1);

  /* ソースのアドレッシングモードに応じた処理 */
  if (mode == EA_AD && size == S_BYTE)
    return IllegalInstruction();  // CMP.B An,Dnは不可
  ULong src_data;
  if (get_data_at_ea(EA_All, mode, src_reg, size, &src_data)) return true;

  /* ディスティネーションのアドレッシングモードに応じた処理 */
  ULong dest_data;
  if (get_data_at_ea(EA_All, EA_DD, dst_reg, size, &dest_data)) {
    return true;
  }

#ifdef TEST_CCR
  short before = mpuregs.sr & 0x1f;
#endif

  ULong result = dest_data - src_data;

  /* フラグの変化 */
  cmp_conditions(src_data, dest_data, result, size);

#ifdef TEST_CCR
  check("cmp", src_data, dest_data, result, size, before);
#endif

  return false;
}

/*
 　機能：cmpa命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Cmpa(char code1, char code2) {
  int size = (code1 & 0x01) ? S_LONG : S_WORD;
  int mode = (code2 & 0x38) >> 3;
  int src_reg = (code2 & 0x07);
  int dst_reg = ((code1 & 0x0E) >> 1);

  /* ソースのアドレッシングモードに応じた処理 */
  ULong src_data;
  if (get_data_at_ea(EA_All, mode, src_reg, size, &src_data)) return true;
  if (size == S_WORD) src_data = extl(src_data);

  /* フラグの変化 */
  ULong old = mpuregs.ra[dst_reg];
  ULong ans = old - (ULong)src_data;
  cmp_conditions(src_data, old, ans, S_LONG);

  return false;
}

/*
 　機能：cmpm命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Cmpm(char code1, char code2) {
  char size = ((code2 >> 6) & 0x03);
  char src_reg = (code2 & 0x07);
  char dst_reg = ((code1 & 0x0E) >> 1);

  /* ソースのアドレッシングモードに応じた処理 */
  ULong src_data;
  if (get_data_at_ea(EA_All, EA_AIPI, src_reg, size, &src_data)) {
    return true;
  }

  /* ディスティネーションのアドレッシングモードに応じた処理 */
  ULong dest_data;
  if (get_data_at_ea(EA_All, EA_AIPI, dst_reg, size, &dest_data)) {
    return true;
  }

  ULong result = dest_data - src_data;

  /* フラグの変化 */
  cmp_conditions(src_data, dest_data, result, size);

  return false;
}

/*
 　機能：eor命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Eor(char code1, char code2) {
  int work_mode;
#ifdef TRACE
  ULong save_pc = mpuregs.pc;
#endif

  char size = ((code2 >> 6) & 0x03);
  char mode = ((code2 & 0x38) >> 3);
  char src_reg = ((code1 & 0x0E) >> 1);
  char dst_reg = (code2 & 0x07);

  /* ソースのアドレッシングモードに応じた処理 */
  ULong src_data;
  if (get_data_at_ea(EA_All, EA_DD, src_reg, size, &src_data)) {
    return true;
  }

  /* アドレッシングモードがポストインクリメント間接の場合は間接でデータの取得 */
  if (mode == EA_AIPI) {
    work_mode = EA_AI;
  } else {
    work_mode = mode;
  }

  ULong data;
  if (get_data_at_ea_noinc(EA_VariableData, work_mode, dst_reg, size, &data)) {
    return true;
  }

  /* EOR演算 */
  data ^= src_data;

  /* アドレッシングモードがプレデクリメント間接の場合は間接でデータの設定 */
  if (mode == EA_AIPD) {
    work_mode = EA_AI;
  } else {
    work_mode = mode;
  }

  if (set_data_at_ea(EA_VariableData, work_mode, dst_reg, size, data)) {
    return true;
  }

  /* フラグの変化 */
  general_conditions(data, size);

#ifdef TRACE
  printf("trace: eor.%c    src=%d PC=%06lX\n", size_char[size],
         mpuregs.rd[src_reg], save_pc);
#endif

  return false;
}

/*
 　機能：Bライン命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
bool lineb(char* pc_ptr) {
  char code1, code2;

  code1 = *(pc_ptr++);
  code2 = *pc_ptr;
  mpuregs.pc += 2;

  if ((code1 & 0x01) == 0x00) {
    if ((code2 & 0xC0) == 0xC0) return (Cmpa(code1, code2));
    return (Cmp(code1, code2));
  }

  if ((code2 & 0xC0) == 0xC0) return (Cmpa(code1, code2));

  if ((code2 & 0x38) == 0x08) return (Cmpm(code1, code2));

  return (Eor(code1, code2));
}

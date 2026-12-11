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
 　機能：and Dn,<ea>命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool And1(char code1, char code2) {
  int work_mode;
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
  if (get_data_at_ea_noinc(EA_VariableMemory, work_mode, dst_reg, size,
                           &data)) {
    return true;
  }

  /* AND演算 */
  data &= src_data;

  /* アドレッシングモードがプレデクリメント間接の場合は間接でデータの設定 */
  if (mode == EA_AIPD) {
    work_mode = EA_AI;
  } else {
    work_mode = mode;
  }

  if (set_data_at_ea(EA_VariableMemory, work_mode, dst_reg, size, data)) {
    return true;
  }

  /* フラグの変化 */
  general_conditions(data, size);

  return false;
}

/*
 　機能：and <ea>,Dn命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool And2(char code1, char code2) {
  char mode = ((code2 & 0x38) >> 3);
  char src_reg = (code2 & 0x07);
  char dst_reg = ((code1 & 0x0E) >> 1);
  char size = ((code2 >> 6) & 0x03);

  /* ソースのアドレッシングモードに応じた処理 */
  ULong src_data;
  if (get_data_at_ea(EA_Data, mode, src_reg, size, &src_data)) {
    return true;
  }

  /* デスティネーションのアドレッシングモードに応じた処理 */
  ULong data;
  if (get_data_at_ea(EA_All, EA_DD, dst_reg, size, &data)) {
    return true;
  }

  /* AND演算 */
  data &= src_data;

  if (set_data_at_ea(EA_All, EA_DD, dst_reg, size, data)) {
    return true;
  }

  /* フラグの変化 */
  general_conditions(data, size);

  return false;
}

/*
 　機能：exg命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Exg(char code1, char code2) {
  char mode = ((code2 & 0xF8) >> 3);
  int src_reg = ((code1 & 0x0E) >> 1);
  int dst_reg = (code2 & 0x07);
  ULong tmp;

  switch (mode) {
    case 0x08:
      tmp = mpuregs.rd[src_reg];
      mpuregs.rd[src_reg] = mpuregs.rd[dst_reg];
      mpuregs.rd[dst_reg] = tmp;
      break;
    case 0x09:
      tmp = mpuregs.ra[src_reg];
      mpuregs.ra[src_reg] = mpuregs.ra[dst_reg];
      mpuregs.ra[dst_reg] = tmp;
      break;
    case 0x11:
      tmp = mpuregs.rd[src_reg];
      mpuregs.rd[src_reg] = mpuregs.ra[dst_reg];
      mpuregs.ra[dst_reg] = tmp;
      break;
    default:
      return IllegalInstruction();
  }

#ifdef TRACE
  printf("trace: exg      PC=%06lX\n", mpuregs.pc);
#endif

  return false;
}

/*
 　機能：mulu命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Mulu(char code1, char code2) {
#ifdef TRACE
  ULong save_pc = mpuregs.pc;
#endif

  char mode = ((code2 & 0x38) >> 3);
  char src_reg = (code2 & 0x07);
  int dst_reg = ((code1 & 0x0E) >> 1);
  UWord dst_data = (mpuregs.rd[dst_reg] & 0xFFFF);

  /* ソースのアドレッシングモードに応じた処理 */
  ULong src_data_ul;
  if (get_data_at_ea(EA_Data, mode, src_reg, S_WORD, &src_data_ul)) {
    return true;
  }
  UWord src_data = (UWord)src_data_ul;

  ULong ans = (ULong)src_data * (ULong)dst_data;
  mpuregs.rd[dst_reg] = ans;
#ifdef TRACE
  printf("trace: mulu     src=%u PC=%06lX\n", src_data, save_pc);
#endif

  /* フラグの変化 */
  general_conditions(ans, S_LONG);

  return false;
}

/*
 　機能：muls命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Muls(char code1, char code2) {
#ifdef TRACE
  ULong save_pc = mpuregs.pc;
#endif

  char mode = ((code2 & 0x38) >> 3);
  char src_reg = (code2 & 0x07);
  int dst_reg = ((code1 & 0x0E) >> 1);

  Word dst_data = (mpuregs.rd[dst_reg] & 0xFFFF);

  /* ソースのアドレッシングモードに応じた処理 */
  ULong src_data_ul;
  if (get_data_at_ea(EA_Data, mode, src_reg, S_WORD, &src_data_ul)) {
    return true;
  }
  Word src_data = (Word)src_data_ul;

  Long ans = (Long)src_data * (Long)dst_data;
  mpuregs.rd[dst_reg] = ans;

#ifdef TRACE
  printf("trace: muls     src=%d PC=%06lX\n", src_data, save_pc);
#endif

  /* フラグの変化 */
  general_conditions(ans, S_LONG);

  return false;
}

// BCD加算
// Makoto Kamada氏のXEiJ (https://stdkmd.net/xeij/)
//   MC68000.javaを参考にしています。
static Long AddBcd(Long x, Long y) {
  Long ccrX = CCR_X_REF() ? 1 : 0;
  Long t = (x & 0xff) + (y & 0xff) + ccrX;
  Long result = t;

  if (10 <= ((x & 0x0f) + (y & 0x0f) + ccrX)) result = result + 0x10 - 10;
  if ((10 << 4) <= result) {
    result = result + 0x100 - (10 << 4);
    CCR_X_C_ON();
  } else
    CCR_X_C_OFF();

  result &= 0xff;
  if (result != 0) CCR_Z_OFF();

  if (result & 0x80)
    CCR_N_ON();
  else
    CCR_N_OFF();

  Long a = result - t;
  if (((t ^ result) & (a ^ result)) & 0x80)
    CCR_V_ON();
  else
    CCR_V_OFF();

  return result;
}

static bool Abcd(UByte code1, UByte code2) {
  int srcReg = code2 & 7;
  int dstReg = (code1 >> 1) & 7;
  int memToMem = code2 & 0x08;

  ULong srcVal = 0;
  ULong dstVal = 0;

  const int readMode = memToMem ? EA_AIPD : EA_DD;
  if (get_data_at_ea(EA_All, readMode, srcReg, S_BYTE, &srcVal)) return true;
  if (get_data_at_ea(EA_All, readMode, dstReg, S_BYTE, &dstVal)) return true;

  Long result = AddBcd(dstVal, srcVal);

  const int writeMode = memToMem ? EA_AI : EA_DD;
  if (set_data_at_ea(EA_All, writeMode, dstReg, S_BYTE, result)) return true;

  return false;
}

/*
 　機能：Cライン命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
bool linec(char* pc_ptr) {
  char code1 = *(pc_ptr++);
  char code2 = *pc_ptr;
  mpuregs.pc += 2;

  if ((code1 & 0x01) == 0) {
    if ((code2 & 0xC0) == 0xC0) return Mulu(code1, code2);
    return And2(code1, code2);
  }
  if ((code2 & 0xC0) == 0xC0) return Muls(code1, code2);
  if ((code2 & 0xF0) == 0x00) return Abcd(code1, code2);
  if ((code2 & 0x30) == 0x00) return Exg(code1, code2);
  return (And1(code1, code2));
}

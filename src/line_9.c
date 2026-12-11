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

#include "operate.h"
#include "run68.h"

static bool Suba(char code1, char code2) {
  char mode;
  char src_reg;
  char size;
#ifdef TRACE
  ULong save_pc = mpuregs.pc;
#endif

  int dst_reg = ((code1 & 0x0E) >> 1);
  if ((code1 & 0x01) == 0x01)
    size = S_LONG;
  else
    size = S_WORD;
  mode = ((code2 & 0x38) >> 3);
  src_reg = (code2 & 0x07);

  /* ソースのアドレッシングモードに応じた処理 */
  if (size == S_BYTE) return IllegalInstruction();  // SUBA.B <ea>,Anは不可

  ULong src_data;
  if (get_data_at_ea(EA_All, mode, src_reg, size, &src_data)) return true;
  if (size == S_WORD) src_data = extl(src_data);

  // sub演算
  mpuregs.ra[dst_reg] -= src_data;

#ifdef TRACE
  printf("trace: suba.%c   src=%d PC=%06lX\n", size_char[size], src_data,
         save_pc);
#endif

  return false;
}

static bool SubxMem(char code1, char code2) {
  int src_reg = (code2 & 0x07);
  int dst_reg = ((code1 & 0x0E) >> 1);
  char size = ((code2 >> 6) & 0x03);

  ULong src_data, dst_data;
  if (get_data_at_ea(EA_All, EA_AIPD, src_reg, size, &src_data) ||
      get_data_at_ea(EA_All, EA_AIPD, dst_reg, size, &dst_data)) {
    return true;
  }

  bool save_z = CCR_Z_REF() != 0 ? true : false;
  ULong result = dst_data - src_data - (CCR_X_REF() ? 1 : 0);
  if (set_data_at_ea(EA_All, EA_AI, dst_reg, size, result)) {
    return true;
  }
  sub_conditions(src_data, dst_data, result, size, save_z);

  return false;
}

/*
 　機能：subx命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Subx(char code1, char code2) {
  int src_reg = (code2 & 0x07);
  int dst_reg = ((code1 & 0x0E) >> 1);
  char size = ((code2 >> 6) & 0x03);

  Long src_data = mpuregs.rd[src_reg];
  Long dst_data = mpuregs.rd[dst_reg];

  bool save_z = CCR_Z_REF() != 0 ? true : false;
  Long result = dst_data - src_data - (CCR_X_REF() ? 1 : 0);
  SetDreg(dst_reg, result, size);
  sub_conditions(src_data, dst_data, result, size, save_z);

  return false;
}

/*
 　機能：sub Dn,<ea>命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Sub1(char code1, char code2) {
  int work_mode;
  char mode = ((code2 & 0x38) >> 3);
  char src_reg = ((code1 & 0x0E) >> 1);
  char dst_reg = (code2 & 0x07);
  char size = ((code2 >> 6) & 0x03);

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

  ULong dest_data;
  if (get_data_at_ea_noinc(EA_VariableMemory, work_mode, dst_reg, size,
                           &dest_data)) {
    return true;
  }

#ifdef TEST_CCR
  short before = mpuregs.sr & 0x1f;
#endif

  /* Sub演算 */
  ULong result = dest_data - src_data;

  /* アドレッシングモードがプレデクリメント間接の場合は間接でデータの設定 */
  if (mode == EA_AIPD) {
    work_mode = EA_AI;
  } else {
    work_mode = mode;
  }

  if (set_data_at_ea(EA_VariableMemory, work_mode, dst_reg, size, result)) {
    return true;
  }

  /* フラグの変化 */
  sub_conditions(src_data, dest_data, result, size, true);

#ifdef TEST_CCR
  check("sub", src_data, dest_data, result, size, before);
#endif

  return false;
}

/*
 　機能：sub <ea>,Dn命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Sub2(char code1, char code2) {
  char size;
  char mode;
  char src_reg;

  mode = ((code2 & 0x38) >> 3);
  src_reg = (code2 & 0x07);
  int dst_reg = ((code1 & 0x0E) >> 1);
  size = ((code2 >> 6) & 0x03);

  if (mode == EA_AD && size == S_BYTE)
    return IllegalInstruction();  // SUB.B An,Dnは不可
  ULong src_data;
  if (get_data_at_ea(EA_All, mode, src_reg, size, &src_data)) return true;

  // レジスタへの格納である為、Longで値を得ておかないと、
  // 格納時に上位ワードを破壊してしまう
  ULong dest_data;
  if (get_data_at_ea(EA_All, EA_DD, dst_reg, S_LONG, &dest_data)) {
    return true;
  }

#ifdef TEST_CCR
  short before = mpuregs.sr & 0x1f;
#endif

  ULong result = dest_data - src_data;
  SetDreg(dst_reg, result, size);

  /* フラグの変化 */
  sub_conditions(src_data, dest_data, mpuregs.rd[dst_reg], size, true);

#ifdef TEST_CCR
  check("sub2", src_data, dest_data, mpuregs.rd[dst_reg], size, before);
#endif

  return false;
}

/*
 　機能：9ライン命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
bool line9(char* pc_ptr) {
  char code1 = *(pc_ptr++);
  char code2 = *pc_ptr;
  mpuregs.pc += 2;

  if ((code2 & 0xC0) == 0xC0) return Suba(code1, code2);

  if ((code1 & 0x01) == 1) {
    if ((code2 & 0x30) == 0x00) {
      return (code2 & 0x08) ? SubxMem(code1, code2) : Subx(code1, code2);
    }
    return Sub1(code1, code2);
  }

  return Sub2(code1, code2);
}

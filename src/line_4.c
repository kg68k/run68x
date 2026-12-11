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
#include <string.h>

#include "iocscall.h"
#include "operate.h"
#include "run68.h"

#if defined(DEBUG_JSR)
static int sub_level = 0;
static int sub_num = 1;
#endif

/*
 　機能：lea命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Lea(char code1, char code2) {
  char mode;
  char src_reg;
  int dst_reg;

  ULong save_pc = mpuregs.pc;
  mode = ((code2 & 0x38) >> 3);
  src_reg = (code2 & 0x07);
  dst_reg = ((code1 & 0x0E) >> 1);

  /* ソースのアドレッシングモードに応じた処理 */
  if (get_ea(save_pc, EA_Control, mode, src_reg, &(mpuregs.ra[dst_reg]))) {
    return true;
  }

#ifdef TRACE
  printf("trace: lea      src=%d PC=%06lX\n", mpuregs.ra[dst_reg], save_pc);
#endif

  return false;
}

/*
 　機能：link命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Link(char code) {
  short len;

  int reg = (code & 0x07);
  len = (short)imi_get(S_WORD);

  mpuregs.ra[7] -= 4;
  mem_set(mpuregs.ra[7], mpuregs.ra[reg], S_LONG);
  mpuregs.ra[reg] = mpuregs.ra[7];
  mpuregs.ra[7] += len;

#ifdef TRACE
  printf("trace: link     len=%d PC=%06lX\n", len, mpuregs.pc - 2);
#endif

  return false;
}

/*
 　機能：unlk命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Unlk(char code) {
  int reg = (code & 0x07);

  mpuregs.ra[7] = mpuregs.ra[reg];
  mpuregs.ra[reg] = mem_get(mpuregs.ra[7], S_LONG);
  mpuregs.ra[7] += 4;

#ifdef TRACE
  printf("trace: unlk     PC=%06lX\n", mpuregs.pc);
#endif

  return false;
}

/*
 　機能：tas命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Tas(char code) {
  int work_mode;

  char mode = ((code & 0x38) >> 3);
  char reg = (code & 0x07);

  if (mode == EA_AD || (mode == 7 && reg > 1)) return IllegalInstruction();

  /* アドレッシングモードがポストインクリメント間接の場合は間接でデータの取得 */
  if (mode == EA_AIPI) {
    work_mode = EA_AI;
  } else {
    work_mode = mode;
  }

  ULong data;
  if (get_data_at_ea_noinc(EA_VariableData, work_mode, reg, S_BYTE, &data)) {
    return true;
  }

  /* フラグの変化 */
  general_conditions(data, S_BYTE);

  /* OR演算 */
  data |= 0x80;

  /* アドレッシングモードがプレデクリメント間接の場合は間接でデータの設定 */
  if (mode == EA_AIPD) {
    work_mode = EA_AI;
  } else {
    work_mode = mode;
  }

  if (set_data_at_ea(EA_VariableData, work_mode, reg, S_BYTE, data)) {
    return true;
  }

  return false;
}

/*
 　機能：tst命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Tst(char code) {
#ifdef TRACE
  ULong save_pc = mpuregs.pc;
#endif
  char size = ((code >> 6) & 0x03);
  char mode = ((code & 0x38) >> 3);
  char reg = (code & 0x07);

  ULong data;
  if (get_data_at_ea(EA_VariableData, mode, reg, size, &data)) {
    return true;
  }

  /* フラグの変化 */
  general_conditions(data, size);

#ifdef TRACE
  printf("trace: tst.%c    dst=%d PC=%06lX\n", size_char[size], data, save_pc);
#endif

  return false;
}

/*
 　機能：pea命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Pea(char code) {
  ULong save_pc = mpuregs.pc;
  char mode = ((code & 0x38) >> 3);
  char reg = (code & 0x07);

  ULong data;
  if (get_ea(save_pc, EA_Control, mode, reg, &data)) {
    return true;
  }

  mpuregs.ra[7] -= 4;
  mem_set(mpuregs.ra[7], data, S_LONG);

#ifdef TRACE
  printf("trace: pea      src=%d PC=%06lX\n", data, save_pc);
#endif

  return false;
}

/*
 　機能：movem from reg命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Movem_f(char code) {
  char mode;
  int reg;
  char size;
  char size2;
  short rlist;
  short mask = 1;
  int i;
  int work_mode;

  ULong save_pc = mpuregs.pc;
  if ((code & 0x40) != 0) {
    size = S_LONG;
    size2 = 4;
  } else {
    size = S_WORD;
    size2 = 2;
  }
  mode = (code & 0x38) >> 3;
  reg = (code & 0x07);
  rlist = (short)imi_get(S_WORD);

  // アドレッシングモードが MD_AIPD の場合は、
  // MD_AIとして実効アドレスを取得する。
  if (mode == MD_AIPD) {
    work_mode = MD_AI;
  } else {
    work_mode = mode;
  }

  /* アドレッシングモードに応じた処理 */
  ULong mem_adr;
  if (get_ea(save_pc, EA_PreDecriment, work_mode, reg, &mem_adr)) {
    return true;
  }

  if (mode == MD_AIPD) {
    // アドレスレジスタの退避
    for (i = 7; i >= 0; i--, mask <<= 1) {
      if ((rlist & mask) != 0) {
        mpuregs.ra[reg] -= size2;
        mem_adr -= size2;
        mem_set(mem_adr, mpuregs.ra[i], size);
      }
    }

    // データレジスタの退避
    for (i = 7; i >= 0; i--, mask <<= 1) {
      if ((rlist & mask) != 0) {
        mpuregs.ra[reg] -= size2;
        mem_adr -= size2;
        mem_set(mem_adr, mpuregs.rd[i], size);
      }
    }

  } else {
    // データレジスタの退避
    for (i = 0; i <= 7; i++, mask <<= 1) {
      if ((rlist & mask) != 0) {
        mem_set(mem_adr, mpuregs.rd[i], size);
        mem_adr += size2;
      }
    }

    // アドレスレジスタの退避
    for (i = 0; i <= 7; i++, mask <<= 1) {
      if ((rlist & mask) != 0) {
        mem_set(mem_adr, mpuregs.ra[i], size);
        mem_adr += size2;
      }
    }
  }

#ifdef TRACE
  printf("trace: movemf.%c PC=%06lX\n", size_char[size], save_pc);
#endif

  return false;
}

/*
 　機能：movem to reg命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Movem_t(char code) {
  bool isWord = false;
  int size2 = 4;

  if ((code & 0x40) == 0) {
    isWord = true;
    size2 = 2;
  }
  char mode = (code & 0x38) >> 3;
  int reg = (code & 0x07);
  short rlist = (short)imi_get(S_WORD);

  // アドレッシングモードが MD_AIPI の場合は、
  // MD_AIとして実効アドレスを取得する。
  int work_mode = (mode == MD_AIPI) ? MD_AI : mode;

  /* アドレッシングモードに応じた処理 */
  ULong mem_adr;
  if (get_ea(mpuregs.pc, EA_PostIncrement, work_mode, reg, &mem_adr)) {
    return true;
  }

  // データレジスタの復帰
  short mask = 1;
  int i;
  for (i = 0; i <= 7; i++, mask <<= 1) {
    if ((rlist & mask) != 0) {
      mpuregs.rd[i] = isWord ? extl(mem_get(mem_adr, S_WORD))
                             : (ULong)mem_get(mem_adr, S_LONG);
      mem_adr += size2;
    }
  }

  // アドレスレジスタの復帰
  for (i = 0; i <= 7; i++, mask <<= 1) {
    if ((rlist & mask) != 0) {
      mpuregs.ra[i] = isWord ? extl(mem_get(mem_adr, S_WORD))
                             : (ULong)mem_get(mem_adr, S_LONG);
      mem_adr += size2;
    }
  }

  // 余計に1ワード読み込む挙動の再現
  mem_get(mem_adr, S_WORD);

  if (mode == MD_AIPI) mpuregs.ra[reg] = mem_adr;

  return false;
}

/*
 　機能：move from SR命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Move_f_sr(char code) {
  char mode;
  char reg;
#ifdef TRACE
  ULong save_pc = mpuregs.pc;
#endif

  mode = ((code & 0x38) >> 3);
  reg = (code & 0x07);

  /* ディスティネーションのアドレッシングモードに応じた処理 */
  // ※アクセス権限がEA_ALLになっているが、これは後でチェックの必要がある
  if (set_data_at_ea(EA_All, mode, reg, S_WORD, mpuregs.sr)) {
    return true;
  }

#ifdef TRACE
  printf("trace: move_f_sr PC=%06lX\n", save_pc);
#endif

  return false;
}

/*
 　機能：move to SR命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Move_t_sr(char code) {
#ifdef TRACE
  ULong save_pc = mpuregs.pc;
#endif
  int mode = ((code & 0x38) >> 3);
  int reg = (code & 0x07);

  if (SR_S_REF() == 0) {
    err68a("特権命令を実行しました", __FILE__, __LINE__);
  }

  /* ソースのアドレッシングモードに応じた処理 */
  // ※アクセス権限がEA_ALLになっているが、これは後でチェックの必要がある
  ULong data;
  if (get_data_at_ea(EA_All, mode, reg, S_WORD, &data)) {
    return true;
  }
  mpuregs.sr = data & (SR_MASK | CCR_MASK);

#ifdef TRACE
  printf("trace: move_t_sr PC=%06lX\n", save_pc);
#endif

  return false;
}

/*
 　機能：move from USP命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Move_f_usp(char code) {
  int reg;

  if (SR_S_REF() == 0) {
    err68a("特権命令を実行しました", __FILE__, __LINE__);
  }

  reg = (code & 0x07);

#ifdef TRACE
  printf("trace: move_f_usp PC=%06lX\n", pc);
#endif

  if (mpuregs.usp == 0) {
    err68("MOVE FROM USP命令を実行しました");
  }

  mpuregs.ra[reg] = mpuregs.usp;

  return false;
}

/*
 　機能：move to USP命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Move_t_usp(char code) {
  if (SR_S_REF() == 0) {
    err68a("特権命令を実行しました", __FILE__, __LINE__);
  }

  err68("MOVE TO USP命令を実行しました");
}

/*
 　機能：move to CCR命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Move_t_ccr(char code) {
#ifdef TRACE
  ULong save_pc = pc;
#endif
  int mode = ((code & 0x38) >> 3);
  int reg = (code & 0x07);

  /* ソースのアドレッシングモードに応じた処理 */
  // ※アクセス権限がEA_ALLになっているが、これは後でチェックの必要がある
  ULong data;
  if (get_data_at_ea(EA_All, mode, reg, S_WORD, &data)) {
    return true;
  }
  mpuregs.sr = (mpuregs.sr & ~CCR_MASK) | (data & CCR_MASK);

#ifdef TRACE
  printf("trace: move_t_ccr PC=%06lX\n", save_pc);
#endif

  return false;
}

/*
 　機能：swap命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Swap(char code) {
  Long data;
  Long data2;

  int reg = (code & 0x07);
  data = ((mpuregs.rd[reg] >> 16) & 0xFFFF);
  data2 = ((mpuregs.rd[reg] & 0xFFFF) << 16);
  data |= data2;
  mpuregs.rd[reg] = data;

#ifdef TRACE
  printf("trace: swap     PC=%06lX\n", mpuregs.pc);
#endif

  /* フラグの変化 */
  general_conditions(data, S_LONG);

  return false;
}

/*
 　機能：clr命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Clr(char code) {
  char size;
  char mode;
  char reg;
  int work_mode;
#ifdef TRACE
  ULong save_pc = mpuregs.pc;
#endif

  size = ((code >> 6) & 0x03);
  mode = ((code & 0x38) >> 3);
  reg = (code & 0x07);

  /* ここでわざわざ使いもしない値をリードしているのは */
  /* 68000の仕様がそうなっているため。 */

  /* アドレッシングモードがポストインクリメント間接の場合は間接でデータの取得 */
  if (mode == EA_AIPI) {
    work_mode = EA_AI;
  } else {
    work_mode = mode;
  }

  ULong data;
  if (get_data_at_ea_noinc(EA_VariableData, work_mode, reg, size, &data)) {
    return true;
  }

  /* CLEAR */
  data = 0;

  /* アドレッシングモードがプレデクリメント間接の場合は間接でデータの設定 */
  if (mode == EA_AIPD) {
    work_mode = EA_AI;
  } else {
    work_mode = mode;
  }

  if (set_data_at_ea(EA_VariableData, work_mode, reg, size, data)) {
    return true;
  }

  /* フラグの変化 */
  general_conditions(data, size);

#ifdef TRACE
  printf("trace: clr.%c    PC=%06lX\n", size_char[size], save_pc);
#endif

  return false;
}

/*
 　機能：ext命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Ext(char code) {
  int reg = (code & 0x07);
  char size = (code & 0x40) ? S_LONG : S_WORD;

  if (size == S_WORD) {
    SetDreg(reg, extw((Byte)mpuregs.rd[reg]), size);
  } else {
    SetDreg(reg, extl((Word)mpuregs.rd[reg]), size);
  }

  /* フラグの変化 */
  general_conditions(mpuregs.rd[reg], size);

  return false;
}

/*
 　機能：neg命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Neg(char code) {
  char size;
  char mode;
  char reg;
  int work_mode;
#ifdef TRACE
  ULong save_pc = mpuregs.pc;
#endif

  size = ((code >> 6) & 0x03);
  mode = ((code & 0x38) >> 3);
  reg = (code & 0x07);

  /* アドレッシングモードがポストインクリメント間接の場合は間接でデータの取得 */
  if (mode == EA_AIPI) {
    work_mode = EA_AI;
  } else {
    work_mode = mode;
  }

  ULong data;
  if (get_data_at_ea_noinc(EA_VariableData, work_mode, reg, size, &data)) {
    return true;
  }

  /* NEG演算 */
  Long dest_data = -(Long)data;

  /* アドレッシングモードがプレデクリメント間接の場合は間接でデータの設定 */
  if (mode == EA_AIPD) {
    work_mode = EA_AI;
  } else {
    work_mode = mode;
  }

  if (set_data_at_ea(EA_VariableData, work_mode, reg, size, dest_data)) {
    return true;
  }

  /* フラグの変化 */
  neg_conditions(data, dest_data, size, true);

#ifdef TRACE
  printf("trace: neg.%c    PC=%06lX\n", size_char[size], save_pc);
#endif

  return false;
}

/*
 　機能：negx命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Negx(char code) {
  char size;
  char mode;
  char reg;
  short save_x;
  int work_mode;
#ifdef TRACE
  ULong save_pc = mpuregs.pc;
#endif

  size = ((code >> 6) & 0x03);
  mode = ((code & 0x38) >> 3);
  reg = (code & 0x07);

  /* アドレッシングモードがポストインクリメント間接の場合は間接でデータの取得 */
  if (mode == EA_AIPI) {
    work_mode = EA_AI;
  } else {
    work_mode = mode;
  }

  ULong data;
  if (get_data_at_ea_noinc(EA_VariableData, work_mode, reg, size, &data)) {
    return true;
  }

  save_x = CCR_X_REF() != 0 ? 1 : 0;
  bool save_z = CCR_Z_REF() != 0 ? true : false;

  /* NEG演算 */
  Long dest_data = -(Long)(data + save_x);

  /* アドレッシングモードがプレデクリメント間接の場合は間接でデータの設定 */
  if (mode == EA_AIPD) {
    work_mode = EA_AI;
  } else {
    work_mode = mode;
  }

  if (set_data_at_ea(EA_VariableData, work_mode, reg, size, dest_data)) {
    return true;
  }

  /* フラグの変化 */
  neg_conditions(data, dest_data, size, save_z);

#ifdef TRACE
  printf("trace: negx.%c   PC=%06lX\n", size_char[size], save_pc);
#endif

  return false;
}

/*
 　機能：not命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Not(char code) {
  char size;
  char mode;
  char reg;
  int work_mode;
#ifdef TRACE
  ULong save_pc = mpuregs.pc;
#endif

  size = ((code >> 6) & 0x03);
  mode = ((code & 0x38) >> 3);
  reg = (code & 0x07);

  /* アドレッシングモードがポストインクリメント間接の場合は間接でデータの取得 */
  if (mode == EA_AIPI) {
    work_mode = EA_AI;
  } else {
    work_mode = mode;
  }

  ULong data;
  if (get_data_at_ea_noinc(EA_VariableData, work_mode, reg, size, &data)) {
    return true;
  }

  /* NOT演算 */
  data = data ^ 0xffffffff;

  /* アドレッシングモードがプレデクリメント間接の場合は間接でデータの設定 */
  if (mode == EA_AIPD) {
    work_mode = EA_AI;
  } else {
    work_mode = mode;
  }

  if (set_data_at_ea(EA_VariableData, work_mode, reg, size, data)) {
    return true;
  }

  /* フラグの変化 */
  general_conditions(data, size);

#ifdef TRACE
  printf("trace: not.%c    PC=%06lX\n", size_char[size], save_pc);
#endif

  return false;
}

/*
 　機能：jmp命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Jmp(char code1, char code2) {
  char mode;
  char reg;
  ULong save_pc = mpuregs.pc;

  mode = ((code2 & 0x38) >> 3);
  reg = (code2 & 0x07);

#ifdef TRACE
  /* ニーモニックのトレース出力 */
  printFmt("0x%08x: %s\n", mpuregs.pc, mnemonic);
#endif

  /* アドレッシングモードに応じた処理 */
  // ※アクセス権限がEA_ALLになっているが、これは後でチェックの必要がある
  if (get_ea(save_pc, EA_All, mode, reg, &mpuregs.pc)) {
    return true;
  }

  return false;
}

/*
 　機能：jsr命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Jsr(char code) {
  ULong save_pc = mpuregs.pc;
  char mode = ((code & 0x38) >> 3);
  char reg = (code & 0x07);

#ifdef TRACE
  printf("trace: jsr      PC=%06lX\n", pc);
#endif

  /* アドレッシングモードに応じた処理 */
  // ※アクセス権限がEA_ALLになっているが、これは後でチェックの必要がある
  ULong data;
  if (get_ea(save_pc, EA_All, mode, reg, &data)) {
    return true;
  }

  mpuregs.ra[7] -= 4;
  mem_set(mpuregs.ra[7], mpuregs.pc, S_LONG);
  mpuregs.pc = data;

#if defined(DEBUG_JSR)
  printf("%8d: %8d: $%06x JSR    TO $%06x, TOS = $%06x\n", sub_num++,
         sub_level++, save_pc - 2, mpuregs.pc, mem_get(mpuregs.ra[7], S_LONG));
#endif

  return false;
}

/*
 　機能：trap命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool Trap(char code) {
  static const char* const messages[15] = {
      "trap #0命令を実行しました",  "trap #1命令を実行しました",
      "trap #2命令を実行しました",  "trap #3命令を実行しました",
      "trap #4命令を実行しました",  "trap #5命令を実行しました",
      "trap #6命令を実行しました",  "trap #7命令を実行しました",
      "trap #8命令を実行しました",  "trap #9命令を実行しました",
      "trap #10命令を実行しました", "trap #11命令を実行しました",
      "trap #12命令を実行しました", "trap #13命令を実行しました",
      "trap #14命令を実行しました",
      // "trap #15命令を実行しました",
  };

  unsigned int no = code & 0x0f;
  if (no == 15) {
    return iocs_call();
  }

  if (no <= 8) {
    unsigned int vecno = VECNO_TRAP0 + no;
    ULong adr = ReadULongSuper(vecno * 4);
    if (adr != DefaultExceptionHandler[vecno]) {
      SR_S_ON();
      mpuregs.ra[7] -= 4;
      mem_set(mpuregs.ra[7], mpuregs.pc, S_LONG);
      mpuregs.ra[7] -= 2;
      mem_set(mpuregs.ra[7], mpuregs.sr, S_WORD);
      mpuregs.pc = adr;
      return false;
    }
  }

  err68(messages[no]);
}

/*
 　機能：rte命令を実行する
 戻り値： true = 実行終了
 戻り値：false = 実行継続
*/
static bool Rte() {
#ifdef TRACE
  printf("trace: rte      PC=%06lX\n", mpuregs.pc);
#endif

  if (SR_S_REF() == 0) {
    err68a("特権命令を実行しました", __FILE__, __LINE__);
  }
  mpuregs.sr = mem_get(mpuregs.ra[7], S_WORD) & (SR_MASK | CCR_MASK);
  mpuregs.ra[7] += 2;
  mpuregs.pc = mem_get(mpuregs.ra[7], S_LONG);
  mpuregs.ra[7] += 4;

  return false;
}

/*
 　機能：rts命令を実行する
 戻り値：false = 実行継続
*/
static bool Rts() {
#if defined(DEBUG_JSR)
  ULong save_pc = pc - 2;
#endif

#ifdef TRACE
  printf("trace: rts      PC=%06lX\n", mpuregs.pc);
#endif

  mpuregs.pc = mem_get(mpuregs.ra[7], S_LONG);
  mpuregs.ra[7] += 4;

#if defined(DEBUG_JSR)
  printf("%8d: %8d: $%06x RETURN TO $%06x\n", sub_num++, --sub_level, save_pc,
         mpuregs.pc - 2);
#endif

  return false;
}

static bool Nbcd(char code2) {
  int mode = (code2 >> 3) & 7;
  int reg = code2 & 7;

  // NBCD.B Anは存在しない
  // (M68020以上ではここにLINK.Lが割り当てられている)
  if (mode == EA_AD) return IllegalInstruction();

  // NBCD.B (An)+は(An)としてメモリの値を読み込む
  // (書き込み時にインクリメントする)
  int readMode = (mode == EA_AIPI) ? EA_AI : mode;
  ULong val = 0;
  if (get_data_at_ea(EA_VariableData, readMode, reg, S_BYTE, &val)) return true;

  Long result = SubBcd(0, val);

  // NBCD.B -(An)は(An)としてメモリに値を書き込む(読み込み時にデクリメント済み)
  int writeMode = (mode == EA_AIPD) ? EA_AI : mode;
  if (set_data_at_ea(EA_VariableData, writeMode, reg, S_BYTE, result))
    return true;

  return false;
}

/*
 　機能：4ライン命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
bool line4(char* pc_ptr) {
  char code1, code2;
  code1 = *(pc_ptr++);
  code2 = *pc_ptr;
  mpuregs.pc += 2;

  /* lea */
  if ((code1 & 0x01) == 0x01 && (code2 & 0xC0) == 0xC0)
    return (Lea(code1, code2));

  switch (code1) {
    case 0x40:
      if ((code2 & 0xC0) != 0xC0)
        return (Negx(code2));
      else
        return (Move_f_sr(code2));
      break;
    case 0x42:
      if ((code2 & 0xC0) != 0xC0) return (Clr(code2));
      break;
    case 0x44:
      if ((code2 & 0xC0) != 0xC0)
        return (Neg(code2));
      else
        return (Move_t_ccr(code2));
      break;
    case 0x46:
      if ((code2 & 0xC0) == 0xC0)
        return (Move_t_sr(code2));
      else
        return (Not(code2));
      break;
    case 0x48: /* movem_f_reg / swap / pea / ext / nbcd */
      if ((code2 & 0xC0) == 0x40) {
        if ((code2 & 0xF8) == 0x40)
          return (Swap(code2));
        else
          return (Pea(code2));
      }
      if ((code2 & 0xC0) == 0) return Nbcd(code2);
      if ((code2 & 0x38) == 0) return Ext(code2);
      if ((code2 & 0x80) != 0) return Movem_f(code2);
      break;
    case 0x4A: /* tas / tst */
      if ((code2 & 0xC0) == 0xC0)
        return (Tas(code2));
      else
        return (Tst(code2));
    case 0x4C: /* movem_t_reg */
      if ((code2 & 0x80) != 0) return (Movem_t(code2));
      break;
    case 0x4E:
      if ((code2 & 0xF0) == 0x40) return (Trap(code2));
      if (code2 == 0x71) /* nop */
        return false;
      if (code2 == 0x73) return (Rte());
      if (code2 == 0x75) return (Rts());
      if (code2 == 0x76) {
        err68a("TRAPV命令を実行しました", __FILE__, __LINE__);
      }
      if ((code2 & 0xF8) == 0x50) return (Link(code2));
      if ((code2 & 0xF8) == 0x58) return (Unlk(code2));
      if ((code2 & 0xF8) == 0x60) return (Move_t_usp(code2));
      if ((code2 & 0xF8) == 0x68) return (Move_f_usp(code2));
      if ((code2 & 0xC0) == 0xC0) return (Jmp(code1, code2));
      if ((code2 & 0xC0) == 0x80) return (Jsr(code2));
      if (code2 == 0x77) break;  // rtr
      break;
  }

  return IllegalInstruction();
}

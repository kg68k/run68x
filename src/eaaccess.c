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

/* Get from / Set to Effective Address */

#include <stdbool.h>

#include "operate.h"
#include "run68.h"

/*
 　機能：アドレスレジスタをインクリメントする
 戻り値：なし
*/
static inline void inc_ra(int reg, int size) {
  if (reg == 7 && size == S_BYTE) size = S_WORD;

  // S_BYTE -> 1, S_WORD -> 2, S_LONG -> 4
  mpuregs.ra[reg] += (1 << size);
}

/*
 　機能：アドレスレジスタをデクリメントする
 戻り値：なし
*/
static inline void dec_ra(int reg, int size) {
  if (reg == 7 && size == S_BYTE) size = S_WORD;

  // S_BYTE -> 1, S_WORD -> 2, S_LONG -> 4
  mpuregs.ra[reg] -= (1 << size);
}

/*
 　機能：PCの指すメモリからインデックスレジスタ＋8ビットディスプレースメント
 　　　　の値を得る
 戻り値：その値
*/
static ULong idx_get(void) {
  UWord w = (UWord)mem_get(mpuregs.pc, S_WORD);

  // Brief Extension Word Format
  //   D/A | REG | REG | REG | W/L | SCALE | SCALE | 0
  //   M68000ではSCALEは無効、最下位ビットが1でもBrief Formatとして解釈される。
  UByte ext = (UByte)(w >> 8);
  Byte disp8 = (Byte)w;
  mpuregs.pc += 2;

  int idx_reg = ((ext >> 4) & 0x07);
  ULong idx = (ext & 0x80) ? mpuregs.ra[idx_reg] : mpuregs.rd[idx_reg];
  if ((ext & 0x08) == 0) idx = extl((Word)idx);  // Sign-Extended Word

  return idx + extbl(disp8);
}

/*
 * 【説明】
 *   実効アドレスを取得する。
 *
 * 【関数書式】
 *   retcode = get_ea(save_pc, AceptAdrMode, mode, reg, &data);
 *
 * 【引数】
 *   ULong save_pc;     <in>  PC相対時の基準となるPC値
 *   int  AceptAdrMode; <in>  アドレッシングモード MD_??
 *   int  mode;         <in>  アドレッシングモード MD_??
 *   int  reg;          <in>  レジスタ番号またはアドレッシングモード　MR_??
 *   ULong *data;       <out> 取得するデータを格納する場所へのポインタ
 *
 * 【返値】
 *   true:  エラー
 *   false: 正常
 *
 */
bool get_ea(ULong save_pc, int AceptAdrMode, int mode, int reg, ULong* data) {
  /* 操作しやすいようにモードを統合 */
  int gmode = (mode < 7) ? mode : (7 + reg); /* gmode = 0-11 */

  /* AceptAdrMode で許されたアドレッシングモードでなければエラー */
  if ((AceptAdrMode & (1 << gmode)) == 0) {
    err68a("アドレッシングモードが異常です。", __FILE__, __LINE__);
  }

  /* アドレッシングモードに応じた処理 */
  switch (gmode) {
    case EA_AI:
      *data = mpuregs.ra[reg];
      break;
    case EA_AID:
      *data = mpuregs.ra[reg] + extl(imi_get_word());
      break;
    case EA_AIX:
      *data = mpuregs.ra[reg] + idx_get();
      break;
    case EA_SRT:
      *data = extl(imi_get_word());
      break;
    case EA_LNG:
      *data = imi_get(S_LONG);
      break;
    case EA_PC:
      *data = save_pc + extl(imi_get_word());
      break;
    case EA_PCX:
      *data = save_pc + idx_get();
      break;
    default:
      err68a("アドレッシングモードが異常です。", __FILE__, __LINE__);
  }
  return false;
}

/*
 * 【説明】
 *   実効アドレスで示された値を取得する。
 *
 * 【関数書式】
 *   retcode = get_data_at_ea(AceptAdrMode, mode, reg, &data);
 *
 * 【引数】
 *   int AceptAdrMode; <in>  処理可能なアドレッシングモード群 EA_????*
 *   int mode;         <in>  アドレッシングモード MD_??
 *   int reg;          <in>  レジスタ番号またはアドレッシングモード　MR_??
 *   ULong *data;      <out> 取得するデータを格納する場所へのポインタ
 *
 * 【返値】
 *   true:  エラー
 *   false: 正常
 *
 */
bool get_data_at_ea(int AceptAdrMode, int mode, int reg, int size,
                    ULong* data) {
  ULong save_pc = mpuregs.pc;

  /* 操作しやすいようにモードを統合 */
  int gmode = mode < 7 ? mode : 7 + reg; /* gmode = 0-11 */

  /* AceptAdrMode で許されたアドレッシングモードでなければエラー */
  if ((AceptAdrMode & (1 << gmode)) == 0) {
    err68a("アドレッシングモードが異常です。", __FILE__, __LINE__);
  }

  /* アドレッシングモードに応じた処理 */
  switch (gmode) {
    case EA_DD:
      switch (size) {
        case S_BYTE:
          *data = (mpuregs.rd[reg] & 0xFF);
          break;
        case S_WORD:
          *data = (mpuregs.rd[reg] & 0xFFFF);
          break;
        case S_LONG:
          *data = mpuregs.rd[reg];
          break;
      }
      break;
    case EA_AD:
      switch (size) {
        case S_BYTE:
          *data = (mpuregs.ra[reg] & 0xFF);
          break;
        case S_WORD:
          *data = (mpuregs.ra[reg] & 0xFFFF);
          break;
        case S_LONG:
          *data = mpuregs.ra[reg];
          break;
      }
      break;
    case EA_AI:
      *data = mem_get(mpuregs.ra[reg], (char)size);
      break;
    case EA_AIPI:
      *data = mem_get(mpuregs.ra[reg], (char)size);
      inc_ra(reg, (char)size);
      break;
    case EA_AIPD:
      dec_ra(reg, (char)size);
      *data = mem_get(mpuregs.ra[reg], (char)size);
      break;
    case EA_AID:
      *data = mem_get(mpuregs.ra[reg] + extl(imi_get_word()), (char)size);
      break;
    case EA_AIX:
      *data = mem_get(mpuregs.ra[reg] + idx_get(), (char)size);
      break;
    case EA_SRT:
      *data = mem_get(extl(imi_get_word()), (char)size);
      break;
    case EA_LNG:
      *data = mem_get(imi_get(S_LONG), (char)size);
      break;
    case EA_PC:
      *data = mem_get(save_pc + extl(imi_get_word()), (char)size);
      break;
    case EA_PCX:
      *data = mem_get(save_pc + idx_get(), (char)size);
      break;
    case EA_IM:
      *data = imi_get((char)size);
      break;
    default:
      err68a("アドレッシングモードが異常です。", __FILE__, __LINE__);
  }

  return false;
}

/*
 * 【説明】
 *   与えられたデータを実効アドレスで示された場所に設定する。
 *
 * 【関数書式】
 *   retcode = set_data_at_ea(AceptAdrMode, mode, reg, data);
 *
 * 【引数】
 *   int AceptAdrMode; <in>  処理可能なアドレッシングモード群 EA_????*
 *   int mode;         <in>  アドレッシングモード MD_??
 *   int reg;          <in>  レジスタ番号またはアドレッシングモード　MR_??
 *   Long data;        <in>  設定するデータ
 *
 * 【返値】
 *   true:  エラー
 *   false: 正常
 *
 */
bool set_data_at_ea(int AceptAdrMode, int mode, int reg, int size, ULong data) {
  ULong save_pc = mpuregs.pc;

  /* 操作しやすいようにモードを統合 */
  int gmode = mode < 7 ? mode : 7 + reg; /* gmode = 0-11 */

  /* AceptAdrMode で許されたアドレッシングモードでなければエラー */

  if ((AceptAdrMode & (1 << gmode)) == 0) {
    err68a("アドレッシングモードが異常です。", __FILE__, __LINE__);
  }

  /* ディスティネーションのアドレッシングモードに応じた処理 */
  switch (gmode) {
    case EA_DD:
      SetDreg(reg, data, size);
      break;
    case EA_AD:
      switch (size) {
        case S_BYTE:
          mpuregs.ra[reg] = (mpuregs.ra[reg] & 0xFFFFFF00) | (data & 0xFF);
          break;
        case S_WORD:
          mpuregs.ra[reg] = (mpuregs.ra[reg] & 0xFFFF0000) | (data & 0xFFFF);
          break;
        case S_LONG:
          mpuregs.ra[reg] = data;
          break;
      }
      break;
    case EA_AI:
      mem_set(mpuregs.ra[reg], data, (char)size);
      break;
    case EA_AIPI:
      mem_set(mpuregs.ra[reg], data, (char)size);
      inc_ra(reg, (char)size);
      break;
    case EA_AIPD:
      dec_ra(reg, (char)size);
      mem_set(mpuregs.ra[reg], data, (char)size);
      break;
    case EA_AID:
      mem_set(mpuregs.ra[reg] + extl(imi_get_word()), data, (char)size);
      break;
    case EA_AIX:
      mem_set(mpuregs.ra[reg] + idx_get(), data, (char)size);
      break;
    case EA_SRT:
      mem_set(extl(imi_get_word()), data, (char)size);
      break;
    case EA_LNG:
      mem_set(imi_get(S_LONG), data, (char)size);
      break;
    case EA_PC:
      mem_set(save_pc + extl(imi_get_word()), data, (char)size);
      break;
    case EA_PCX:
      mem_set(save_pc + idx_get(), data, (char)size);
      break;
    default:
      err68a("アドレッシングモードが異常です。", __FILE__, __LINE__);
  }

  return false;
}

/*
 * 【説明】
 *   実効アドレスで示された値を取得する。
 *   この時、PCを移動させない。
 *
 * 【関数書式】
 *   retcode = get_data_at_ea_noinc(AceptAdrMode, mode, reg, &data);
 *
 * 【引数】
 *   int AceptAdrMode; <in>  処理可能なアドレッシングモード群 EA_????*
 *   int mode;         <in>  アドレッシングモード MD_??
 *   int reg;          <in>  レジスタ番号またはアドレッシングモード　MR_??
 *   Long *data;       <out> 取得するデータを格納する場所へのポインタ
 *
 * 【返値】
 *   true:  エラー
 *   false: 正常
 *
 */
bool get_data_at_ea_noinc(int AceptAdrMode, int mode, int reg, int size,
                          ULong* data) {
  ULong save_pc = mpuregs.pc;
  bool retcode = get_data_at_ea(AceptAdrMode, mode, reg, size, data);
  mpuregs.pc = save_pc;
  return retcode;
}

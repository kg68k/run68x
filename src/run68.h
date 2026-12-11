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

#ifndef RUN68_H
#define RUN68_H

#define RUN68VERSION "0.09a+MacOS"

#if __STDC_VERSION__ >= 202311L
#define NORETURN [[noreturn]]
#define UNUSED [[maybe_unused]]
#elif defined(__GNUC__)
#define NORETURN __attribute__((noreturn))
#define UNUSED __attribute__((unused))
#elif defined(_MSC_VER)
#define NORETURN __declspec(noreturn)
#define UNUSED
#else
#define NORETURN /* [[noreturn]] */
#define UNUSED   /* [[maybe_unused]] */
#endif

#ifdef __GNUC__
#define GCC_FORMAT(a, b) __attribute__((format(printf, a, b)))
#else
#define GCC_FORMAT(a, b)
#endif

#include <limits.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "human68k.h"
#include "m68k.h"

#ifdef _WIN32
#include <windows.h>
#else
#define MAX_PATH PATH_MAX
#define _stricmp strcasecmp
#endif

#if CHAR_MIN != 0
#error "plain 'char' type must be unsigned."
#endif

#define DEFAULT_MAIN_MEMORY_SIZE (12 * 1024 * 1024)
#define DEFAULT_HIGH_MEMORY_SIZE (0)
#define DEFAULT_STACK_SIZE (64 * 1024)
#define DEFAULT_ENV_SIZE (8 * 1024)

#define XHEAD_SIZE 0x40 /* Xファイルのヘッダサイズ */

#define TRAP0_WORK 0x20FF0000 /* TRAP割り込み処理先等のワーク領域 */
#define TRAP1_WORK 0x21FF0000 /* TRAP割り込み処理先等のワーク領域 */
#define TRAP2_WORK 0x22FF0000 /* TRAP割り込み処理先等のワーク領域 */
#define TRAP3_WORK 0x23FF0000 /* TRAP割り込み処理先等のワーク領域 */
#define TRAP4_WORK 0x24FF0000 /* TRAP割り込み処理先等のワーク領域 */
#define TRAP5_WORK 0x25FF0000 /* TRAP割り込み処理先等のワーク領域 */
#define TRAP6_WORK 0x26FF0000 /* TRAP割り込み処理先等のワーク領域 */
#define TRAP7_WORK 0x27FF0000 /* TRAP割り込み処理先等のワーク領域 */
#define TRAP8_WORK 0x28FF0000 /* TRAP割り込み処理先等のワーク領域 */

#define VECNO_VDISP 0x46
#define VECNO_CRTCRAS 0x4e

#define NEST_MAX 20
#define FILE_MAX 20

#define S_BYTE 0 /* BYTEサイズ */
#define S_WORD 1 /* WORDサイズ */
#define S_LONG 2 /* LONGサイズ */

#define MD_DD 0   /* データレジスタ直接 */
#define MD_AD 1   /* アドレスレジスタ直接 */
#define MD_AI 2   /* アドレスレジスタ間接 */
#define MD_AIPI 3 /* ポストインクリメント・アドレスレジスタ間接 */
#define MD_AIPD 4 /* プリデクリメント・アドレスレジスタ間接 */
#define MD_AID 5  /* ディスプレースメント付きアドレスレジスタ間接 */
#define MD_AIX 6  /* インデックス付きアドレスレジスタ間接 */
#define MD_OTH 7  /* その他 */

#define MR_SRT 0 /* 絶対ショート */
#define MR_LNG 1 /* 絶対ロング */
#define MR_PC 2  /* プログラムカウンタ相対 */
#define MR_PCX 3 /* インデックス付きプログラムカウンタ相対 */
#define MR_IM 4  /* イミディエイトデータ */

/* Replace from MD_xx, MR_xx */
#define EA_DD 0   /* データレジスタ直接 */
#define EA_AD 1   /* アドレスレジスタ直接 */
#define EA_AI 2   /* アドレスレジスタ間接 */
#define EA_AIPI 3 /* ポストインクリメント・アドレスレジスタ間接 */
#define EA_AIPD 4 /* プリデクリメント・アドレスレジスタ間接 */
#define EA_AID 5  /* ディスプレースメント付きアドレスレジスタ間接 */
#define EA_AIX 6  /* インデックス付きアドレスレジスタ間接 */
#define EA_SRT 7  /* 絶対ショート */
#define EA_LNG 8  /* 絶対ロング */
#define EA_PC 9   /* プログラムカウンタ相対 */
#define EA_PCX 10 /* インデックス付きプログラムカウンタ相対 */
#define EA_IM 11  /* イミディエイトデータ */

/* 選択可能実効アドレス組み合わせ   fedc ba98 7654 3210 */
#define EA_All 0x0fff            /* 0000 1111 1111 1111 */
#define EA_Control 0x07e4        /* 0000 0111 1110 0100 */
#define EA_Data 0x0ffd           /* 0000 1111 1111 1101 */
#define EA_PreDecriment 0x01f4   /* 0000 0001 1111 0100 */
#define EA_PostIncrement 0x07ec  /* 0000 0111 1110 1100 */
#define EA_VariableData 0x01fd   /* 0000 0001 1111 1101 */
#define EA_Variable 0x01ff       /* 0000 0001 1111 1111 */
#define EA_VariableMemory 0x01fc /* 0000 0001 1111 1100 */

#define CCR_X_ON() (mpuregs.sr |= CCR_X)
#define CCR_X_OFF() (mpuregs.sr &= ~CCR_X)
#define CCR_X_REF() (mpuregs.sr & CCR_X)
#define CCR_N_ON() (mpuregs.sr |= CCR_N)
#define CCR_N_OFF() (mpuregs.sr &= ~CCR_N)
#define CCR_N_REF() (mpuregs.sr & CCR_N)
#define CCR_Z_ON() (mpuregs.sr |= CCR_Z)
#define CCR_Z_OFF() (mpuregs.sr &= ~CCR_Z)
#define CCR_Z_REF() (mpuregs.sr & CCR_Z)
#define CCR_V_ON() (mpuregs.sr |= CCR_V)
#define CCR_V_OFF() (mpuregs.sr &= ~CCR_V)
#define CCR_V_REF() (mpuregs.sr & CCR_V)
#define CCR_C_ON() (mpuregs.sr |= CCR_C)
#define CCR_C_OFF() (mpuregs.sr &= ~CCR_C)
#define CCR_C_REF() (mpuregs.sr & CCR_C)
#define SR_S_ON() (mpuregs.sr |= SR_S)
#define SR_S_OFF() (mpuregs.sr &= ~SR_S)
#define SR_S_REF() (mpuregs.sr & SR_S)
#define SR_T_REF() (mpuregs.sr & SR_T1)

#define CCR_X_C_ON() (mpuregs.sr |= (CCR_X | CCR_C))
#define CCR_X_C_OFF() (mpuregs.sr &= ~(CCR_X | CCR_C))

#ifdef _WIN32
typedef struct {
  HANDLE handle;
} HostFileInfoMember;
#else
typedef struct {
  FILE* fp;
} HostFileInfoMember;
#endif

typedef struct {
  char* buffer;
  Long length;
  Long position;
} OnmemoryFileData;

// 全てのメンバーが代入でコピー可能なこと
typedef struct {
  HostFileInfoMember host;
  bool is_opened;
  FileOpenMode mode;
  unsigned int nest;
  OnmemoryFileData onmemory;
} FILEINFO;

typedef struct {
  ULong mainMemorySize;
  ULong highMemorySize;

  ULong trapPc;       // -tr MPU命令トレースを行うアドレス
  bool traceFunc;     // -f ファンクションコールトレース
  bool debug;         // -debug デバッガ有効
  bool readFileUtf8;  // -read-file-utf8

  bool iothrough;
} Settings;

/* デバッグ用に実行した命令の情報を保存しておく構造体 */
typedef struct {
  ULong pc;
  /* 本当は全レジスタを保存しておきたい。*/
  // オペコードも保存すべき(ただし先頭ワードだけでは不十分)。
  Long rmem;         /* READしたメモリ */
  char rsize;        /* B/W/L or N(READなし) movemの場合は最後の一つ */
  Long wmem;         /* WRITEしたメモリ */
  char wsize;        /* B/W/L or N(WRITEなし) movemの場合は最後の一つ */
  char mnemonic[64]; /* ニーモニック(できれば) */
} EXEC_INSTRUCTION_INFO;

/* eaaccess.c */
bool get_data_at_ea(int AceptAdrMode, int mode, int reg, int size, ULong* data);
bool set_data_at_ea(int AceptAdrMode, int mode, int reg, int size, ULong data);
bool get_ea(ULong save_pc, int AceptAdrMode, int mode, int reg, ULong* data);
bool get_data_at_ea_noinc(int AceptAdrMode, int mode, int reg, int size,
                          ULong* data);

/* run68.c */
typedef struct {
  ULong rd[8];  // アドレスレジスタ
  ULong ra[8];  // データレジスタ
  ULong usp;    // ユーザースタックポインタ
  ULong pc;     // プログラムカウンタ
  UWord sr;     // ステータスレジスタ
} MpuRegs;

extern ULong DefaultExceptionHandler[256];
extern EXEC_INSTRUCTION_INFO OP_info;  // 命令実行情報
extern FILEINFO finfo[FILE_MAX];       // ファイル管理テーブル
extern Settings settings;
extern const char size_char[3];
extern MpuRegs mpuregs;
extern ULong superjsr_ret;       // DOSCALL SUPER_JSRの戻りアドレス
extern Long psp[NEST_MAX];       // PSP
extern ULong nest_pc[NEST_MAX];  // 親プロセスへの戻りアドレスを保存
extern ULong nest_sp[NEST_MAX];  // 親プロセスのスタックポインタを保存
extern unsigned int nest_cnt;    // 子プロセスを起動するたびに+1
extern jmp_buf jmp_when_abort;   // アボート処理のためのジャンプバッファ
extern UWord cwatchpoint;        // 命令ウォッチ

void print(const char* message);
void printFmt(const char* fmt, ...) GCC_FORMAT(1, 2);

/* getini.c */
void read_ini(char* path);
void readenv_from_ini(char* path, ULong envbuf);

/* load.c */
typedef struct {
  ULong codeSize;
  ULong bssSize;
} ProgramSpec;

FILE* prog_open(char*, ULong, void (*)(const char*));
Long prog_read(FILE*, char*, Long, Long*, Long*, void (*)(const char*),
               ExecType);
void BuildPsp(ULong psp, ULong envptr, ULong cmdline, UWord parentSr,
              ULong parentSsp, const ProgramSpec* progSpec,
              const Human68kPathName* pathname);

/* exec.c */
bool prog_exec(void);
bool get_cond(char);
NORETURN void err68(const char*);
NORETURN void err68a(const char* mes, char* file, int line);
NORETURN void err68b(char* mes, ULong pc, Long ppc);
bool IllegalInstruction(void);
void text_color(short);
Long get_locate(void);
void OPBuf_insert(const EXEC_INSTRUCTION_INFO* op);
void OPBuf_clear();
int OPBuf_numentries();
const EXEC_INSTRUCTION_INFO* OPBuf_getentry(int no);
void OPBuf_display(int n);

/* doscall.c */
void close_all_files(void);
bool dos_call(UByte);
Long gets2(char* str, int max);

/* key.c */
void get_fnckey(int, char*);
void put_fnckey(int, char*);

/* line?.c */
bool line0(char*);
bool line2(char*);
bool line4(char*);
bool line5(char*);
bool line6(char*);
bool line7(char*);
bool line8(char*);
bool line9(char*);
bool lineb(char*);
bool linec(char*);
bool lined(char*);
bool linee(char*);
bool linef(char*);

// line_8.c
Long SubBcd(Long x, Long y);

/* debugger.c */
extern ULong stepcount;

typedef enum {
  RUN68_COMMAND_BREAK,   /* ブレークポイントの設定 */
  RUN68_COMMAND_CLEAR,   /* ブレークポイントのクリア */
  RUN68_COMMAND_CONT,    /* 実行の継続 */
  RUN68_COMMAND_DUMP,    /* メモリをダンプする */
  RUN68_COMMAND_HELP,    /* デバッガのヘルプ */
  RUN68_COMMAND_HISTORY, /* 命令の実行履歴 */
  RUN68_COMMAND_LIST,    /* ディスアセンブル */
  RUN68_COMMAND_NEXT,    /* STEPと同じ。ただし、サブルーチン呼出しはスキップ */
  RUN68_COMMAND_QUIT,    /* run68を終了する */
  RUN68_COMMAND_REG,     /* レジスタの内容を表示する */
  RUN68_COMMAND_RUN,     /* 環境を初期化してプログラム実行 */
  RUN68_COMMAND_SET,     /* メモリに値をセットする */
  RUN68_COMMAND_STEP,    /* 一命令分ステップ実行 */
  RUN68_COMMAND_WATCHC,  /* 命令ウォッチ */
  RUN68_COMMAND_NULL,    /* コマンドではない(移動禁止) */
  RUN68_COMMAND_ERROR    /* コマンドエラー(移動禁止) */
} RUN68_COMMAND;

RUN68_COMMAND debugger(bool running);

/* conditions.c */
void general_conditions(Long dest, int size);
void add_conditions(Long src, Long dest, Long result, int size, bool zero_flag);
void cmp_conditions(Long src, Long dest, Long result, int size);
void sub_conditions(Long src, Long dest, Long result, int size, bool zero_flag);
void neg_conditions(Long dest, Long result, int size, bool zero_flag);
#ifdef TEST_CCR
void check(char* mode, Long src, Long dest, Long result, int size,
           short before);
#endif

// dissassemble.c
char* disassemble(ULong addr, ULong* next_addr);

// 符号拡張
static inline UWord extw(Byte b) { return (Word)b; }
static inline ULong extbl(Byte b) { return (Long)b; }
static inline ULong extl(Word w) { return (Long)w; }

/*
０ライン命令：movep, addi, subi, cmpi, andi, eori, ori, btst, bset, bclr, bchg
１ライン命令：move.b
２ライン命令：move.l, movea.l
３ライン命令：move.w, movea.w
４ライン命令：moveccr, movesr, moveusp, movem, swap, lea, pea, link, unlk,
　　　　　　　clr, ext, neg, negx, tst, tas, not, nbcd, jmp, jsr, rtr, rts,
　　　　　　　trap, trapv, chk, rte, reset, stop, nop
５ライン命令：addq, subq, dbcc, scc
６ライン命令：bcc, bra, bsr
７ライン命令：moveq
８ライン命令：divs, divu, or, sbcd
９ライン命令：sub, suba, subx
Ｂライン命令：cmp, cmpa, cmpm, eor
Ｃライン命令：exg, muls, mulu, and, abcd
Ｄライン命令：add, adda, addx
Ｅライン命令：asl, asr, lsl, lsr, rol, ror, roxl, roxr
*/

#endif

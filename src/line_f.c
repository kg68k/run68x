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

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fefunc.h"
#include "human68k.h"
#include "mem.h"
#include "operate.h"
#include "run68.h"

#define CCR_N_C_ON() (mpuregs.sr |= (CCR_N | CCR_C))
#define CCR_N_C_OFF() (mpuregs.sr &= ~(CCR_N | CCR_C))
#define CCR_V_C_ON() (mpuregs.sr |= (CCR_V | CCR_C))
#define CCR_Z_C_ON() (mpuregs.sr |= (CCR_Z | CCR_C))

/*
 　機能：倍精度浮動小数点数をレジスタ2つに移動する
 戻り値：なし
*/
static void From_dbl(DBL* p, int reg) {
  mpuregs.rd[reg] = (p->c[7] << 24);
  mpuregs.rd[reg] |= (p->c[6] << 16);
  mpuregs.rd[reg] |= (p->c[5] << 8);
  mpuregs.rd[reg] |= p->c[4];
  mpuregs.rd[reg + 1] = (p->c[3] << 24);
  mpuregs.rd[reg + 1] |= (p->c[2] << 16);
  mpuregs.rd[reg + 1] |= (p->c[1] << 8);
  mpuregs.rd[reg + 1] |= p->c[0];
}

/*
 　機能：4バイト整数2つに入った倍精度浮動小数点数をエンディアン変換する
 戻り値：なし
*/
static void To_dbl(DBL* dbl, Long d0, Long d1) {
#ifdef __BIG_ENDIAN__
  dbl->l[0] = d0;
  dbl->l[1] = d1;
#else
  dbl->l[0] = d1;
  dbl->l[1] = d0;
#endif
}

/*
 　機能：FEFUNC _LMULを実行する(エラーは未サポート)
 戻り値：演算結果
*/
static Long Lmul(Long d0, Long d1) { return (d0 * d1); }

/*
 　機能：FEFUNC _LDIVを実行する
 戻り値：演算結果
*/
static Long Ldiv(Long d0, Long d1) {
  if (d1 == 0) {
    CCR_C_ON();
    return (0);
  }

  CCR_C_OFF();
  return (d0 / d1);
}

/*
 　機能：FEFUNC _LMODを実行する
 戻り値：演算結果
*/
static Long Lmod(Long d0, Long d1) {
  if (d1 == 0) {
    CCR_C_ON();
    return (0);
  }

  CCR_C_OFF();
  return (d0 % d1);
}

/*
 　機能：FEFUNC _UMULを実行する(エラーは未サポート)
 戻り値：演算結果
*/
static ULong Umul(ULong d0, ULong d1) { return (d0 * d1); }

/*
 　機能：FEFUNC _UDIVを実行する
 戻り値：演算結果
*/
static ULong Udiv(ULong d0, ULong d1) {
  if (d1 == 0) {
    CCR_C_ON();
    return (0);
  }

  CCR_C_OFF();
  return (d0 / d1);
}

/*
 　機能：FEFUNC _UMODを実行する
 戻り値：演算結果
*/
static ULong Umod(ULong d0, ULong d1) {
  if (d1 == 0) {
    CCR_C_ON();
    return (0);
  }

  CCR_C_OFF();
  return (d0 % d1);
}

/*
 　機能：FEFUNC _DTOLを実行する(エラーは未サポート)
 戻り値：変換された整数
*/
static Long Dtol(Long d0, Long d1) {
  DBL arg1;

  To_dbl(&arg1, d0, d1);

  return ((Long)arg1.dbl);
}

/*
 　機能：FEFUNC _LTOFを実行する
 戻り値：なし
*/
static Long Ltof(Long d0) {
  FLT fl = {.flt = (float)d0};

  d0 = (fl.c[3] << 24);
  d0 |= (fl.c[2] << 16);
  d0 |= (fl.c[1] << 8);
  d0 |= fl.c[0];

  return (d0);
}

static FLT LongToFLT(Long d0) {
  FLT fl = {.c = {(d0 & 0xFF), ((d0 >> 8) & 0xFF), ((d0 >> 16) & 0xFF),
                  ((d0 >> 24) & 0xFF)}};
  return fl;
}

/*
 　機能：FEFUNC _FTOLを実行する(エラーは未サポート)
 戻り値：変換された整数
*/
static Long Ftol(Long d0) {
  FLT fl = LongToFLT(d0);
  return ((Long)fl.flt);
}

/*
 　機能：FEFUNC _FTODを実行する
 戻り値：なし
*/
static void Ftod(Long d0) {
  FLT arg = LongToFLT(d0);
  DBL ret = {.dbl = arg.flt};

  From_dbl(&ret, 0);
}

/*
 　機能：数字文字列の数字以外の部分までの長さを求める
 戻り値：長さ
*/
static int Strl(char* p, int base) {
  int l;

  for (l = 0; p[l] == ' '; l++) {
    // 空白を飛ばす。
  }
  switch (base) {
    case 10:
      for (; p[l] != '\0'; l++) {
        if (p[l] >= '0' && p[l] <= '9') continue;
        if (p[l] == '.') continue;
        break;
      }
      break;
    case 2:
      for (; p[l] != '\0'; l++) {
        if (p[l] != '0' && p[l] != '1') break;
      }
      break;
    case 8:
      for (; p[l] != '\0'; l++) {
        if (p[l] < '0' || p[l] > '7') break;
      }
      break;
    case 16:
      for (; p[l] != '\0'; l++) {
        if (p[l] >= '0' && p[l] <= '9') continue;
        if (p[l] >= 'A' && p[l] <= 'F') continue;
        break;
      }
      break;
  }
  return (l);
}

/*
 　機能：FEFUNC _STOLを実行する
 戻り値：変換された整数
*/
static Long Stol(Long adr) {
  char* p = GetStringSuper(adr);

  errno = 0;
  Long ret = strtol(p, NULL, 10);
  if (ret == 0) {
    if (errno == EINVAL) {
      CCR_N_C_ON();
      CCR_V_OFF();
    } else {
      CCR_C_OFF();
      mpuregs.ra[0] += Strl(p, 10);
    }
  } else {
    if (errno == ERANGE) {
      CCR_V_C_ON();
      CCR_N_OFF();
    } else {
      CCR_C_OFF();
      mpuregs.ra[0] += Strl(p, 10);
    }
  }
  return (ret);
}

/*
 　機能：FEFUNC _STODを実行する
 戻り値：なし
*/
static void Stod(Long adr) {
  char* p = GetStringSuper(adr);

  errno = 0;
  DBL ret = {.dbl = atof(p)};
  if (errno == ERANGE) {
    CCR_V_C_ON();
    CCR_N_OFF();
  } else {
    CCR_C_OFF();
    mpuregs.ra[0] += Strl(p, 10);
  }

  From_dbl(&ret, 0);

  if (ret.dbl == (Long)ret.dbl) {
    mpuregs.rd[2] |= 0xFFFF;
    mpuregs.rd[3] = (Long)ret.dbl;
  } else {
    mpuregs.rd[2] &= 0xFFFF0000;
  }
}

/*
 　機能：FEFUNC _LTODを実行する
 戻り値：なし
*/
static void Ltod(Long num) {
  DBL arg1 = {.dbl = num};

  From_dbl(&arg1, 0);
}

/*
 　機能：FEFUNC _DTOSを実行する
 戻り値：なし
*/
static void Dtos(Long d0, Long d1, Long a0) {
  DBL arg1;
  To_dbl(&arg1, d0, d1);

  char buf[32];
  snprintf(buf, sizeof(buf), "%.14g", arg1.dbl);
  WriteStringSuper(a0, buf);
  mpuregs.ra[0] += strlen(buf);
}

/*
 　機能：FEFUNC _LTOSを実行する
 戻り値：なし
*/
static void Ltos(Long num, ULong adr) {
  char buf[32];
  snprintf(buf, sizeof(buf), "%d", num);
  WriteStringSuper(adr, buf);
  mpuregs.ra[0] += strlen(buf);
}

/*
 　機能：FEFUNC _HTOSを実行する
 戻り値：なし
*/
static void Htos(Long num, ULong adr) {
  char buf[32];
  snprintf(buf, sizeof(buf), "%X", num);
  WriteStringSuper(adr, buf);
  mpuregs.ra[0] += strlen(buf);
}

/*
 　機能：FEFUNC _OTOSを実行する
 戻り値：なし
*/
static void Otos(Long num, ULong adr) {
  char buf[32];
  snprintf(buf, sizeof(buf), "%o", num);
  WriteStringSuper(adr, buf);
  mpuregs.ra[0] += strlen(buf);
}

/*
 　機能：FEFUNC _BTOSを実行する
 戻り値：なし
*/
static void Btos(Long num, ULong adr) {
  char buf[48] = {0};
  char* p = buf;

  if (num == 0) {
    *p++ = '0';
  } else {
    ULong mask = 1u << 31;
    for (; mask; mask >>= 1) {  // 上位桁の0は出力しない
      if ((num & mask) != 0) break;
    }
    for (; mask; mask >>= 1) {
      *p++ = (num & mask) ? '1' : '0';
    }
  }
  *p = '\0';

  WriteStringSuper(adr, buf);
  mpuregs.ra[0] += strlen(buf);
}

/*
 　機能：FEFUNC _VALを実行する
 戻り値：なし
*/
static void Val(ULong str) {
  DBL ret = {0.0};
  char* p = GetStringSuper(str);
  int base = 10;

  if (p[0] == '&') {
    char c = toupper(p[1]);
    if (c == 'H')
      base = 16;
    else if (c == 'O')
      base = 8;
    else if (c == 'B')
      base = 2;
    else {
      CCR_N_C_ON();
      CCR_V_OFF();
      return;
    }
    errno = 0;
    unsigned long ul = strtoul(p + 2, NULL, base);
    if (ul == ULONG_MAX && errno == ERANGE) {
      CCR_V_C_ON();
      CCR_N_OFF();
      return;
    }
    ret.dbl = (double)ul;
  } else {
    errno = 0;
    ret.dbl = strtod(p, NULL);
    if (errno != 0) {
      CCR_V_C_ON();
      CCR_N_OFF();
      return;
    }
  }
  mpuregs.ra[0] += Strl((base == 10) ? p : p + 2, base);

  From_dbl(&ret, 0);

  if (base == 10 && ret.dbl == (Long)ret.dbl) {
    mpuregs.rd[2] |= 0xFFFF;
    mpuregs.rd[3] = (Long)ret.dbl;
  } else {
    mpuregs.rd[2] &= 0xFFFF0000;
  }
  CCR_C_OFF();
}

/*
 　機能：FEFUNC _IUSINGを実行する
 戻り値：なし
*/
static void Iusing(Long num, Long keta, ULong adr) {
  keta = (ULong)keta % 100;
  if (keta == 0) return;

  char buf[256];
  snprintf(buf, sizeof(buf), "%*d", keta, num);
  WriteStringSuper(adr, buf);
  mpuregs.ra[0] += strlen(buf);
}

/*
 　機能：FEFUNC _USINGを実行する(アトリビュート一部未対応)
 戻り値：なし
*/
static void Using(Long d0, Long d1, Long isz, Long dsz, Long atr, ULong a0) {
  DBL arg1;
  To_dbl(&arg1, d0, d1);

  isz = (ULong)isz % 100;
  if (isz == 0) return;

  if (dsz <= 0) {
    dsz = 0;
  } else {
    dsz = (ULong)dsz % 100;
    isz += dsz + 1; /* 1 = strlen( "." ) */
    isz = (ULong)isz % 100;
    if (isz == 0) return;
  }

  char buf[384], str[384];
  snprintf(buf, 256, "%*.*f", isz, dsz, arg1.dbl);
  char* p = buf;

  /* bit5or6が立っていたら'-'を取る */
  if ((atr & 0x60) != 0 && arg1.dbl < 0) {
    if (*p == '-' && (Long)strlen(p) > isz) {
      strcpy(str, p + 1);
      strcpy(p, str);
    } else {
      char* p2 = p;
      while (*p2 == ' ') p2++;
      if (*p2 == '-') /* 念のため */
        *p2 = ' ';
    }
  }

  /* '\'を先頭に付加 */
  if ((atr & 0x02) != 0) {
    char* p2 = p;
    str[0] = '\0';
    while (*p2 == ' ') {
      if (p2 != p) strcat(str, " ");
      p2++;
    }
    if (*p2 == '-') {
      strcat(str, "-");
      *p2 = '\\';
    } else {
      strcat(str, "\\");
    }
    strcat(str, p2);
    strcpy(p, str);
  }

  /* 正の場合'+'を先頭に付加 */
  if ((atr & 0x10) != 0 && arg1.dbl >= 0) {
    strcpy(str, "+");
    strcat(str, p);
    strcpy(p, str);
  }

  /* 符号を末尾に付加 */
  if ((atr & 0x20) != 0) {
    if (arg1.dbl < 0)
      strcat(p, "-");
    else
      strcat(p, "+");
  }

  /* 負の場合'-'を、正の場合スペースを末尾に付加 */
  if ((atr & 0x40) != 0) {
    if (arg1.dbl < 0)
      strcat(p, "-");
    else
      strcat(p, " ");
  }

  WriteStringSuper(a0, buf);
  mpuregs.ra[0] += strlen(buf);
}

/*
 　機能：FEFUNC _DTSTを実行する
 戻り値：なし
*/
static void Dtst(Long d0, Long d1) {
  DBL arg;

  To_dbl(&arg, d0, d1);

  if (arg.dbl == 0) {
    CCR_Z_ON();
    CCR_N_OFF();
  } else if (arg.dbl < 0) {
    CCR_Z_OFF();
    CCR_N_ON();
  } else {
    CCR_Z_OFF();
    CCR_N_OFF();
  }
}

/*
 　機能：FEFUNC _DCMPを実行する
 戻り値：なし
*/
static void Dcmp(Long d0, Long d1, Long d2, Long d3) {
  DBL arg1;
  DBL arg2;

  To_dbl(&arg1, d0, d1);
  To_dbl(&arg2, d2, d3);

  arg1.dbl = arg1.dbl - arg2.dbl;

  if (arg1.dbl < 0) {
    CCR_N_C_ON();
    CCR_Z_OFF();
  } else if (arg1.dbl > 0) {
    CCR_N_C_OFF();
    CCR_Z_OFF();
  } else {
    CCR_N_C_OFF();
    CCR_Z_ON();
  }
}

/*
 　機能：FEFUNC _DNEGを実行する
 戻り値：なし
*/
static void Dneg(Long d0, Long d1) {
  DBL arg1;

  To_dbl(&arg1, d0, d1);

  arg1.dbl = -arg1.dbl;

  From_dbl(&arg1, 0);
}

/*
 　機能：FEFUNC _DADDを実行する
 戻り値：なし
*/
static void Dadd(Long d0, Long d1, Long d2, Long d3) {
  DBL arg1;
  DBL arg2;

  To_dbl(&arg1, d0, d1);
  To_dbl(&arg2, d2, d3);

  CCR_C_OFF();
  arg1.dbl = arg1.dbl + arg2.dbl;

  From_dbl(&arg1, 0);
}

/*
 　機能：FEFUNC _DSUBを実行する
 戻り値：なし
*/
static void Dsub(Long d0, Long d1, Long d2, Long d3) {
  DBL arg1;
  DBL arg2;

  To_dbl(&arg1, d0, d1);
  To_dbl(&arg2, d2, d3);

  CCR_C_OFF();
  arg1.dbl = arg1.dbl - arg2.dbl;

  From_dbl(&arg1, 0);
}

/*
 　機能：FEFUNC _DMULを実行する
 戻り値：なし
*/
static void Dmul(Long d0, Long d1, Long d2, Long d3) {
  DBL arg1;
  DBL arg2;

  To_dbl(&arg1, d0, d1);
  To_dbl(&arg2, d2, d3);

  CCR_C_OFF();
  arg1.dbl = arg1.dbl * arg2.dbl;

  From_dbl(&arg1, 0);
}

/*
 　機能：FEFUNC _DDIVを実行する
 戻り値：なし
*/
static void Ddiv(Long d0, Long d1, Long d2, Long d3) {
  DBL arg1;
  DBL arg2;

  To_dbl(&arg1, d0, d1);
  To_dbl(&arg2, d2, d3);

  if (arg2.dbl == 0) {
    CCR_Z_C_ON();
    return;
  }

  CCR_C_OFF();
  arg1.dbl = arg1.dbl / arg2.dbl;

  From_dbl(&arg1, 0);
}

/*
 　機能：FEFUNC _DMODを実行する
 戻り値：なし
*/
static void Dmod(Long d0, Long d1, Long d2, Long d3) {
  DBL arg1;
  DBL arg2;

  To_dbl(&arg1, d0, d1);
  To_dbl(&arg2, d2, d3);

  if (arg2.dbl == 0) {
    CCR_Z_C_ON();
    return;
  }

  CCR_C_OFF();
  arg1.dbl = fmod(arg1.dbl, arg2.dbl);

  From_dbl(&arg1, 0);
}

/*
 　機能：FEFUNC _DABSを実行する
 戻り値：なし
*/
static void Dabs(Long d0, Long d1) {
  DBL arg1;

  To_dbl(&arg1, d0, d1);

  arg1.dbl = fabs(arg1.dbl);

  From_dbl(&arg1, 0);
}

/*
 　機能：FEFUNC _DFLOORを実行する
 戻り値：なし
*/
static void Dfloor(Long d0, Long d1) {
  DBL arg1;

  To_dbl(&arg1, d0, d1);

  arg1.dbl = floor(arg1.dbl);

  From_dbl(&arg1, 0);
}

/*
 　機能：FEFUNC _SINを実行する
 戻り値：なし
*/
static void Sin(Long d0, Long d1) {
  DBL arg;
  To_dbl(&arg, d0, d1);
  DBL ans = {.dbl = sin(arg.dbl)};

  From_dbl(&ans, 0);
}

/*
 　機能：FEFUNC _COSを実行する
 戻り値：なし
*/
static void Cos(Long d0, Long d1) {
  DBL arg;
  To_dbl(&arg, d0, d1);
  DBL ans = {.dbl = cos(arg.dbl)};

  From_dbl(&ans, 0);
}

/*
 　機能：FEFUNC _TANを実行する
 戻り値：なし
*/
static void Tan(Long d0, Long d1) {
  DBL arg;
  To_dbl(&arg, d0, d1);
  DBL ans = {.dbl = tan(arg.dbl)};
  CCR_C_OFF();

  From_dbl(&ans, 0);
}

/*
 　機能：FEFUNC _ATANを実行する
 戻り値：なし
*/
static void Atan(Long d0, Long d1) {
  DBL arg;
  To_dbl(&arg, d0, d1);
  DBL ans = {.dbl = atan(arg.dbl)};

  From_dbl(&ans, 0);
}

/*
 　機能：FEFUNC _LOGを実行する
 戻り値：なし
*/
static void Log(Long d0, Long d1) {
  DBL arg;

  To_dbl(&arg, d0, d1);

  if (arg.dbl == 0) {
    CCR_Z_C_ON();
    return;
  }

  DBL ans = {.dbl = log(arg.dbl)};
  CCR_C_OFF();

  From_dbl(&ans, 0);
}

/*
 　機能：FEFUNC _EXPを実行する
 戻り値：なし
*/
static void Exp(Long d0, Long d1) {
  DBL arg;

  To_dbl(&arg, d0, d1);

  if (arg.dbl > 709.782712893) {
    CCR_V_C_ON();
    CCR_Z_OFF();
    return;
  }

  errno = 0;
  DBL ans = {.dbl = exp(arg.dbl)};
  CCR_C_OFF();

  From_dbl(&ans, 0);
}

/*
 　機能：FEFUNC _SQRを実行する
 戻り値：なし
*/
static void Sqr(Long d0, Long d1) {
  DBL arg;

  To_dbl(&arg, d0, d1);

  if (arg.dbl < 0) {
    CCR_C_ON();
    return;
  }
  DBL ans = {.dbl = sqrt(arg.dbl)};
  CCR_C_OFF();

  From_dbl(&ans, 0);
}

/*
 　機能：FEFUNC _FTSTを実行する
 戻り値：なし
*/
static void Ftst(Long d0) {
  FLT arg = LongToFLT(d0);

  if (arg.flt == 0) {
    CCR_Z_ON();
    CCR_N_OFF();
  } else if (arg.flt < 0) {
    CCR_Z_OFF();
    CCR_N_ON();
  } else {
    CCR_Z_OFF();
    CCR_N_OFF();
  }
}

/*
 　機能：FEFUNC _FMULを実行する＜エラーは未サポート＞
 戻り値：演算結果
*/
static Long Fmul(Long d0, Long d1) {
  FLT arg1 = LongToFLT(d0);
  FLT arg2 = LongToFLT(d1);

  CCR_C_OFF();
  arg1.flt = arg1.flt * arg2.flt;

  d0 = (arg1.c[3] << 24);
  d0 |= (arg1.c[2] << 16);
  d0 |= (arg1.c[1] << 8);
  d0 |= arg1.c[0];

  return (d0);
}

/*
 　機能：FEFUNC _FDIVを実行する
 戻り値：なし
*/
static Long Fdiv(Long d0, Long d1) {
  FLT arg1 = LongToFLT(d0);
  FLT arg2 = LongToFLT(d1);

  if (arg2.flt == 0) {
    CCR_Z_C_ON();
    return (0);
  }

  CCR_C_OFF();
  arg1.flt = arg1.flt / arg2.flt;

  d0 = (arg1.c[3] << 24);
  d0 |= (arg1.c[2] << 16);
  d0 |= (arg1.c[1] << 8);
  d0 |= arg1.c[0];

  return (d0);
}

/*
 　機能：FEFUNC _CLMULを実行する(エラーは未サポート)
 戻り値：なし
*/
static void Clmul(ULong adr) {
  Long a;
  Long b;

  a = mem_get(adr, S_LONG);
  b = mem_get(adr + 4, S_LONG);

  a = a * b;
  CCR_C_OFF();

  mem_set(adr, a, S_LONG);
}

/*
 　機能：FEFUNC _CLDIVを実行する
 戻り値：なし
*/
static void Cldiv(ULong adr) {
  Long a;
  Long b;

  a = mem_get(adr, S_LONG);
  b = mem_get(adr + 4, S_LONG);

  if (b == 0) {
    CCR_C_ON();
    return;
  }

  a = a / b;
  CCR_C_OFF();

  mem_set(adr, a, S_LONG);
}

/*
 　機能：FEFUNC _CLMODを実行する
 戻り値：なし
*/
static void Clmod(ULong adr) {
  Long a;
  Long b;

  a = mem_get(adr, S_LONG);
  b = mem_get(adr + 4, S_LONG);

  if (b == 0) {
    CCR_C_ON();
    return;
  }

  a = a % b;
  CCR_C_OFF();

  mem_set(adr, a, S_LONG);
}

/*
 　機能：FEFUNC _CUMULを実行する(エラーは未サポート)
 戻り値：なし
*/
static void Cumul(ULong adr) {
  ULong a;
  ULong b;

  a = mem_get(adr, S_LONG);
  b = mem_get(adr + 4, S_LONG);

  a = a * b;
  CCR_C_OFF();

  mem_set(adr, a, S_LONG);
}

/*
 　機能：FEFUNC _CUDIVを実行する
 戻り値：なし
*/
static void Cudiv(ULong adr) {
  ULong a;
  ULong b;

  a = mem_get(adr, S_LONG);
  b = mem_get(adr + 4, S_LONG);

  if (b == 0) {
    CCR_C_ON();
    return;
  }

  a = a / b;
  CCR_C_OFF();

  mem_set(adr, a, S_LONG);
}

/*
 　機能：FEFUNC _CUMODを実行する
 戻り値：なし
*/
static void Cumod(ULong adr) {
  ULong a;
  ULong b;

  a = mem_get(adr, S_LONG);
  b = mem_get(adr + 4, S_LONG);

  if (b == 0) {
    CCR_C_ON();
    return;
  }

  a = a % b;
  CCR_C_OFF();

  mem_set(adr, a, S_LONG);
}

/*
 　機能：FEFUNC _CLTODを実行する
 戻り値：なし
*/
static void Cltod(ULong adr) {
  Long num = mem_get(adr, S_LONG);
  DBL arg1 = {.dbl = num};

  Long d0 = mpuregs.rd[0];
  Long d1 = mpuregs.rd[1];
  From_dbl(&arg1, 0);
  mem_set(adr, mpuregs.rd[0], S_LONG);
  mem_set(adr + 4, mpuregs.rd[1], S_LONG);
  mpuregs.rd[0] = d0;
  mpuregs.rd[1] = d1;
}

/*
 　機能：FEFUNC _CDTOLを実行する(エラーは未サポート)
 戻り値：なし
*/
static void Cdtol(ULong adr) {
  DBL arg1;
  Long d0;
  Long d1;

  d0 = mem_get(adr, S_LONG);
  d1 = mem_get(adr + 4, S_LONG);
  To_dbl(&arg1, d0, d1);

  d0 = (Long)arg1.dbl;

  mem_set(adr, d0, S_LONG);
}

/*
 　機能：FEFUNC _CFTODを実行する
 戻り値：なし
*/
static void Cftod(ULong adr) {
  ULong d0 = mem_get(adr, S_LONG);
  ULong d1;

  FLT fl = LongToFLT(d0);
  DBL db = {.dbl = fl.flt};

  d0 = mpuregs.rd[0];
  d1 = mpuregs.rd[1];
  From_dbl(&db, 0);
  mem_set(adr, mpuregs.rd[0], S_LONG);
  mem_set(adr + 4, mpuregs.rd[1], S_LONG);
  mpuregs.rd[0] = d0;
  mpuregs.rd[1] = d1;
}

/*
 　機能：FEFUNC _CDTOFを実行する
 戻り値：なし
*/
static void Cdtof(ULong adr) {
  DBL arg;

  ULong d0 = mpuregs.rd[0];
  ULong d1 = mpuregs.rd[1];
  mpuregs.rd[0] = mem_get(adr, S_LONG);
  mpuregs.rd[1] = mem_get(adr + 4, S_LONG);
  To_dbl(&arg, d0, d1);
  mpuregs.rd[0] = d0;
  mpuregs.rd[1] = d1;

  FLT fl = {.flt = (float)arg.dbl};
  CCR_C_OFF();

  d0 = (fl.c[3] << 24);
  d0 |= (fl.c[2] << 16);
  d0 |= (fl.c[1] << 8);
  d0 |= fl.c[0];
  mem_set(adr, d0, S_LONG);
}

/*
 　機能：FEFUNC _CDCMPを実行する
 戻り値：なし
*/
static void Cdcmp(ULong adr) {
  DBL arg1;
  DBL arg2;

  ULong d0 = mpuregs.rd[0];
  ULong d1 = mpuregs.rd[1];
  mpuregs.rd[0] = mem_get(adr, S_LONG);
  mpuregs.rd[1] = mem_get(adr + 4, S_LONG);
  To_dbl(&arg1, d0, d1);
  mpuregs.rd[0] = mem_get(adr + 8, S_LONG);
  mpuregs.rd[1] = mem_get(adr + 12, S_LONG);
  To_dbl(&arg2, d0, d1);
  mpuregs.rd[0] = d0;
  mpuregs.rd[1] = d1;

  arg1.dbl = arg1.dbl - arg2.dbl;

  if (arg1.dbl < 0) {
    CCR_N_C_ON();
    CCR_Z_OFF();
  } else if (arg1.dbl > 0) {
    CCR_N_C_OFF();
    CCR_Z_OFF();
  } else {
    CCR_N_C_OFF();
    CCR_Z_ON();
  }
}

/*
 　機能：FEFUNC _CDADDを実行する
 戻り値：なし
*/
static void Cdadd(ULong adr) {
  DBL a = {0.0};
  DBL b = {0.0};
  int i;

  for (i = 0; i < 8; i++) {
    a.c[i] = (unsigned char)mem_get(adr + 7 - i, S_BYTE);
    b.c[i] = (unsigned char)mem_get(adr + 15 - i, S_BYTE);
  }

  a.dbl = a.dbl + b.dbl;

  for (i = 0; i < 8; i++) mem_set(adr + 7 - i, a.c[i], S_BYTE);
}

/*
 　機能：FEFUNC _CDSUBを実行する
 戻り値：なし
*/
static void Cdsub(ULong adr) {
  DBL a = {0.0};
  DBL b = {0.0};
  int i;

  for (i = 0; i < 8; i++) {
    a.c[i] = (unsigned char)mem_get(adr + 7 - i, S_BYTE);
    b.c[i] = (unsigned char)mem_get(adr + 15 - i, S_BYTE);
  }

  a.dbl = a.dbl - b.dbl;

  for (i = 0; i < 8; i++) mem_set(adr + 7 - i, a.c[i], S_BYTE);
}

/*
 　機能：FEFUNC _CDMULを実行する
 戻り値：なし
*/
static void Cdmul(ULong adr) {
  DBL a = {0.0};
  DBL b = {0.0};
  int i;

  for (i = 0; i < 8; i++) {
    a.c[i] = (unsigned char)mem_get(adr + 7 - i, S_BYTE);
    b.c[i] = (unsigned char)mem_get(adr + 15 - i, S_BYTE);
  }

  a.dbl = a.dbl * b.dbl;

  for (i = 0; i < 8; i++) mem_set(adr + 7 - i, a.c[i], S_BYTE);
}

/*
 　機能：FEFUNC _CDDIVを実行する
 戻り値：なし
*/
static void Cddiv(ULong adr) {
  DBL a = {0.0};
  DBL b = {0.0};
  int i;

  for (i = 0; i < 8; i++) {
    a.c[i] = (unsigned char)mem_get(adr + 7 - i, S_BYTE);
    b.c[i] = (unsigned char)mem_get(adr + 15 - i, S_BYTE);
  }

  if (b.dbl == 0) {
    CCR_Z_C_ON();
    return;
  }

  CCR_C_OFF();
  a.dbl = a.dbl / b.dbl;

  for (i = 0; i < 8; i++) mem_set(adr + 7 - i, a.c[i], S_BYTE);
}

static void Pow(Long d0, Long d1, Long d2, Long d3) {
  DBL arg0, arg1;

  To_dbl(&arg0, d0, d1);
  To_dbl(&arg1, d2, d3);

  DBL ans = {.dbl = pow(arg0.dbl, arg1.dbl)};
  CCR_C_OFF();

  From_dbl(&ans, 0);
}

/*
 　機能：FLOAT CALLを実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
static bool fefunc(UByte code) {
  short save_s = SR_S_REF();
  SR_S_ON();

  /* F系列のベクタが書き換えられているかどうか検査 */
  ULong adr = mem_get(VECNO_FLINE * 4, S_LONG);
  if (adr != DefaultExceptionHandler[VECNO_FLINE]) {
    mpuregs.ra[7] -= 4;
    mem_set(mpuregs.ra[7], mpuregs.pc - 2, S_LONG);
    mpuregs.ra[7] -= 2;
    mem_set(mpuregs.ra[7], mpuregs.sr, S_WORD);
    mpuregs.pc = adr;
    return false;
  }
  if (save_s == 0) SR_S_OFF();

#ifdef TRACE
  printf("trace: FEFUNC   0xFE%02X PC=%06lX\n", code, mpuregs.pc);
#endif
  switch (code) {
    case 0x00:
      mpuregs.rd[0] = Lmul(mpuregs.rd[0], mpuregs.rd[1]);
      break;
    case 0x01:
      mpuregs.rd[0] = Ldiv(mpuregs.rd[0], mpuregs.rd[1]);
      break;
    case 0x02:
      mpuregs.rd[0] = Lmod(mpuregs.rd[0], mpuregs.rd[1]);
      break;
    case 0x04:
      mpuregs.rd[0] = Umul((ULong)mpuregs.rd[0], (ULong)mpuregs.rd[1]);
      break;
    case 0x05:
      mpuregs.rd[0] = Udiv((ULong)mpuregs.rd[0], (ULong)mpuregs.rd[1]);
      break;
    case 0x06:
      mpuregs.rd[0] = Umod((ULong)mpuregs.rd[0], (ULong)mpuregs.rd[1]);
      break;
    case 0x08: /* _IMUL */
      mpuregs.rd[1] = (ULong)mpuregs.rd[0] * (ULong)mpuregs.rd[1];
      if ((Long)mpuregs.rd[1] < 0)
        mpuregs.rd[0] = -1; /* 本当は上位4バイトが入る */
      else
        mpuregs.rd[0] = 0; /* 本当は上位4バイトが入る */
      break;
    case 0x09: /* _IDIV */ /* unsigned int 除算 d0..d1 d0/d1 */
    {
      ULong d0 = mpuregs.rd[0];
      ULong d1 = mpuregs.rd[1];

      mpuregs.rd[0] = Udiv(d0, d1);
      mpuregs.rd[1] = Umod(d0, d1);
    } break;
    case 0x0C: /* _RANDOMIZE */
      if ((Long)mpuregs.rd[0] >= -32768 && (Long)mpuregs.rd[0] <= 32767)
        srand(mpuregs.rd[0] + 32768);
      break;
    case 0x0D: /* _SRAND */
      if (mpuregs.rd[0] <= 65535) srand(mpuregs.rd[0]);
      break;
    case 0x0E: /* _RAND */
      mpuregs.rd[0] = ((unsigned)(rand()) % 32768);
      break;
    case 0x10:
      mpuregs.rd[0] = Stol(mpuregs.ra[0]);
      break;
    case 0x11:
      Ltos(mpuregs.rd[0], mpuregs.ra[0]);
      break;
    case 0x12:
      mpuregs.rd[0] = FefuncStoh(&mpuregs.ra[0]);
      break;
    case 0x13:
      Htos(mpuregs.rd[0], mpuregs.ra[0]);
      break;
    case 0x15:
      Otos(mpuregs.rd[0], mpuregs.ra[0]);
      break;
    case 0x17:
      Btos(mpuregs.rd[0], mpuregs.ra[0]);
      break;
    case 0x18:
      Iusing(mpuregs.rd[0], mpuregs.rd[1], mpuregs.ra[0]);
      break;
    case 0x1A:
      Ltod(mpuregs.rd[0]);
      break;
    case 0x1B:
      mpuregs.rd[0] = Dtol(mpuregs.rd[0], mpuregs.rd[1]);
      break;
    case 0x1C:
      mpuregs.rd[0] = Ltof(mpuregs.rd[0]);
      break;
    case 0x1D:
      mpuregs.rd[0] = Ftol(mpuregs.rd[0]);
      break;
    case 0x1E:
      Ftod(mpuregs.rd[0]);
      break;
    case 0x20:
      Val(mpuregs.ra[0]);
      break;
    case 0x21:
      Using(mpuregs.rd[0], mpuregs.rd[1], mpuregs.rd[2], mpuregs.rd[3],
            mpuregs.rd[4], mpuregs.ra[0]);
      break;
    case 0x22:
      Stod(mpuregs.ra[0]);
      break;
    case 0x23:
      Dtos(mpuregs.rd[0], mpuregs.rd[1], mpuregs.ra[0]);
      break;
    case 0x25:
      FefuncFcvt(&mpuregs.rd[0], &mpuregs.rd[1], mpuregs.rd[2], mpuregs.ra[0]);
      break;
    case 0x28:
      Dtst(mpuregs.rd[0], mpuregs.rd[1]);
      break;
    case 0x29:
      Dcmp(mpuregs.rd[0], mpuregs.rd[1], mpuregs.rd[2], mpuregs.rd[3]);
      break;
    case 0x2A:
      Dneg(mpuregs.rd[0], mpuregs.rd[1]);
      break;
    case 0x2B:
      Dadd(mpuregs.rd[0], mpuregs.rd[1], mpuregs.rd[2], mpuregs.rd[3]);
      break;
    case 0x2C:
      Dsub(mpuregs.rd[0], mpuregs.rd[1], mpuregs.rd[2], mpuregs.rd[3]);
      break;
    case 0x2D:
      Dmul(mpuregs.rd[0], mpuregs.rd[1], mpuregs.rd[2], mpuregs.rd[3]);
      break;
    case 0x2E:
      Ddiv(mpuregs.rd[0], mpuregs.rd[1], mpuregs.rd[2], mpuregs.rd[3]);
      break;
    case 0x2F:
      Dmod(mpuregs.rd[0], mpuregs.rd[1], mpuregs.rd[2], mpuregs.rd[3]);
      break;
    case 0x30:
      Dabs(mpuregs.rd[0], mpuregs.rd[1]);
      break;
    case 0x33:
      Dfloor(mpuregs.rd[0], mpuregs.rd[1]);
      break;
    case 0x36:
      Sin(mpuregs.rd[0], mpuregs.rd[1]);
      break;
    case 0x37:
      Cos(mpuregs.rd[0], mpuregs.rd[1]);
      break;
    case 0x38:
      Tan(mpuregs.rd[0], mpuregs.rd[1]);
      break;
    case 0x39:
      Atan(mpuregs.rd[0], mpuregs.rd[1]);
      break;
    case 0x3A:
      Log(mpuregs.rd[0], mpuregs.rd[1]);
      break;
    case 0x3B:
      Exp(mpuregs.rd[0], mpuregs.rd[1]);
      break;
    case 0x3C:
      Sqr(mpuregs.rd[0], mpuregs.rd[1]);
      break;
    case 0x3F:
      Pow(mpuregs.rd[0], mpuregs.rd[1], mpuregs.rd[2], mpuregs.rd[3]);
      break;
    case 0x40: /* _RND */
      mpuregs.rd[0] = rand() * rand() * 4;
      mpuregs.rd[1] = rand() * rand() * 4;
      break;
    case 0x58:
      Ftst(mpuregs.rd[0]);
      break;
    case 0x5D:
      mpuregs.rd[0] = Fmul(mpuregs.rd[0], mpuregs.rd[1]);
      break;
    case 0x5E:
      mpuregs.rd[0] = Fdiv(mpuregs.rd[0], mpuregs.rd[1]);
      break;

    case 0xE0: /* __CLMUL : signed int 乗算 */
      Clmul(mpuregs.ra[7]);
      break;
    case 0xE1: /* __CLDIV : signed int 除算 */
      Cldiv(mpuregs.ra[7]);
      break;
    case 0xE2: /* __CLMOD : signed int 除算の剰余 */
      Clmod(mpuregs.ra[7]);
      break;
    case 0xE3: /* __CUMUL : unsigned int 乗算 */
      Cumul(mpuregs.ra[7]);
      break;
    case 0xE4: /* __CUDIV : unsigned int 除算 */
      Cudiv(mpuregs.ra[7]);
      break;
    case 0xE5: /* __CUMOD : unsigned int 除算の剰余 */
      Cumod(mpuregs.ra[7]);
      break;
    case 0xE6:
      Cltod(mpuregs.ra[7]);
      break;
    case 0xE7:
      Cdtol(mpuregs.ra[7]);
      break;
    case 0xEA:
      Cftod(mpuregs.ra[7]);
      break;
    case 0xEB:
      Cdtof(mpuregs.ra[7]);
      break;
    case 0xEC:
      Cdcmp(mpuregs.ra[7]);
      break;
    case 0xED:
      Cdadd(mpuregs.ra[7]);
      break;
    case 0xEE:
      Cdsub(mpuregs.ra[7]);
      break;
    case 0xEF:
      Cdmul(mpuregs.ra[7]);
      break;
    case 0xF0:
      Cddiv(mpuregs.ra[7]);
      break;
    default:
      printf("0x%X\n", code);
      err68a("未登録のFEファンクションコールを実行しました", __FILE__,
             __LINE__);
  }

  return false;
}

/*
 　機能：Fライン命令を実行する
 戻り値： true = 実行終了
         false = 実行継続
*/
bool linef(char* pc_ptr) {
  char code;

  code = *(pc_ptr++);
  mpuregs.pc += 2;

  /* DOSコールの処理 */
  if (code == (char)0xFF) return (dos_call(*pc_ptr));

  /* FLOATコールの処理 */
  if (code == (char)0xFE) return (fefunc(*pc_ptr));

  err68a("未定義のＦライン命令を実行しました", __FILE__, __LINE__);
}

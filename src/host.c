// run68x - Human68k CUI Emulator based on run68
// Copyright (C) 2026 TcbnErik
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
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifndef _WIN32
#include <unistd.h>
#endif

#ifdef USE_ICONV
#include <iconv.h>
#endif

#include "host.h"
#include "human68k.h"
#include "run68.h"

#define ROOT_SLASH_LEN 1  // "/"
#define DEFAULT_DRV_CLN "A:"

#ifdef HOST_TO_LOCALTIME_GENERIC
struct tm* ToLocaltime_generic(const time_t* timer, struct tm* result) {
  return localtime_r(timer, result);
}
#endif

#ifdef HOST_UTF8_TO_SJIS_GENERIC_ICONV
// UTF-8からShift_JISへの変換
char* Utf8ToSjis2_generic_iconv(const char* inbuf, size_t inbytes,
                                size_t* outBufSize) {
  *outBufSize = 0;

  size_t bufsize = inbytes;
  char* sjbuf = malloc(bufsize);
  if (!sjbuf) return NULL;

  // iconv()の第2引数はchar**型なのでキャストする
  char** inbuf_for_iconv = (char**)&inbuf;

  iconv_t icd = iconv_open("CP932", "UTF-8");
  char* outbuf = sjbuf;
  size_t outbytes = bufsize;
  size_t len = iconv(icd, inbuf_for_iconv, &inbytes, &outbuf, &outbytes);
  iconv_close(icd);
  if (len == (size_t)-1) {
    free(sjbuf);
    return NULL;
  }

  size_t consumedSize = bufsize - outbytes;
  char* sjbuf2 = realloc(sjbuf, consumedSize);
  if (!sjbuf2) sjbuf2 = sjbuf;

  *outBufSize = consumedSize;
  return sjbuf2;
}
#endif

#ifdef HOST_CONVERT_TO_SJIS_GENERIC_ICONV
// ホスト文字列(UTF-8)からShift_JIS文字列への変換
bool Utf8ToSjis_generic_iconv(const char* inbuf, char* outbuf,
                              size_t outbuf_size) {
  // iconv()の第2引数はchar**型なのでキャストする
  char** inbuf_for_iconv = (char**)&inbuf;

  iconv_t icd = iconv_open("CP932", "UTF-8");
  size_t inbytes = strlen(inbuf);
  size_t outbytes = outbuf_size - 1;
  size_t len = iconv(icd, inbuf_for_iconv, &inbytes, &outbuf, &outbytes);
  iconv_close(icd);
  *outbuf = '\0';
  return len != (size_t)-1;
}
#endif

#ifdef HOST_CONVERT_FROM_SJIS_GENERIC_ICONV
// Shift_JIS文字列からホスト文字列(UTF-8)への変換
bool SjisToUtf8_generic_iconv(const char* inbuf, char* outbuf,
                              size_t outbuf_size) {
  // iconv()の第2引数はchar**型なのでキャストする
  char** inbuf_for_iconv = (char**)&inbuf;

  iconv_t icd = iconv_open("UTF-8", "CP932");
  size_t inbytes = strlen(inbuf);
  size_t outbytes = outbuf_size - 1;
  size_t len = iconv(icd, inbuf_for_iconv, &inbytes, &outbuf, &outbytes);
  iconv_close(icd);
  *outbuf = '\0';
  return len != (size_t)-1;
}
#endif

#if defined(HOST_CONVERT_TO_SJIS_GENERIC) || \
    defined(HOST_CONVERT_FROM_SJIS_GENERIC)
// Shift_JIS文字列からShift_JIS文字列への無変換コピー
bool SjisToSjis_generic(const char* inbuf, char* outbuf, size_t outbuf_size) {
  size_t len = strlen(inbuf);
  if (len >= outbuf_size) return false;
  strcpy(outbuf, inbuf);
  return true;
}
#endif

// Shift_JIS文字列中のスラッシュをバックスラッシュに書き換える
static void to_backslash(char* s) {
  for (; *s; s += 1) {
    if (*s == '/') {
      *s = '\\';
    }
  }
}

// Shift_JIS文字列中のバックスラッシュをスラッシュに書き換える
static void to_slash(char* s) {
  while (*s) {
    if (*s == '\\') *s = '/';
    s += (is_mb_lead(s[0]) && s[1]) ? 2 : 1;
  }
}

static size_t getDriveNameLen(const char* path) {
  return (isalpha(path[0]) && path[1] == ':') ? 2 : 0;
}

#ifdef HOST_CANONICAL_PATHNAME_GENERIC
static void parentPath(char* buf) {
  size_t len = strlen(buf);
  if (len <= 1) return;

  buf[len - 1] = '\0';
  char* s = strrchr(buf, '/');
  if (s != NULL) s[1] = '\0';
}

static bool isPathDelimiter(char c) { return (c == '/') || (c == '\\'); }

static const char* findPathDelimiter(const char* s) {
  while (*s) {
    if (isPathDelimiter(*s)) return s;
    s += (is_mb_lead(s[0]) && s[1]) ? 2 : 1;
  }
  return NULL;
}

static const char* skipPathDelimiter(const char* s) {
  while (isPathDelimiter(*s)) s += 1;
  return s;
}

static char* absolutePath(const char* path, size_t bufsize, char* buf) {
  path = path + getDriveNameLen(path);

  if (isPathDelimiter(*path)) {
    strcpy(buf, "/");
    path = skipPathDelimiter(path);
  } else {
    if (getcwd(buf, bufsize - 1) == NULL) return NULL;
    if (strcmp(buf, "/") != 0) strcat(buf, "/");
  }

  while (*path) {
    if (strcmp(path, ".") == 0) {
      break;
    }
    if (strcmp(path, "..") == 0) {
      parentPath(buf);
      break;
    }

    if (path[0] == '.' && isPathDelimiter(path[1])) {
      path += 2;
      continue;
    }
    if (memcmp(path, "..", 2) == 0 && isPathDelimiter(path[2])) {
      path += 3;
      parentPath(buf);
      continue;
    }

    size_t buf_len = strlen(buf);
    char* write_ptr = buf + buf_len;
    const char* sep = findPathDelimiter(path);
    if (sep) {
      // パスデリミタあり
      size_t len = (size_t)(sep - path);
      if ((buf_len + len + 1) >= bufsize) return NULL;
      memcpy(write_ptr, path, len);
      strcpy(write_ptr + len, "/");
      path = skipPathDelimiter(path + len);
    } else {
      // パスデリミタなし
      size_t len = strlen(path);
      if ((buf_len + len) >= bufsize) return NULL;
      strcpy(write_ptr, path);
      break;
    }
  }

  return buf;
}

static bool canonical_pathname(const char* fullpath, Human68kPathName* hpn) {
  const char* lastSlash = strrchr(fullpath, '/');
  if (lastSlash == NULL) return false;

  const char* name = lastSlash + 1;
  size_t pathLen = name - fullpath;
  if (pathLen > HUMAN68K_DIR_MAX) return false;

  size_t nameLen = strlen(name);  // 拡張子を含む長さなので後で差し引く
  const char* ext = strrchr(name, '.');
  if (ext == NULL) ext = name + nameLen;

  size_t extLen = strlen(ext);
  nameLen -= extLen;
  if (extLen > HUMAN68K_EXT_MAX) {
    nameLen += extLen;
    extLen = 0;
  }
  if (nameLen > HUMAN68K_NAME_MAX) return false;

  const char* prefix = DEFAULT_DRV_CLN;
  const size_t prefixLen = strlen(DEFAULT_DRV_CLN);
  strcpy(hpn->path, prefix);
  strncpy(hpn->path + prefixLen, fullpath, pathLen);
  hpn->path[prefixLen + pathLen] = '\0';

  to_backslash(hpn->path);
  strcpy(hpn->name, name);

  hpn->nameLen = nameLen;
  hpn->extLen = extLen;

  return true;
}

// パス名の正規化
//   realpath()はシンボリックリンクを展開してしまうので使わない
bool CanonicalPathName_generic(const char* path, Human68kPathName* hpn) {
  char buf[PATH_MAX];

  if (!absolutePath(path, sizeof(buf), buf)) return false;
  return canonical_pathname(buf, hpn);
}
#endif

#ifdef HOST_ADD_LAST_SEPARATOR_GENERIC
// パス名の末尾にパスデリミタを追加する
void AddLastSeparator_generic(char* path) {
  size_t len = strlen(path);
  if (len == 0 || path[len - 1] != '/') strcpy(path + len, "/");
}
#endif

#ifdef HOST_PATH_IS_FILE_SPEC_GENERIC
// 文字列にパス区切り文字が含まれないか(ファイル名だけか)を調べる
//   true -> ファイル名のみ
//   false -> "/" が含まれる
bool PathIsFileSpec_generic(const char* path) {
  return strchr(path, '/') == NULL;
}
#endif

#ifdef HOST_GET_STANDARD_HOSTFILE_GENERIC
static FILE* fileno_to_fp(int fileno) {
  if (fileno == HUMAN68K_STDIN) return stdin;
  if (fileno == HUMAN68K_STDOUT) return stdout;
  if (fileno == HUMAN68K_STDERR) return stderr;
  return NULL;
}

// 標準入出力ファイルに関するFINFO構造体の環境依存メンバーを返す。
HostFileInfoMember GetStandardHostfile_generic(int fileno) {
  HostFileInfoMember hostfile = {fileno_to_fp(fileno)};
  return hostfile;
}
#endif

static int toDosError(int e, int defaultError) {
  switch (e) {
    default:
      break;

    case EEXIST:
      return DOSE_EXISTFILE;
    case EACCES:
      return DOSE_RDONLY;
    case EISDIR:
      return DOSE_ISDIR;
    case EMFILE:
    case ENFILE:
      return DOSE_MFILE;
    case ENOENT:
      return DOSE_NOENT;
    case ENOMEM:
      return DOSE_NOMEM;
    case ENOSPC:
      return DOSE_DISKFULL;
  }

  return defaultError;
}

static inline int toHostFilename(const char* fullpath, char* buf,
                                 size_t sizeofBuf) {
  const char* p = fullpath + getDriveNameLen(fullpath);
  if (!HOST_CONVERT_FROM_SJIS(p, buf, sizeofBuf)) return 0;

  to_slash(buf);
  return 1;
}

#ifdef HOST_CREATE_NEWFILE_GENERIC
// ファイルを作成する
Long CreateNewfile_generic(char* path, HostFileInfoMember* hostfile,
                           bool newfile) {
  char hostpath[HUMAN68K_PATH_MAX * 4 + 1];
  if (!toHostFilename(path, hostpath, sizeof(hostpath))) return DOSE_ILGFNAME;

  struct stat st;
  if (stat(hostpath, &st) == 0) {
    if (S_ISCHR(st.st_mode)) {
      return DOSE_ILGFNAME;  // 同名のキャラクタデバイスが存在する
    }
    if (newfile) {
      return DOSE_EXISTFILE;  // 同名のファイルが既に存在している
    }
  }

  if (newfile) {
    FILE* fp = fopen(hostpath, "rb");
    if (fp != NULL) {
      fclose(fp);
      return toDosError(errno, DOSE_ILGFNAME);
    }
  }

  FILE* fp = fopen(hostpath, "w+b");
  if (fp == NULL) return toDosError(errno, DOSE_ILGFNAME);
  hostfile->fp = fp;
  return 0;
}
#endif

#ifdef HOST_OPEN_FILE_GENERIC
Long OpenFile_generic(char* path, HostFileInfoMember* hostfile,
                      FileOpenMode mode) {
  char hostpath[HUMAN68K_PATH_MAX * 4 + 1];
  if (!toHostFilename(path, hostpath, sizeof(hostpath))) return DOSE_ILGFNAME;

  static const char mdstr[][4] = {"rb", "r+b", "r+b"};
  FILE* fp = fopen(hostpath, mdstr[mode]);
  if (fp == NULL) return toDosError(errno, DOSE_NOENT);

  // ディレクトリをオープンしてしまった可能性がある。
  struct stat st;
  if (fstat(fileno(fp), &st) == 0) {
    if (S_ISDIR(st.st_mode)) {
      fclose(fp);
      return DOSE_ISDIR;
    }
  }

  hostfile->fp = fp;
  return 0;
}
#endif

#ifdef HOST_CLOSE_FILE_GENERIC
// ファイルを閉じる
bool CloseFile_generic(FILEINFO* finfop) {
  FILE* fp = finfop->host.fp;
  if (fp == NULL) return false;

  finfop->host.fp = NULL;
  return fclose(fp) == EOF ? false : true;
}
#endif

#ifdef HOST_READ_FILE_OR_TTY_GENERIC
// 端末からの入力
static Long read_from_tty(char* buffer, ULong length) {
  ULong read_len = gets2(buffer, length);
  int crlf_len = ((length - read_len) >= 2) ? 2 : length - read_len;
  memcpy(buffer + read_len, "\r\n", crlf_len);
  return read_len + crlf_len;
}

// ファイル読み込み
Long ReadFileOrTty_generic(FILEINFO* finfop, char* buffer, ULong length) {
  if (isatty(fileno(finfop->host.fp))) return read_from_tty(buffer, length);

  return (Long)fread(buffer, 1, length, finfop->host.fp);
}
#endif

#ifdef HOST_SEEK_FILE_GENERIC
Long SeekFile_generic(FILEINFO* finfop, Long offset, FileSeekMode mode) {
  static const int seekModes[] = {SEEK_SET, SEEK_CUR, SEEK_END};

  if (fseek(finfop->host.fp, offset, seekModes[mode]) != 0)
    return DOSE_CANTSEEK;

  return ftell(finfop->host.fp);
}
#endif

#ifdef HOST_GET_FILE_ATTRIBUTE_GENERIC
// DOS _CHMOD (0xff43): ファイル属性の取得
Long GetFileAtrribute_generic(const char* path) {
  char hostpath[HUMAN68K_PATH_MAX * 4 + 1];
  if (!toHostFilename(path, hostpath, sizeof(hostpath))) return DOSE_ILGFNAME;

  struct stat st;
  if (stat(hostpath, &st) != 0) {
    return toDosError(errno, DOSE_ILGFNAME);
  }

  Long atr = 0;
  if (S_ISREG(st.st_mode)) {
    atr |= HUMAN68K_FILEATR_ARCHIVE;
  } else if (S_ISDIR(st.st_mode)) {
    atr |= HUMAN68K_FILEATR_DIRECTORY;
  } else {
    return DOSE_ILGFNAME;
  }

  if (!(st.st_mode & S_IWUSR)) atr |= HUMAN68K_FILEATR_READONLY;

  return atr;
}
#endif

#ifdef HOST_SET_FILE_ATTRIBUTE_GENERIC
// DOS _CHMOD (0xff43): ファイル属性の変更
Long SetFileAtrribute_generic(const char* path, UWord atr) {
  char hostpath[HUMAN68K_PATH_MAX * 4 + 1];
  if (!toHostFilename(path, hostpath, sizeof(hostpath))) return DOSE_ILGFNAME;

  // O_RDONLYだと読み込みできないファイルはオープンできないが、
  // Human68kでは読み込み不可になることはないので対応外とする。
  int fd = open(hostpath, O_RDONLY);
  if (fd < 0) return toDosError(errno, DOSE_ILGFNAME);

  struct stat st;
  if (fstat(fd, &st) != 0) {
    int err = errno;
    close(fd);
    return toDosError(err, DOSE_ILGFNAME);
  }
  if (!S_ISREG(st.st_mode) && !S_ISDIR(st.st_mode)) {
    close(fd);
    return DOSE_ILGFNAME;
  }

  mode_t newMode = st.st_mode;
  if (atr & HUMAN68K_FILEATR_READONLY) {
    newMode &= ~(S_IWUSR | S_IWGRP | S_IWOTH);
  } else {
    newMode |= (S_IWUSR | S_IWGRP | S_IWOTH);
  }

  if (fchmod(fd, newMode) != 0) {
    int err = errno;
    close(fd);
    return toDosError(err, DOSE_ILGFNAME);
  }
  close(fd);
  return DOSE_SUCCESS;
}
#endif

#ifdef HOST_MKDIR_GENERIC
// DOS _MKDIR (0xff39)
Long Mkdir_generic(const char* dirname) {
  char hostpath[HUMAN68K_PATH_MAX * 4 + 1];
  if (!toHostFilename(dirname, hostpath, sizeof(hostpath)))
    return DOSE_ILGFNAME;

  if (mkdir(hostpath, S_IRWXU | S_IRWXG | S_IRWXO) != 0) {
    if (errno == EEXIST) return DOSE_EXISTDIR;
    return toDosError(errno, DOSE_ILGFNAME);
  }

  return DOSE_SUCCESS;
}
#endif

#ifdef HOST_RMDIR_GENERIC
// DOS _RMDIR (0xff3a)
Long Rmdir_generic(const char* dirname) {
  char hostpath[HUMAN68K_PATH_MAX * 4 + 1];
  if (!toHostFilename(dirname, hostpath, sizeof(hostpath)))
    return DOSE_ILGFNAME;

  if (rmdir(hostpath) != 0) return toDosError(errno, DOSE_ILGFNAME);

  return DOSE_SUCCESS;
}
#endif

#ifdef HOST_CHDIR_GENERIC
// DOS _CHDIR (0xff3b) (未実装)
Long Chdir_generic(const char* dirname) {
  char hostpath[HUMAN68K_PATH_MAX * 4 + 1];
  if (!toHostFilename(dirname, hostpath, sizeof(hostpath)))
    return DOSE_ILGFNAME;

  if (chdir(hostpath) != 0) {
    if (errno == ENOENT) return DOSE_NODIR;
    return toDosError(errno, DOSE_ILGFNAME);
  }

  return DOSE_SUCCESS;
}
#endif

#ifdef HOST_CURDIR_GENERIC
// DOS _CURDIR (0xff47)
Long Curdir_generic(UWord drive, char* buffer) {
  char tempBuf[PATH_MAX];
  const char* p = getcwd(tempBuf, sizeof(tempBuf));
  if (p == NULL) {
    // Human68kのDOS _CURDIRはエラーコードとして-15しか返さないので
    // getdcwd()が失敗する理由は考慮しなくてよい。
    return DOSE_ILGDRV;
  }
  if (!HOST_CONVERT_TO_SJIS(tempBuf + ROOT_SLASH_LEN, buffer,
                            (HUMAN68K_DIR_MAX - 1) + 1)) {
    return DOSE_ILGDRV;
  }
  to_backslash(buffer);
  return 0;
}
#endif

#ifdef HOST_GET_FILEDATE_GENERIC
static Long localTmToDosDateTime(struct tm* tm) {
  // いまのところ、範囲外の日時は考慮していない
  ULong dt = ((tm->tm_year - (1980 - 1900)) << 25) | ((tm->tm_mon + 1) << 21) |
             (tm->tm_mday << 16) | (tm->tm_hour << 11) | (tm->tm_min << 5) |
             (tm->tm_sec >> 1);
  return (Long)dt;
}

// DOS _FILEDATE (0xff57, 0xff87) 取得モード
Long GetFiledate_generic(FILEINFO* finfop) {
  FILE* fp = finfop->host.fp;
  if (fp == NULL) return DOSE_BADF;

  struct stat st;
  if (fstat(fileno(fp), &st) != 0) return toDosError(errno, DOSE_ILGARG);
  // キャラクタデバイスなら常に0を返す
  if (S_ISCHR(st.st_mode) || S_ISBLK(st.st_mode)) return 0;

  struct tm localtm;
  localtime_r(&st.st_mtime, &localtm);

  return localTmToDosDateTime(&localtm);
}
#endif

#ifdef HOST_SET_FILEDATE_GENERIC
static struct tm dosDateTimeToLocalTm(ULong dt) {
  struct tm tm = {0};

  tm.tm_year = ((dt >> 25) & 0x7f) + (1980 - 1900);
  tm.tm_mon = ((dt >> 21) & 0x0f) - 1;
  tm.tm_mday = (dt >> 16) & 0x1f;
  tm.tm_hour = (dt >> 11) & 0x1f;
  tm.tm_min = (dt >> 5) & 0x3f;
  tm.tm_sec = (dt & 0x1f) << 1;

  return tm;
}

// DOS _FILEDATE (0xff57, 0xff87) 設定モード
Long SetFiledate_generic(FILEINFO* finfop, ULong dt) {
  FILE* fp = finfop->host.fp;
  if (fp == NULL) return DOSE_BADF;

  struct stat st;
  if (fstat(fileno(fp), &st) != 0) return toDosError(errno, DOSE_ILGARG);
  // キャラクタデバイスなら設定せず、常に0を返す
  if (S_ISCHR(st.st_mode) || S_ISBLK(st.st_mode)) return DOSE_SUCCESS;

  struct tm localtm = dosDateTimeToLocalTm(dt);
  time_t t = mktime(&localtm);
  if (t == (time_t)-1) return DOSE_ILGARG;

  struct timespec times[2];
  times[0].tv_sec = t;  // アクセス時刻
  times[0].tv_nsec = 0;
  times[1].tv_sec = t;  // 変更時刻
  times[1].tv_nsec = 0;

  if (futimens(fileno(fp), times) != 0) return toDosError(errno, DOSE_ILGARG);

  return DOSE_SUCCESS;
}
#endif

#ifdef HOST_IOCS_ONTIME_GENERIC
// IOCS _ONTIME (0x7f)
RegPair IocsOntime_generic(void) {
  const int SECS_PER_DAY = 24 * 60 * 60;  // 1日の秒数
  const int CS_PER_SEC = 100;             // 1秒 = 100センチ秒

  struct timespec ts;
  if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return (RegPair){0, 0};

  // 経過日数
  ULong days = ts.tv_sec / SECS_PER_DAY;

  // 1日未満の残り秒数を100分の1秒単位に変換
  ULong csInDay = (ts.tv_sec % SECS_PER_DAY) * CS_PER_SEC;

  // ナノ秒を100分の1秒単位に変換して加算
  csInDay += ts.tv_nsec / 10000000L;

  return (RegPair){csInDay, days & 0xffff};
}
#endif

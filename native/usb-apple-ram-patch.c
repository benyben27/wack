/*
 * Temporary in-memory patch for the Topway Android 6 USB Apple filter.
 * Freestanding ARM Linux binary: no libc, Frida, Magisk module, or disk write.
 *
 * Target instruction sequence in services.odex (Thumb):
 *   40 f2 ac 56    movw r6, #0x05ac
 *   b2 45          cmp  sl, r6
 *   3e d0          beq  <skip UsbDevice construction>
 *
 * Changing the complete MOVW to 47 f2 d8 36 changes the filtered VID to
 * 0x73d8 (Progeny Dental). PTRACE_POKEDATA performs aligned code-word writes
 * and the kernel handles instruction-cache coherency. Rebooting restores the
 * original code.
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef int s32;
typedef unsigned long usize;

#define SYS_exit 1
#define SYS_read 3
#define SYS_write 4
#define SYS_open 5
#define SYS_close 6
#define SYS_ptrace 26
#define SYS_wait4 114
#define SYS_process_vm_readv 376

#define PTRACE_PEEKDATA 2
#define PTRACE_POKEDATA 5
#define PTRACE_ATTACH 16
#define PTRACE_DETACH 17

#define MAPS_CAP 65536
#define CODE_CAP (16 * 1024 * 1024)
#define MAX_EXEC_MAPS 4

static u8 maps_buf[MAPS_CAP];
static u8 code_buf[CODE_CAP];

struct iovec_local {
  void *base;
  u32 len;
};

struct exec_map {
  u32 start;
  u32 end;
  u32 file_offset;
};

static const u8 original_sig[8] = {
  0x40, 0xf2, 0xac, 0x56, 0xb2, 0x45, 0x3e, 0xd0
};
static const u8 patched_sig[8] = {
  0x47, 0xf2, 0xd8, 0x36, 0xb2, 0x45, 0x3e, 0xd0
};
static const char oat_path[] = "/system/framework/oat/arm/services.odex";

static long syscall6(long number, long a0, long a1, long a2, long a3,
                     long a4, long a5) {
  register long r0 __asm__("r0") = a0;
  register long r1 __asm__("r1") = a1;
  register long r2 __asm__("r2") = a2;
  register long r3 __asm__("r3") = a3;
  register long r4 __asm__("r4") = a4;
  register long r5 __asm__("r5") = a5;
  register long r7 __asm__("r7") = number;
  __asm__ volatile("svc #0"
                   : "+r"(r0)
                   : "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5),
                     "r"(r7)
                   : "memory", "cc");
  return r0;
}

static long syscall4(long number, long a0, long a1, long a2, long a3) {
  return syscall6(number, a0, a1, a2, a3, 0, 0);
}

static u32 cstrlen(const char *s) {
  u32 n = 0;
  while (s[n]) n++;
  return n;
}

static void prints(const char *s) {
  syscall6(SYS_write, 1, (long)s, cstrlen(s), 0, 0, 0);
}

static void print_hex(u32 value) {
  static const char digits[] = "0123456789abcdef";
  char out[11];
  int i;
  out[0] = '0';
  out[1] = 'x';
  for (i = 0; i < 8; i++) {
    u32 shift = (7 - i) * 4;
    out[2 + i] = digits[(value >> shift) & 15];
  }
  out[10] = 0;
  prints(out);
}

static int streq(const char *a, const char *b) {
  u32 i = 0;
  while (a[i] && b[i] && a[i] == b[i]) i++;
  return a[i] == b[i];
}

static int contains(const u8 *buf, u32 len, const char *needle) {
  u32 n = cstrlen(needle);
  u32 i, j;
  if (n > len) return 0;
  for (i = 0; i + n <= len; i++) {
    for (j = 0; j < n && buf[i + j] == (u8)needle[j]; j++) {}
    if (j == n) return 1;
  }
  return 0;
}

static u32 parse_hex(const u8 **cursor, const u8 *end) {
  const u8 *p = *cursor;
  u32 value = 0;
  while (p < end) {
    u32 digit;
    if (*p >= '0' && *p <= '9') digit = *p - '0';
    else if (*p >= 'a' && *p <= 'f') digit = *p - 'a' + 10;
    else if (*p >= 'A' && *p <= 'F') digit = *p - 'A' + 10;
    else break;
    value = (value << 4) | digit;
    p++;
  }
  *cursor = p;
  return value;
}

static u32 parse_dec(const char *s, int *ok) {
  u32 value = 0;
  u32 i = 0;
  *ok = 0;
  if (!s[0]) return 0;
  while (s[i]) {
    if (s[i] < '0' || s[i] > '9') return 0;
    value = value * 10 + (s[i] - '0');
    i++;
  }
  *ok = 1;
  return value;
}

static int make_proc_path(s32 pid, char *out, u32 out_cap) {
  static const char prefix[] = "/proc/";
  static const char suffix[] = "/maps";
  char reversed[12];
  u32 n = 0, digits = 0, i, value = (u32)pid;
  if (value == 0) return 0;
  while (value) {
    /* Decimal conversion without a compiler runtime division helper. */
    u32 quotient = 0;
    u32 remainder = value;
    while (remainder >= 10) {
      remainder -= 10;
      quotient++;
    }
    reversed[digits++] = (char)('0' + remainder);
    value = quotient;
  }
  n = sizeof(prefix) - 1;
  if (n + digits + sizeof(suffix) > out_cap) return 0;
  for (i = 0; i < sizeof(prefix) - 1; i++) out[i] = prefix[i];
  while (digits) out[n++] = reversed[--digits];
  for (i = 0; i < sizeof(suffix); i++) out[n + i] = suffix[i];
  return 1;
}

static long remote_read(s32 pid, u32 address, u32 length) {
  struct iovec_local local;
  struct iovec_local remote;
  local.base = code_buf;
  local.len = length;
  remote.base = (void *)address;
  remote.len = length;
  return syscall6(SYS_process_vm_readv, pid, (long)&local, 1,
                  (long)&remote, 1, 0);
}

static u32 find_maps(s32 pid, struct exec_map *maps, u32 max_maps) {
  char path[64];
  long fd, count;
  u32 found = 0;
  u32 pos;
  long chunk;
  if (!make_proc_path(pid, path, sizeof(path))) return 0;
  fd = syscall6(SYS_open, (long)path, 0, 0, 0, 0, 0);
  if (fd < 0) return 0;
  count = 0;
  /* procfs maps is a pseudo-file: one read may return only the first page. */
  while (count < MAPS_CAP - 1) {
    chunk = syscall6(SYS_read, fd, (long)(maps_buf + count),
                     MAPS_CAP - 1 - count, 0, 0, 0);
    if (chunk < 0) {
      syscall6(SYS_close, fd, 0, 0, 0, 0, 0);
      return 0;
    }
    if (chunk == 0) break;
    count += chunk;
  }
  syscall6(SYS_close, fd, 0, 0, 0, 0, 0);
  if (count <= 0) return 0;
  maps_buf[count] = 0;

  pos = 0;
  while (pos < (u32)count && found < max_maps) {
    u32 line_end = pos;
    const u8 *p, *end;
    u32 start, finish, offset;
    while (line_end < (u32)count && maps_buf[line_end] != '\n') line_end++;
    if (contains(maps_buf + pos, line_end - pos, oat_path)) {
      p = maps_buf + pos;
      end = maps_buf + line_end;
      start = parse_hex(&p, end);
      if (p < end && *p == '-') p++;
      finish = parse_hex(&p, end);
      if (p + 6 < end && *p == ' ' && p[1] == 'r' && p[3] == 'x' &&
          p[4] == 'p') {
        p += 6; /* Skip " r-xp " and land on the file offset. */
        offset = parse_hex(&p, end);
        maps[found].start = start;
        maps[found].end = finish;
        maps[found].file_offset = offset;
        found++;
      }
    }
    pos = line_end + 1;
  }
  return found;
}

static int sig_at(u32 offset, const u8 sig[8]) {
  u32 i;
  for (i = 0; i < 8; i++) {
    if (code_buf[offset + i] != sig[i]) return 0;
  }
  return 1;
}

static int ptrace_peek_word(s32 pid, u32 address, u32 *out) {
  /* ARM/Linux ptrace returns status and writes the word through data. */
  *out = 0;
  return syscall4(SYS_ptrace, PTRACE_PEEKDATA, pid, address, (long)out) == 0;
}

int patch_main(int argc, char **argv) {
  struct exec_map maps[MAX_EXEC_MAPS];
  s32 pid;
  u32 map_count, i, original_count = 0, patched_count = 0;
  u32 original_addr = 0, patched_addr = 0;
  int ok, restore = 0, scan_only = 0;
  u32 wanted_addr, aligned, word_offset, word_count, j;
  u32 old_word0 = 0, old_word1 = 0, new_word0, new_word1, verify_word;
  const u8 *expected_insn, *replacement_insn;
  u8 current_insn[4];
  long result;
  int attached = 0, wrote0 = 0, wrote1 = 0;

  if (argc < 2 || argc > 3) {
    prints("usage: usb-apple-ram-patch PID [scan|restore]\n");
    return 2;
  }
  pid = (s32)parse_dec(argv[1], &ok);
  if (!ok || pid <= 0) {
    prints("error: PID must be a positive decimal integer\n");
    return 2;
  }
  if (argc == 3) {
    if (streq(argv[2], "restore")) restore = 1;
    else if (streq(argv[2], "scan")) scan_only = 1;
    else {
      prints("error: second argument must be scan or restore\n");
      return 2;
    }
  }

  map_count = find_maps(pid, maps, MAX_EXEC_MAPS);
  if (!map_count) {
    prints("error: executable services.odex mapping not found; check PID/root\n");
    return 1;
  }

  for (i = 0; i < map_count; i++) {
    u32 length = maps[i].end - maps[i].start;
    u32 off;
    if (!length || length > CODE_CAP) {
      prints("error: unexpected executable mapping size\n");
      return 1;
    }
    result = remote_read(pid, maps[i].start, length);
    if (result != (long)length) {
      prints("error: process_vm_readv failed: ");
      print_hex((u32)result);
      prints("\n");
      return 1;
    }
    for (off = 0; off + 8 <= length; off += 2) {
      if (sig_at(off, original_sig)) {
        original_count++;
        original_addr = maps[i].start + off;
      }
      if (sig_at(off, patched_sig)) {
        patched_count++;
        patched_addr = maps[i].start + off;
      }
    }
  }

  prints("original signature count: ");
  print_hex(original_count);
  prints("; patched signature count: ");
  print_hex(patched_count);
  prints("\n");
  if (original_addr) {
    prints("original candidate: ");
    print_hex(original_addr);
    prints("\n");
  }
  if (patched_addr) {
    prints("patched candidate: ");
    print_hex(patched_addr);
    prints("\n");
  }

  if (scan_only) {
    if ((original_count == 1 && patched_count == 0) ||
        (original_count == 0 && patched_count == 1)) return 0;
    return 1;
  }

  if (restore) {
    if (original_count != 0 || patched_count != 1) {
      prints("error: no unique patched signature; refusing to restore\n");
      return 1;
    }
    wanted_addr = patched_addr;
    expected_insn = patched_sig;
    replacement_insn = original_sig;
  } else {
    if (original_count == 0 && patched_count == 1) {
      prints("already patched; nothing to do\n");
      return 0;
    }
    if (original_count != 1 || patched_count != 0) {
      prints("error: no unique exact UsbHostManager signature; no write made\n");
      prints("the live OAT differs; do not select another 0x05ac occurrence\n");
      return 1;
    }
    wanted_addr = original_addr;
    expected_insn = original_sig;
    replacement_insn = patched_sig;
  }

  /* A Thumb MOVW is four bytes and may straddle two aligned code words. */
  aligned = wanted_addr & ~3u;
  word_offset = wanted_addr & 3u;
  if (word_offset != 0 && word_offset != 2) {
    prints("error: instruction is not halfword aligned\n");
    return 1;
  }
  word_count = word_offset == 0 ? 1 : 2;

  result = syscall4(SYS_ptrace, PTRACE_ATTACH, pid, 0, 0);
  if (result < 0) {
    prints("error: PTRACE_ATTACH failed: ");
    print_hex((u32)result);
    prints("\n");
    return 1;
  }
  attached = 1;
  {
    s32 status = 0;
    result = syscall4(SYS_wait4, pid, (long)&status, 0, 0);
    if (result < 0) {
      prints("error: wait4 after attach failed\n");
      goto detach_fail;
    }
  }

  if (!ptrace_peek_word(pid, aligned, &old_word0)) {
    prints("error: PTRACE_PEEKDATA failed for first word\n");
    goto detach_fail;
  }
  if (word_count == 2 && !ptrace_peek_word(pid, aligned + 4, &old_word1)) {
    prints("error: PTRACE_PEEKDATA failed for second word\n");
    goto detach_fail;
  }

  /* Verify all four MOVW bytes again after stopping the process thread. */
  for (j = 0; j < 4; j++) {
    u32 address = wanted_addr + j;
    u32 shift = (address & 3u) * 8;
    u32 word = address < aligned + 4 ? old_word0 : old_word1;
    current_insn[j] = (word >> shift) & 0xff;
    if (current_insn[j] != expected_insn[j]) {
      prints("error: live MOVW changed after scan; no write made\n");
      goto detach_fail;
    }
  }

  new_word0 = old_word0;
  new_word1 = old_word1;
  for (j = 0; j < 4; j++) {
    u32 address = wanted_addr + j;
    u32 shift = (address & 3u) * 8;
    if (address < aligned + 4) {
      new_word0 = (new_word0 & ~(0xffu << shift)) |
                  ((u32)replacement_insn[j] << shift);
    } else {
      new_word1 = (new_word1 & ~(0xffu << shift)) |
                  ((u32)replacement_insn[j] << shift);
    }
  }

  result = syscall4(SYS_ptrace, PTRACE_POKEDATA, pid, aligned, new_word0);
  if (result < 0) {
    prints("error: first PTRACE_POKEDATA failed; no confirmed write\n");
    goto detach_fail;
  }
  wrote0 = 1;

  if (word_count == 2) {
    result = syscall4(SYS_ptrace, PTRACE_POKEDATA, pid, aligned + 4,
                      new_word1);
    if (result < 0) {
      prints("error: second PTRACE_POKEDATA failed; rolling back first\n");
      syscall4(SYS_ptrace, PTRACE_POKEDATA, pid, aligned, old_word0);
      wrote0 = 0;
      goto detach_fail;
    }
    wrote1 = 1;
  }

  if (!ptrace_peek_word(pid, aligned, &verify_word) ||
      verify_word != new_word0) {
    prints("error: first-word verification failed; rolling back\n");
    if (wrote1) syscall4(SYS_ptrace, PTRACE_POKEDATA, pid, aligned + 4,
                         old_word1);
    if (wrote0) syscall4(SYS_ptrace, PTRACE_POKEDATA, pid, aligned, old_word0);
    goto detach_fail;
  }
  if (word_count == 2) {
    if (!ptrace_peek_word(pid, aligned + 4, &verify_word) ||
        verify_word != new_word1) {
      prints("error: second-word verification failed; rolling back\n");
      if (wrote1) syscall4(SYS_ptrace, PTRACE_POKEDATA, pid, aligned + 4,
                           old_word1);
      if (wrote0) syscall4(SYS_ptrace, PTRACE_POKEDATA, pid, aligned, old_word0);
      goto detach_fail;
    }
  }

  syscall4(SYS_ptrace, PTRACE_DETACH, pid, 0, 0);
  attached = 0;
  prints(restore ? "restored MOVW at " : "patched MOVW at ");
  print_hex(wanted_addr);
  prints("; word0 ");
  print_hex(old_word0);
  prints(" -> ");
  print_hex(new_word0);
  prints("\n");
  if (word_count == 2) {
    prints("word1 ");
    print_hex(old_word1);
    prints(" -> ");
    print_hex(new_word1);
    prints("\n");
  }
  prints(restore ? "Apple VID filter restored to 0x05ac\n"
                 : "Apple filter now checks Progeny Dental VID 0x73d8\n");
  prints("reconnect the iPhone; rebooting also restores the on-disk code\n");
  return 0;

detach_fail:
  if (attached) syscall4(SYS_ptrace, PTRACE_DETACH, pid, 0, 0);
  return 1;
}

__asm__(
  ".section .text._start,\"ax\",%progbits\n"
  ".global _start\n"
  ".type _start,%function\n"
  ".thumb\n"
  "_start:\n"
  "  ldr r0, [sp]\n"
  "  add r1, sp, #4\n"
  "  bl patch_main\n"
  "  mov r7, #1\n"
  "  svc #0\n"
);

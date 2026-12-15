/*
 * rootd.c — tiny local root command daemon/client for ARMv7 Android.
 *
 * Start once from a root shell:  ./rootd --daemon
 * From any later local shell:    ./rootd id
 *                                ./rootd pm list packages
 * Stop the daemon:               ./rootd --stop
 *
 * The daemon inherits root from the process that launched it. Clients connect
 * to the abstract Unix socket "rootd" and receive command output + exit status.
 * No libc, network listener, setuid files, or /system changes are used.
 */

typedef unsigned char u8;
typedef unsigned int u32;
typedef int s32;

#define AF_UNIX 1
#define SOCK_STREAM 1
#define SHUT_WR 1
#define SHUT_RDWR 2

#define SYS_exit 1
#define SYS_read 3
#define SYS_write 4
#define SYS_open 5
#define SYS_close 6
#define SYS_execve 11
#define SYS_fork 2
#define SYS_dup2 63
#define SYS_wait4 114
#define SYS_setsid 157
#define SYS_socket 281
#define SYS_bind 282
#define SYS_connect 283
#define SYS_listen 284
#define SYS_accept 285
#define SYS_shutdown 293
#define SYS_exit_group 248

#define CMD_CAP 65536
#define IO_CAP 4096

static const char socket_name[] = "rootd";
static const char stop_command[] = "__ROOTD_STOP__";
static char command_buf[CMD_CAP + 1];

struct sockaddr_un {
  unsigned short family;
  char path[108];
};

static long sc1(long n, long a) {
  register long r7 __asm__("r7") = n;
  register long r0 __asm__("r0") = a;
  __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7) : "memory");
  return r0;
}

static long sc2(long n, long a, long b) {
  register long r7 __asm__("r7") = n;
  register long r0 __asm__("r0") = a;
  register long r1 __asm__("r1") = b;
  __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r7) : "memory");
  return r0;
}

static long sc3(long n, long a, long b, long c) {
  register long r7 __asm__("r7") = n;
  register long r0 __asm__("r0") = a;
  register long r1 __asm__("r1") = b;
  register long r2 __asm__("r2") = c;
  __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
  return r0;
}

static long sc4(long n, long a, long b, long c, long d) {
  register long r7 __asm__("r7") = n;
  register long r0 __asm__("r0") = a;
  register long r1 __asm__("r1") = b;
  register long r2 __asm__("r2") = c;
  register long r3 __asm__("r3") = d;
  __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3), "r"(r7) : "memory");
  return r0;
}

static u32 slen(const char *s) {
  u32 n = 0;
  while (s[n]) n++;
  return n;
}

static int write_all(int fd, const void *data, long len) {
  const u8 *p = (const u8 *)data;
  while (len > 0) {
    long n = sc3(SYS_write, fd, (long)p, len);
    if (n <= 0) return -1;
    p += n;
    len -= n;
  }
  return 0;
}

static void prints(const char *s) {
  write_all(1, s, slen(s));
}

static int str_eq(const char *a, const char *b) {
  u32 i = 0;
  while (a[i] && b[i] && a[i] == b[i]) i++;
  return a[i] == b[i];
}

static int make_socket(void) {
  return (int)sc3(SYS_socket, AF_UNIX, SOCK_STREAM, 0);
}

static void set_name(struct sockaddr_un *sa) {
  u32 i;
  sa->family = AF_UNIX;
  sa->path[0] = 0;
  for (i = 0; i < sizeof(socket_name) - 1; i++) sa->path[1 + i] = socket_name[i];
}

static int connect_daemon(void) {
  struct sockaddr_un sa;
  int fd = make_socket();
  if (fd < 0) return -1;
  set_name(&sa);
  if (sc3(SYS_connect, fd, (long)&sa, 2 + sizeof(socket_name)) < 0) {
    sc1(SYS_close, fd);
    return -1;
  }
  return fd;
}

static int send_string(int fd, const char *s) {
  if (write_all(fd, s, slen(s)) < 0) return -1;
  sc3(SYS_shutdown, fd, SHUT_WR, 0);
  return 0;
}

/* Client: preserve the final four bytes as the exit-status trailer. */
static u32 receive_result(int fd) {
  u8 buf[IO_CAP];
  u8 tail[4];
  u32 tail_len = 0;
  u32 result = 0x7fffffff;
  for (;;) {
    long n = sc3(SYS_read, fd, (long)buf, IO_CAP);
    if (n < 0) return 0x7fffffff;
    if (n == 0) break;
    {
      u32 total = tail_len + (u32)n;
      u32 i;
      if (total <= 4) {
        for (i = 0; i < (u32)n; i++) tail[tail_len + i] = buf[i];
        tail_len = total;
        continue;
      }
      {
        u32 output = total - 4;
        u32 from_tail = output < tail_len ? output : tail_len;
        if (from_tail && write_all(1, tail, from_tail) < 0) return 0x7fffffff;
        if (output > from_tail) {
          u32 from_buf = output - from_tail;
          if (write_all(1, buf, from_buf) < 0) return 0x7fffffff;
        }
      }
      for (i = 0; i < 4; i++) {
        u32 index = total - 4 + i;
        tail[i] = index < tail_len ? tail[index] : buf[index - tail_len];
      }
      tail_len = 4;
    }
  }
  if (tail_len == 4) {
    result = (u32)tail[0] | ((u32)tail[1] << 8) |
             ((u32)tail[2] << 16) | ((u32)tail[3] << 24);
  }
  return result;
}

static void child_exec(int client) {
  char *args[4];
  sc1(SYS_close, 0);
  sc2(SYS_dup2, client, 0);
  sc2(SYS_dup2, client, 1);
  sc2(SYS_dup2, client, 2);
  sc1(SYS_close, client);
  args[0] = "/system/bin/sh";
  args[1] = "-c";
  args[2] = command_buf;
  args[3] = 0;
  sc3(SYS_execve, (long)args[0], (long)args, 0);
  /* Host-side QEMU test fallback; Android always has /system/bin/sh. */
  args[0] = "/bin/sh";
  sc3(SYS_execve, (long)args[0], (long)args, 0);
  sc1(SYS_exit, 127);
}

static int serve(void) {
  struct sockaddr_un sa;
  int listener = make_socket();
  if (listener < 0) return 1;
  set_name(&sa);
  if (sc3(SYS_bind, listener, (long)&sa, 2 + sizeof(socket_name)) < 0) return 2;
  if (sc3(SYS_listen, listener, 8, 0) < 0) return 3;

  for (;;) {
    int client = sc3(SYS_accept, listener, 0, 0);
    long len = 0;
    if (client < 0) continue;
    while (len < CMD_CAP) {
      long n = sc3(SYS_read, client, (long)(command_buf + len), CMD_CAP - len);
      if (n < 0) { len = -1; break; }
      if (n == 0) break;
      len += n;
    }
    if (len < 0) {
      sc1(SYS_close, client);
      continue;
    }
    command_buf[len] = 0;
    if (len == 0) {
      sc1(SYS_close, client);
      continue;
    }
    if (str_eq(command_buf, stop_command)) {
      u32 status = 0;
      write_all(client, &status, 4);
      sc1(SYS_close, client);
      sc1(SYS_close, listener);
      return 0;
    }
    {
      long pid = sc1(SYS_fork, 0);
      if (pid == 0) {
        sc1(SYS_close, listener);
        child_exec(client);
      }
      if (pid > 0) {
        u32 status = 0;
        sc4(SYS_wait4, pid, (long)&status, 0, 0);
        write_all(client, &status, 4);
        sc3(SYS_shutdown, client, SHUT_RDWR, 0);
      }
    }
    sc1(SYS_close, client);
  }
}

static int start_daemon(void) {
  int probe = connect_daemon();
  if (probe >= 0) {
    sc1(SYS_close, probe);
    prints("rootd: already running\n");
    return 0;
  }
  {
    long pid = sc1(SYS_fork, 0);
    if (pid < 0) {
      prints("rootd: fork failed\n");
      return 1;
    }
    if (pid > 0) {
      prints("rootd: started\n");
      return 0;
    }
  }
  sc1(SYS_setsid, 0);
  {
    int fd = (int)sc4(SYS_open, (long)"/dev/null", 2, 0, 0);
    if (fd >= 0) {
      sc2(SYS_dup2, fd, 0);
      sc2(SYS_dup2, fd, 1);
      sc2(SYS_dup2, fd, 2);
      if (fd > 2) sc1(SYS_close, fd);
    }
  }
  return serve();
}

static int run_command(const char *command) {
  int fd = connect_daemon();
  u32 result;
  if (fd < 0) {
    prints("rootd: daemon is not running\n");
    return 127;
  }
  if (send_string(fd, command) < 0) {
    sc1(SYS_close, fd);
    return 127;
  }
  result = receive_result(fd);
  sc1(SYS_close, fd);
  return (int)(result & 0xff);
}

int rootd_main(int argc, char **argv) {
  static char joined[CMD_CAP + 1];
  u32 used = 0;
  int i;

  if (argc == 2 && str_eq(argv[1], "--daemon")) return start_daemon();
  if (argc == 2 && str_eq(argv[1], "--stop")) return run_command(stop_command);
  if (argc < 2) {
    prints("usage: rootd --daemon | --stop | command [args...]\n");
    return 2;
  }

  for (i = 1; i < argc; i++) {
    u32 len = slen(argv[i]);
    if (used + len + 1 > CMD_CAP) {
      prints("rootd: command too long\n");
      return 2;
    }
    if (i > 1) joined[used++] = ' ';
    for (u32 j = 0; j < len; j++) joined[used++] = argv[i][j];
  }
  joined[used] = 0;
  return run_command(joined);
}

__asm__(
  ".section .text._start,\"ax\",%progbits\n"
  ".global _start\n"
  ".type _start,%function\n"
  ".thumb\n"
  "_start:\n"
  "  ldr r0, [sp]\n"
  "  add r1, sp, #4\n"
  "  bl rootd_main\n"
  "  mov r7, #248\n"
  "  svc #0\n"
);

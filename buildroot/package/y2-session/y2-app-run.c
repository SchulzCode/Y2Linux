/* y2-app-run: starts an app with nothing but what it was given (docs/design/app-isolation.md).
 *
 *   y2-app-run USER GROUPS NETWORK PROGRAM [ARGUMENT…]
 *
 * USER is the app's own user (20000-20999), GROUPS its device groups ("30001,30002"), NETWORK 0 or 1.
 * The session daemon starts it as root in the app's folder; the same process then becomes the app:
 * limits, no capabilities, its user, no new privileges, a system call filter, exec. Any step that
 * fails ends it with 126: an app never runs with less protection than this.
 * SPDX-License-Identifier: GPL-2.0-only */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#define USER_FIRST 20000
#define USER_LAST 20999
#define GROUP_FIRST 30001
#define GROUP_LAST 30009
#define GROUPS_MAX 8
#define REFUSED 126

#if defined(__arm__)
#define ARCH AUDIT_ARCH_ARM
#elif defined(__x86_64__)          /* the host tests */
#define ARCH AUDIT_ARCH_X86_64
#elif defined(__aarch64__)
#define ARCH AUDIT_ARCH_AARCH64
#else
#error "no system call filter for this machine"
#endif
#if __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "the filter reads the low half of an argument"
#endif

static void must(int failed, const char *step) {
    if (!failed) return;
    fprintf(stderr, "y2-app-run: %s: %s\n", step, strerror(errno));
    exit(REFUSED);
}

static long number(const char *text, long first, long last) {
    char *end;
    errno = 0;
    long value = strtol(text, &end, 10);
    if (end == text || *end || errno || value < first || value > last) {
        errno = EINVAL;
        must(1, text);
    }
    return value;
}

static void limit(int what, rlim_t most) {
    struct rlimit wanted = {most, most};
    must(setrlimit(what, &wanted), "setrlimit");
}

/* One crowded or greedy app must not take the player with it. */
static void limits(void) {
    limit(RLIMIT_CORE, 0);
    limit(RLIMIT_NPROC, 64);
    limit(RLIMIT_NOFILE, 512);
    limit(RLIMIT_DATA, 512ul << 20);
    limit(RLIMIT_FSIZE, 256ul << 20);
    limit(RLIMIT_MEMLOCK, 1ul << 20);
    limit(RLIMIT_MSGQUEUE, 0);
    limit(RLIMIT_RTPRIO, 0);
    limit(RLIMIT_NICE, 0);
    /* Out of memory, the app goes first. */
    int fd = open("/proc/self/oom_score_adj", O_WRONLY | O_CLOEXEC);
    must(fd < 0 || write(fd, "1000", 4) != 4, "oom_score_adj");
    close(fd);
}

#define LOAD(field) BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, field))
#define SAME(value, yes, no) BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, (value), (yes), (no))
#define RETURN(what) BPF_STMT(BPF_RET | BPF_K, (what))
#define DENY(error) RETURN(SECCOMP_RET_ERRNO | (error))
/* `call` is refused whatever its arguments. */
#define NEVER(call) SAME(__NR_##call, 0, 1), DENY(EPERM)
#define IOCTL(type, nr) ((unsigned)(type) << 8 | (nr))

static void filter(int network) {
    struct sock_filter program[] = {
        LOAD(arch), SAME(ARCH, 1, 0), RETURN(SECCOMP_RET_KILL_PROCESS),
        LOAD(nr),
#ifdef __x86_64__
        BPF_JUMP(BPF_JMP | BPF_JSET | BPF_K, 0x40000000, 0, 1), RETURN(SECCOMP_RET_KILL_PROCESS),
#endif
        /* Most of these need a capability it has not got: the kernel code behind them stays shut too. */
        NEVER(ptrace), NEVER(process_vm_readv), NEVER(process_vm_writev), NEVER(perf_event_open),
        NEVER(add_key), NEVER(request_key), NEVER(keyctl), NEVER(bpf), NEVER(userfaultfd),
        NEVER(io_uring_setup), NEVER(io_uring_enter), NEVER(io_uring_register),
        NEVER(mount), NEVER(umount2), NEVER(pivot_root), NEVER(chroot), NEVER(unshare), NEVER(setns),
        NEVER(open_tree), NEVER(move_mount), NEVER(fsopen), NEVER(fsmount), NEVER(fsconfig), NEVER(fspick),
        NEVER(open_by_handle_at), NEVER(name_to_handle_at), NEVER(fanotify_init), NEVER(quotactl),
        NEVER(init_module), NEVER(finit_module), NEVER(delete_module), NEVER(kexec_load), NEVER(reboot),
        NEVER(swapon), NEVER(swapoff), NEVER(acct), NEVER(syslog), NEVER(settimeofday), NEVER(clock_settime),
        NEVER(clock_adjtime), NEVER(adjtimex), NEVER(sethostname), NEVER(setdomainname), NEVER(vhangup),
#ifdef __NR_clock_settime64
        NEVER(clock_settime64), NEVER(clock_adjtime64),
#endif

        SAME(__NR_socket, 0, 7),
        LOAD(args[0]), SAME(AF_UNIX, 4, 0),
        SAME(network ? AF_INET : AF_UNIX, 3, 0), SAME(network ? AF_INET6 : AF_UNIX, 2, 0),
        SAME(network ? AF_NETLINK : AF_UNIX, 1, 0),     /* getaddrinfo asks which addresses there are */
        DENY(EACCES), RETURN(SECCOMP_RET_ALLOW),

        SAME(__NR_ioctl, 1, 0), RETURN(SECCOMP_RET_ALLOW),
        /* By type and number: the size in the request differs between machines. */
        LOAD(args[1]), BPF_STMT(BPF_ALU | BPF_AND | BPF_K, 0xffff),
        /* Buttons: holding Back must reach the player (EVIOCGRAB, EVIOCREVOKE), and keys keep their
         * meaning for whoever comes next (EVIOCSKEYCODE, EVIOCSREP, EVIOCSABS). */
        SAME(IOCTL('E', 0x90), 17, 0), SAME(IOCTL('E', 0x91), 16, 0),
        SAME(IOCTL('E', 0x04), 15, 0), SAME(IOCTL('E', 0x03), 14, 0),
        BPF_JUMP(BPF_JMP | BPF_JGE | BPF_K, IOCTL('E', 0xc0), 0, 1),
        BPF_JUMP(BPF_JMP | BPF_JGE | BPF_K, IOCTL('F', 0), 0, 12),
        /* The mixer is the session's: writing, locking, adding, replacing and removing controls. */
        SAME(IOCTL('U', 0x13), 11, 0), SAME(IOCTL('U', 0x14), 10, 0), SAME(IOCTL('U', 0x15), 9, 0),
        SAME(IOCTL('U', 0x17), 8, 0), SAME(IOCTL('U', 0x18), 7, 0), SAME(IOCTL('U', 0x19), 6, 0),
        SAME(IOCTL('U', 0x1b), 5, 0), SAME(IOCTL('U', 0x1c), 4, 0), SAME(IOCTL('U', 0xd0), 3, 0),
        /* A terminal: TIOCSTI, TIOCLINUX. */
        SAME(0x5412, 2, 0), SAME(0x541c, 1, 0),
        RETURN(SECCOMP_RET_ALLOW), DENY(EPERM),
    };
    struct sock_fprog all = {.len = sizeof(program) / sizeof(*program), .filter = program};
    must(prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &all), "system call filter");
}

int main(int argc, char **argv) {
    if (argc < 5) {
        fprintf(stderr, "usage: y2-app-run USER GROUPS NETWORK PROGRAM [ARGUMENT...]\n");
        return REFUSED;
    }
    uid_t user = (uid_t)number(argv[1], USER_FIRST, USER_LAST);
    gid_t groups[GROUPS_MAX];
    size_t count = 0;
    for (char *next, *text = strtok_r(argv[2], ",", &next); text; text = strtok_r(NULL, ",", &next)) {
        errno = E2BIG;
        must(count == GROUPS_MAX, "groups");
        groups[count++] = (gid_t)number(text, GROUP_FIRST, GROUP_LAST);
    }
    int network = (int)number(argv[3], 0, 1);

    must(syscall(__NR_close_range, 3u, ~0u, 0u) != 0, "close_range");
    limits();
    umask(022);
    for (int capability = 0; prctl(PR_CAPBSET_READ, capability) == 1; capability++)
        must(prctl(PR_CAPBSET_DROP, capability), "capabilities");
    must(setgroups(count, groups), "setgroups");
    must(setresgid(user, user, user), "setresgid");
    must(setresuid(user, user, user), "setresuid");
    errno = EPERM;
    must(!setuid(0) || getuid() != user || geteuid() != user || getegid() != user, "still root");
    must(prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0), "no new privileges");
    filter(network);
    execv(argv[4], argv + 4);
    must(1, argv[4]);
}

/* SCO OpenServer 5 for CPython 3.14: see sco_python.h. */
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/times.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/resource.h>
#include <sys/un.h>
#include <locale.h>
#include <langinfo.h>
#include <signal.h>
#include <pthread.h>
#include "semaphore.h"

#ifndef EGD_SOCKET
#define EGD_SOCKET "/etc/egd-pool"
#endif

/* ---- numbers. The processor starts with 64-bit precision, and a result is then rounded twice: once to 64 bits in
 * the register, once to 53 in memory. Every other Python calculates in 53. */
static void __attribute__((constructor)) sco_precision(void)
{
	unsigned short cw;
	__asm__ __volatile__("fnstcw %0" : "=m"(cw));
	cw = (unsigned short)((cw & ~0x300) | 0x200);
	__asm__ __volatile__("fldcw %0" : : "m"(cw));
}

/* ---- thread-local variables */
struct tl { void *tstate; const char *ctx; };
static pthread_key_t tl_key;
static int tl_have;
static struct tl *tl(void)
{
	struct tl *t;
	if (!tl_have) {			/* the first call is before there is a second thread */
		pthread_key_create(&tl_key, free);
		tl_have = 1;
	}
	t = pthread_getspecific(tl_key);
	if (!t) {
		t = calloc(1, sizeof *t);
		if (!t || pthread_setspecific(tl_key, t)) abort();
	}
	return t;
}
void **sco_tstate(void) { return &tl()->tstate; }
const char **sco_pkgcontext(void) { return &tl()->ctx; }

/* ---- stacks */
static pthread_t main_thread;			/* the first to ask is the one that starts the interpreter */
static pid_t main_pid;
size_t sco_stack_size(void)
{
	struct rlimit r;
	if (!main_pid) { main_thread = pthread_self(); main_pid = getpid(); }
	if (!pthread_equal(pthread_self(), main_thread)) return 0x100000 - 0x4000;
	if (getrlimit(RLIMIT_STACK, &r) || r.rlim_cur == RLIM_INFINITY || r.rlim_cur > 0x1000000) return 0x1000000 - 0x10000;
	return r.rlim_cur > 0x40000 ? r.rlim_cur - 0x10000 : 0x30000;
}

/* ---- processors, those in use */
#include <sys/utsname.h>
extern int __scoinfo(struct scoutsname *, int);
int sco_cpu_count(void)
{
	struct scoutsname u;
	memset(&u, 0, sizeof u);
	return __scoinfo(&u, sizeof u) == -1 ? 0 : u.numcpu;
}

/* ---- random numbers: ChaCha20 (RFC 8439), a new key for each request, keyed once by the process */
#define ROT(x, n) ((x) << (n) | (x) >> (32 - (n)))
#define QR(a, b, c, d) (a += b, d = ROT(d ^ a, 16), c += d, b = ROT(b ^ c, 12), a += b, d = ROT(d ^ a, 8), c += d, b = ROT(b ^ c, 7))
typedef unsigned int u32;
static void chacha(const u32 key[8], u32 counter, const u32 nonce[3], unsigned char out[64])
{
	u32 s[16], x[16];
	int i;
	s[0] = 0x61707865; s[1] = 0x3320646e; s[2] = 0x79622d32; s[3] = 0x6b206574;
	memcpy(s + 4, key, 32);
	s[12] = counter;
	memcpy(s + 13, nonce, 12);
	memcpy(x, s, 64);
	for (i = 0; i < 10; i++) {
		QR(x[0], x[4], x[8], x[12]); QR(x[1], x[5], x[9], x[13]); QR(x[2], x[6], x[10], x[14]); QR(x[3], x[7], x[11], x[15]);
		QR(x[0], x[5], x[10], x[15]); QR(x[1], x[6], x[11], x[12]); QR(x[2], x[7], x[8], x[13]); QR(x[3], x[4], x[9], x[14]);
	}
	for (i = 0; i < 16; i++) x[i] += s[i];
	memcpy(out, x, 64);
}
static void stream(u32 key[8], unsigned char *out, size_t n)
{
	static const u32 zero[3];
	unsigned char b[64];
	u32 c = 1, next[8];
	size_t k;
	chacha(key, 0, zero, b);
	memcpy(next, b, 32);
	for (; n; n -= k, out += k) {
		k = n < 64 ? n : 64;
		chacha(key, c++, zero, b);
		memcpy(out, b, k);
	}
	memcpy(key, next, 32);		/* what was given out cannot be calculated again from what is kept */
	memset(b, 0, sizeof b);
}
void sco_chacha_test(const u32 *key, u32 counter, const u32 *nonce, unsigned char *out) { chacha(key, counter, nonce, out); }

/* the daemon has ten seconds in all: one that is stuck must not stop the program. The descriptor does not wait. */
static int egd_wait(int fd, clock_t end, int writing)
{
	struct tms t;
	struct timeval tv;
	fd_set s;
	long left = (long)(end - times(&t));
	int r;
	if (left <= 0) return -1;
	tv.tv_sec = left / CLK_TCK; tv.tv_usec = left % CLK_TCK * (1000000 / CLK_TCK);
	FD_ZERO(&s); FD_SET(fd, &s);
	r = select(fd + 1, writing ? NULL : &s, writing ? &s : NULL, NULL, &tv);
	return r > 0 || (r < 0 && errno == EINTR) ? 0 : -1;
}
static int full(int fd, unsigned char *b, int n, int writing, clock_t end)
{
	while (n) {
		int r = writing ? write(fd, b, n) : read(fd, b, n);
		if (r < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) {
			if (egd_wait(fd, end, writing)) return -1;
			continue;
		}
		if (r <= 0) return -1;
		b += r; n -= r;
	}
	return 0;
}
/* 32 bytes from the daemon, every one of them, or -1 */
static int egd(unsigned char *out)
{
	struct sockaddr_un a;
	unsigned char req[2], len;
	struct tms t;
	clock_t end = times(&t) + 10 * CLK_TCK;
	int fd, got = 0, tries;
	memset(&a, 0, sizeof a);
	a.sun_family = AF_UNIX;
	strcpy(a.sun_path, EGD_SOCKET);
	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0) return -1;
	if (fd >= FD_SETSIZE) { close(fd); errno = EMFILE; return -1; }
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
	if (connect(fd, (struct sockaddr *)&a, sizeof a) == 0 || (errno == EINPROGRESS && egd_wait(fd, end, 1) == 0))
		for (tries = 0; tries < 30 && got < 32; tries++) {
			req[0] = 1; req[1] = (unsigned char)(32 - got);
			if (full(fd, req, 2, 1, end) || full(fd, &len, 1, 0, end) || len > req[1] || full(fd, out + got, len, 0, end)) break;
			got += len;
			if (got < 32) {			/* it has none just now: it collects more in a second or so */
				struct timeval tv;
				tv.tv_sec = 0; tv.tv_usec = 100000;
				select(0, NULL, NULL, NULL, &tv);
			}
		}
	close(fd);
	return got == 32 ? 0 : -1;
}
int sco_random_strong(void *out, size_t n)
{
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	static u32 key[8];
	static pid_t owner;
	int r = 0, e = 0;
	struct sigaction old, ign;
	pthread_mutex_lock(&lock);
	if (owner != getpid()) {	/* the first request, or the first since a fork */
		u32 k[8];
		int pipe = sigaction(SIGPIPE, NULL, &old) == 0 && old.sa_handler == SIG_DFL;
		if (pipe) {		/* a daemon that hangs up is a refusal, not the end of the program */
			memset(&ign, 0, sizeof ign);
			ign.sa_handler = SIG_IGN;
			sigaction(SIGPIPE, &ign, NULL);
		}
		if (egd((unsigned char *)k)) { r = -1; e = errno; }
		else { memcpy(key, k, 32); owner = getpid(); }
		if (pipe) sigaction(SIGPIPE, &old, NULL);
		memset(k, 0, sizeof k);
	}
	if (r == 0) stream(key, out, n);
	pthread_mutex_unlock(&lock);
	if (r) errno = e == EMFILE || e == ENFILE ? e : ENOENT;
	return r;
}
/* Python asks for these at every start, for its hash tables and the random module, and says itself that they are not
 * for keys. The daemon's small store is left to those who need it. */
void sco_random_weak(void *out, size_t n)
{
	static u32 key[8];
	static int count;
	struct timeval tv;
	struct tms t;
	int i;
	gettimeofday(&tv, NULL);
	key[0] ^= (u32)tv.tv_usec; key[1] ^= (u32)tv.tv_sec; key[2] ^= (u32)getpid(); key[3] ^= (u32)getppid();
	key[4] ^= (u32)times(&t); key[5] ^= (u32)&i; key[6] ^= (u32)++count; key[7] ^= (u32)(t.tms_utime + t.tms_stime);
	stream(key, out, n);
}

/* ---- named semaphores and shared memory: a file in /tmp (or in $PYTHONSHMDIR), mapped. The value is changed by the processor's own
 * compare-and-exchange; who has to wait looks again after 1 to 10 milliseconds. (OpenServer's System V semaphores are
 * ten to a system unless the kernel is relinked.) */
static int shm_path(char *p, const char *kind, const char *name)
{
	const char *q;
	while (*name == '/') name++;
	if (!*name) { errno = EINVAL; return -1; }
	for (q = name; *q; q++) if (*q == '/') { errno = EINVAL; return -1; }
	if (strlen(name) > 100) { errno = ENAMETOOLONG; return -1; }
	q = getenv("PYTHONSHMDIR");	/* read each time: a child gets it from its parent, like everything else */
	if (!q || *q != '/' || strlen(q) > 200) q = "/tmp";
	sprintf(p, "%s/.%s.%s", q, kind, name);
	return 0;
}
static int own_file(int fd, const char *p, struct stat *s)	/* a plain file, not a link, and nobody else's */
{
	struct stat l;
	if (fstat(fd, s) == 0 && lstat(p, &l) == 0 && S_ISREG(l.st_mode) && l.st_ino == s->st_ino && l.st_dev == s->st_dev
	    && (s->st_uid == geteuid() || geteuid() == 0)) return 0;
	errno = EACCES;
	return -1;
}
int shm_open(const char *name, int flags, mode_t mode)
{
	char p[340];
	struct stat s;
	int fd, e;
	if (shm_path(p, "pyshm", name)) return -1;
	fd = open(p, flags & ~O_TRUNC, mode);
	if (fd < 0) return -1;
	if (own_file(fd, p, &s)) { e = errno; close(fd); errno = e; return -1; }
	if (flags & O_TRUNC) ftruncate(fd, 0);
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	return fd;
}
int shm_unlink(const char *name)
{
	char p[340];
	return shm_path(p, "pyshm", name) ? -1 : unlink(p);
}
#define SEM_BYTES 4096
sem_t *sem_open(const char *name, int flags, ...)
{
	char p[340];
	struct stat s;
	mode_t mode = 0600;
	unsigned value = 0;
	void *m;
	int fd, e;
	if (flags & O_CREAT) {
		va_list a;
		va_start(a, flags);
		mode = (mode_t)va_arg(a, int);
		value = va_arg(a, unsigned);
		va_end(a);
		if (value > SEM_VALUE_MAX) { errno = EINVAL; return SEM_FAILED; }
	}
	if (shm_path(p, "pysem", name)) return SEM_FAILED;
	fd = open(p, O_RDWR | (flags & (O_CREAT | O_EXCL)), mode);
	if (fd < 0) return SEM_FAILED;
	if (own_file(fd, p, &s)) goto bad;
	if (s.st_size < SEM_BYTES) {
		char page[SEM_BYTES];
		if (!(flags & O_CREAT)) { errno = EINVAL; goto bad; }
		memset(page, 0, sizeof page);
		((sem_t *)page)->value = (int)value;
		if (write(fd, page, sizeof page) != (int)sizeof page) goto bad;
	}
	m = mmap(0, SEM_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (m == (void *)-1) goto bad;
	close(fd);
	return m;
bad:
	e = errno; close(fd); errno = e;
	return SEM_FAILED;
}
int sem_close(sem_t *s) { return munmap((void *)s, SEM_BYTES); }
int sem_unlink(const char *name)
{
	char p[340];
	return shm_path(p, "pysem", name) ? -1 : unlink(p);
}
int sem_getvalue(sem_t *s, int *v) { *v = s->value; return 0; }
int sem_post(sem_t *s)
{
	int v;
	do {
		v = s->value;
		if (v >= SEM_VALUE_MAX) { errno = EOVERFLOW; return -1; }
	} while (!__sync_bool_compare_and_swap(&s->value, v, v + 1));
	return 0;
}
int sem_trywait(sem_t *s)
{
	int v;
	do {
		v = s->value;
		if (v <= 0) { errno = EAGAIN; return -1; }
	} while (!__sync_bool_compare_and_swap(&s->value, v, v - 1));
	return 0;
}
int sem_timedwait(sem_t *s, const struct timespec *until)
{
	long pause = 1000;
	while (sem_trywait(s)) {
		struct timeval tv;
		if (until) {
			gettimeofday(&tv, NULL);
			if (tv.tv_sec > until->tv_sec || (tv.tv_sec == until->tv_sec && tv.tv_usec * 1000L >= until->tv_nsec)) { errno = ETIMEDOUT; return -1; }
		}
		tv.tv_sec = 0; tv.tv_usec = pause;
		if (select(0, NULL, NULL, NULL, &tv) < 0) return -1;	/* EINTR: Python looks at its signals and comes back */
		if (pause < 10000) pause += 1000;
	}
	return 0;
}
int sem_wait(sem_t *s) { return sem_timedwait(s, NULL); }

/* ---- alarm() and the real-time interval timer. The system has one per process, and the threads library lives on it: its
 * own alarm() returns ENOSYS, and a setitimer() behind its back would stop the scheduler. So a thread of our own waits
 * for the time and sends SIGALRM to the main thread, whose sleep or read it then interrupts. As with the real one, a
 * child process starts without. */
static struct {
	pthread_mutex_t lock;
	pthread_cond_t cond;
	pthread_t main_thread;
	pid_t pid;
	int running;
	struct timeval at, every;		/* at.tv_sec 0: not set */
} al;
static void tv_add(struct timeval *a, const struct timeval *b)
{
	a->tv_sec += b->tv_sec;
	a->tv_usec += b->tv_usec;
	if (a->tv_usec >= 1000000) { a->tv_usec -= 1000000; a->tv_sec++; }
}
static int tv_before(const struct timeval *a, const struct timeval *b)
{
	return a->tv_sec < b->tv_sec || (a->tv_sec == b->tv_sec && a->tv_usec < b->tv_usec);
}
/* nobody has said what to do with SIGALRM: the process ends, as the system would end it. The library keeps the signal to
 * itself, so this goes past it: system call 48 is signal(). */
static void al_default(void)
{
	__asm__ __volatile__("pushl $0\n\tpushl $14\n\tpushl $0\n\tmovl $48, %%eax\n\t.byte 0x9a\n\t.long 0\n\t.value 7\n\taddl $12, %%esp"
			     : : : "eax", "ecx", "edx", "memory", "cc");
	kill(getpid(), SIGALRM);
	sleep(1);
	_exit(128 + SIGALRM);
}
static void *al_thread(void *unused)
{
	struct timeval now;
	struct timespec until;
	struct sigaction sa;
	(void)unused;
	pthread_mutex_lock(&al.lock);
	for (;;) {
		if (!al.at.tv_sec) { pthread_cond_wait(&al.cond, &al.lock); continue; }
		gettimeofday(&now, 0);
		if (tv_before(&now, &al.at)) {
			until.tv_sec = al.at.tv_sec;
			until.tv_nsec = al.at.tv_usec * 1000;
			pthread_cond_timedwait(&al.cond, &al.lock, &until);
			continue;
		}
		if (al.every.tv_sec || al.every.tv_usec) {
			tv_add(&al.at, &al.every);
			if (tv_before(&al.at, &now)) { al.at = now; tv_add(&al.at, &al.every); }
		} else al.at.tv_sec = 0;
		pthread_mutex_unlock(&al.lock);
		if (sigaction(SIGALRM, 0, &sa) == 0 && sa.sa_handler == SIG_DFL) al_default();
		pthread_kill(al.main_thread, SIGALRM);
		pthread_mutex_lock(&al.lock);
	}
	return 0;
}
static void al_enter(void)
{
	if (al.pid != getpid()) {			/* the first use, or the first in a child */
		memset(&al, 0, sizeof al);
		al.pid = getpid();
		al.main_thread = main_pid == al.pid ? main_thread : pthread_self();	/* after a fork: the one that is left */
		pthread_mutex_init(&al.lock, 0);
		pthread_cond_init(&al.cond, 0);
	}
	pthread_mutex_lock(&al.lock);
}
static void al_left(struct itimerval *o)
{
	struct timeval now;
	memset(o, 0, sizeof *o);
	if (!al.at.tv_sec) return;
	gettimeofday(&now, 0);
	o->it_interval = al.every;
	if (tv_before(&now, &al.at)) {
		o->it_value.tv_sec = al.at.tv_sec - now.tv_sec;
		o->it_value.tv_usec = al.at.tv_usec - now.tv_usec;
		if (o->it_value.tv_usec < 0) { o->it_value.tv_usec += 1000000; o->it_value.tv_sec--; }
	} else o->it_value.tv_usec = 1;
}
int sco_getitimer(int which, struct itimerval *v)
{
	if (which != ITIMER_REAL) return getitimer(which, v);
	al_enter();
	al_left(v);
	pthread_mutex_unlock(&al.lock);
	return 0;
}
int sco_setitimer(int which, const struct itimerval *v, struct itimerval *old)
{
	struct itimerval was;
	int e = 0;
	if (which != ITIMER_REAL) return setitimer(which, (struct itimerval *)v, old);
	if (v->it_value.tv_sec < 0 || v->it_interval.tv_sec < 0 || (unsigned long)v->it_value.tv_usec >= 1000000
	    || (unsigned long)v->it_interval.tv_usec >= 1000000) { errno = EINVAL; return -1; }
	al_enter();
	al_left(&was);
	al.at.tv_sec = 0;
	al.every = v->it_interval;
	if (v->it_value.tv_sec || v->it_value.tv_usec) {
		gettimeofday(&al.at, 0);
		if (v->it_value.tv_sec > INT_MAX - al.at.tv_sec - 1) al.at.tv_sec = INT_MAX;
		else tv_add(&al.at, &v->it_value);
		if (!al.running) {
			pthread_attr_t a;
			pthread_t t;
			sigset_t all, before;
			sigfillset(&all);
			sigprocmask(SIG_SETMASK, &all, &before);
			pthread_attr_init(&a);
			pthread_attr_setstacksize(&a, 65536);
			pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
			e = pthread_create(&t, &a, al_thread, 0);
			sigprocmask(SIG_SETMASK, &before, 0);
			if (e) al.at.tv_sec = 0; else al.running = 1;
		}
	}
	if (al.running) pthread_cond_signal(&al.cond);
	pthread_mutex_unlock(&al.lock);
	if (e) { errno = e > 0 ? e : EAGAIN; return -1; }
	if (old) *old = was;
	return 0;
}
unsigned int sco_alarm(unsigned int seconds)
{
	struct itimerval v, old;
	memset(&v, 0, sizeof v);
	v.it_value.tv_sec = seconds > INT_MAX ? INT_MAX : (long)seconds;
	if (sco_setitimer(ITIMER_REAL, &v, &old)) return 0;
	return (unsigned int)old.it_value.tv_sec + (old.it_value.tv_usec ? 1 : 0);
}

/* ---- the name of the character set. The system's nl_langinfo(CODESET) is always empty; the locale's name has it:
 * english_uk.8859, cs_CZ.ISO8859-2. The C locale here is C_C.C, whose characters are Latin-1. */
#undef nl_langinfo
char *sco_nl_langinfo(int item)
{
	static char name[32];
	const char *l, *dot;
	if (item != CODESET) return nl_langinfo(item);
	l = setlocale(LC_CTYPE, 0);
	dot = l ? strchr(l, '.') : 0;
	if (!dot || !strcmp(dot, ".C") || !strcmp(dot, ".8859") || strlen(dot) >= sizeof name) return "ISO8859-1";
	if (!strcmp(dot, ".ascii")) return "US-ASCII";
	return strcpy(name, dot + 1);
}
int sco_c_locale(const char *l) { return !strcmp(l, "C") || !strcmp(l, "POSIX") || !strcmp(l, "C_C.C"); }

/* ---- SO_REUSEADDR means nothing for a socket in the file system. Everywhere else asking for it does no harm, and
 * multiprocessing does so; here it is an error. */
int sco_setsockopt(int s, int level, int opt, const void *v, socklen_t n)
{
	int r = setsockopt(s, level, opt, v, n);
	if (r < 0 && errno == EOPNOTSUPP && level == SOL_SOCKET && opt == SO_REUSEADDR) return 0;
	return r;
}

/* ---- pseudo-terminals. A new one starts with every setting off: Return does not even end a line. The usual ones: */
#include <termios.h>
#include <sys/wait.h>
#include <sys/stropts.h>
extern char *ptsname(int);
void sco_tty_defaults(int fd)
{
	struct termios t;
	if (tcgetattr(fd, &t)) return;
	t.c_iflag |= BRKINT | ICRNL | IXON;
	t.c_oflag |= OPOST | ONLCR;
	t.c_lflag |= ISIG | ICANON | ECHO | ECHOE | ECHOK;
	t.c_cc[VSTART] = 021; t.c_cc[VSTOP] = 023;	/* Ctrl-Q, Ctrl-S */
	tcsetattr(fd, TCSANOW, &t);
}
/* A terminal becomes the session's own, the one that Ctrl-C and /dev/tty go by, when a process that leads a session and
 * has none opens it and nobody else has it open. What makes it a terminal goes when the last one closes it. */
static int own_tty(const char *name)
{
	int t = open(name, O_RDWR), i, e;
	if (t < 0) return -1;
	if (!isatty(t)) {
		ioctl(t, I_PUSH, "ptem");
		ioctl(t, I_PUSH, "ldterm");
		ioctl(t, I_PUSH, "ttcompat");
		sco_tty_defaults(t);
	}
	for (i = 0; i < 3; i++) if (t != i && dup2(t, i) < 0) { e = errno; close(t); errno = e; return -1; }
	if (t > 2) close(t);
	return 0;
}
/* The other end of a new pseudo-terminal, for os.openpty(). What makes it a terminal also makes it the caller's own, if
 * the caller leads a session and has none, O_NOCTTY or not; and with its own terminal gone a process is hung up. So a
 * child, which leads nothing, does that part, and it is a terminal already when we open it. */
int sco_open_slave(const char *name)
{
	int fd = -1, up[2], down[2], st, e;
	char c = 0;
	pid_t pid;
	if (getsid(0) != getpid() || (fd = open("/dev/tty", O_RDONLY | O_NOCTTY)) >= 0) {
		if (getsid(0) == getpid()) close(fd);
		if ((fd = open(name, O_RDWR | O_NOCTTY)) < 0) return -1;
		ioctl(fd, I_PUSH, "ptem"); ioctl(fd, I_PUSH, "ldterm"); ioctl(fd, I_PUSH, "ttcompat");
		sco_tty_defaults(fd);
		return fd;
	}
	if (pipe(up)) return -1;
	if (pipe(down)) { e = errno; close(up[0]); close(up[1]); errno = e; return -1; }
	pid = fork();
	if (pid == 0) {
		close(up[0]); close(down[1]);
		if ((fd = open(name, O_RDWR | O_NOCTTY)) >= 0) {
			ioctl(fd, I_PUSH, "ptem"); ioctl(fd, I_PUSH, "ldterm"); ioctl(fd, I_PUSH, "ttcompat");
			sco_tty_defaults(fd);
			write(up[1], &c, 1);
			read(down[0], &c, 1);		/* until the parent has it open too */
		}
		_exit(0);
	}
	e = errno;
	close(up[1]); close(down[0]);
	fd = -1;
	if (pid > 0) {
		while ((st = read(up[0], &c, 1)) < 0 && errno == EINTR) ;
		fd = st == 1 ? open(name, O_RDWR | O_NOCTTY) : -1;
		e = errno;
	}
	close(up[0]); close(down[1]);
	if (pid > 0) while (waitpid(pid, &st, 0) < 0 && errno == EINTR) ;
	errno = e;
	return fd;
}
/* Two calls wait in the kernel, where the threads library cannot run anything else meanwhile: opening a named pipe, until
 * someone opens the other end, and waiting for a file lock. With one thread the plain call is right. With more, a child
 * waits for the pipe, and the lock is asked for again and again. */
extern volatile int n_pthreads;
int sco_open(const char *name, int flags, int mode)
{
	struct stat st;
	int up[2], down[2], got, r, e, fd;
	pid_t pid;
	char c = 0;
	if (n_pthreads < 2 || (flags & (O_NONBLOCK | O_NDELAY)) || (flags & O_ACCMODE) == O_RDWR ||
	    stat(name, &st) || !S_ISFIFO(st.st_mode))
		return open(name, flags, mode);
	if (pipe(up)) return -1;
	if (pipe(down)) { e = errno; close(up[0]); close(up[1]); errno = e; return -1; }
	if ((pid = fork()) == 0) {
		signal(SIGINT, SIG_DFL); signal(SIGTERM, SIG_DFL);
		close(up[0]); close(down[1]);
		if (open(name, flags & O_ACCMODE) >= 0) {
			/* a writer's open needs a reader: be one, as the real one may be gone already */
			if ((flags & O_ACCMODE) == O_WRONLY) open(name, O_RDONLY | O_NONBLOCK);
			write(up[1], &c, 1);
			read(down[0], &c, 1);		/* until the parent has it open too */
		}
		_exit(0);
	}
	e = errno;
	close(up[1]); close(down[0]);
	fd = -1;
	if (pid > 0) {
		got = read(up[0], &c, 1);
		e = errno;
		if (got >= 0) {			/* 0: it could not, so this says why */
			fd = open(name, flags | O_NONBLOCK, mode);
			e = errno;
			if (fd >= 0) fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) & ~O_NONBLOCK);
		}
		else kill(pid, SIGKILL);
	}
	close(up[0]); close(down[1]);
	if (pid > 0) while ((r = waitpid(pid, &got, 0)) < 0 && errno == EINTR) ;
	errno = e;
	return fd;
}
/* "somebody else has it" is EACCES here and EAGAIN on most systems; programs look for the second (BlockingIOError) */
int sco_lock(int fd, struct flock *l)
{
	int r = fcntl(fd, F_SETLK, l);
	if (r < 0 && errno == EACCES) errno = EAGAIN;
	return r;
}
int sco_lock_wait(int fd, struct flock *l)
{
	struct timespec t = { 0, 10000000 };
	if (n_pthreads < 2) return fcntl(fd, F_SETLKW, l);
	for (;;) {
		if (fcntl(fd, F_SETLK, l) == 0) return 0;
		if (errno != EACCES && errno != EAGAIN) return -1;
		if (nanosleep(&t, NULL)) return -1;
		if (t.tv_nsec < 50000000) t.tv_nsec += 10000000;
	}
}
int login_tty(int fd)
{
	char name[64], *n = ttyname(fd);
	struct termios t;
	struct winsize w;
	int r, have_t, have_w;
	if (!n || strlen(n) >= sizeof name) return -1;
	strcpy(name, n);
	have_t = tcgetattr(fd, &t) == 0;
	have_w = ioctl(fd, TIOCGWINSZ, &w) == 0;
	setsid();
	close(fd);
	r = own_tty(name);
	if (r == 0 && have_t) tcsetattr(0, TCSANOW, &t);
	if (r == 0 && have_w) ioctl(0, TIOCSWINSZ, &w);
	return r;
}
int forkpty(int *master, char *name, const struct termios *t, const struct winsize *w)
{
	int m = open("/dev/ptmx", O_RDWR | O_NOCTTY), up[2], e;
	char slave[64], *n, c = 0;
	pid_t pid;
	void (*old)(int);
	if (m < 0) return -1;
	old = signal(SIGCHLD, SIG_DFL);		/* grantpt() runs a program and waits for it */
	e = grantpt(m) || unlockpt(m) || !(n = ptsname(m)) || strlen(n) >= sizeof slave;
	signal(SIGCHLD, old);
	if (e || pipe(up)) { e = errno; close(m); errno = e; return -1; }
	strcpy(slave, n);
	pid = fork();
	if (pid == 0) {
		close(m); close(up[0]);
		setsid();
		if (own_tty(slave)) _exit(127);
		if (t) tcsetattr(0, TCSANOW, t);
		if (w) ioctl(0, TIOCSWINSZ, w);
		write(up[1], &c, 1);
		close(up[1]);
		return 0;
	}
	e = errno;
	close(up[1]);
	if (pid > 0) while (read(up[0], &c, 1) < 0 && errno == EINTR) ;	/* before the child has it open, reading fails */
	close(up[0]);
	if (pid < 0) { close(m); errno = e; return -1; }
	fcntl(m, F_SETFD, FD_CLOEXEC);
	*master = m;
	if (name) strcpy(name, slave);
	return pid;
}

/* fstat() of an open socket says character device, on no file system */
void sco_socket_mode(int fd, struct stat *st)
{
	int type, len = sizeof type, e = errno;
	if (S_ISCHR(st->st_mode) && st->st_dev == (dev_t)-1 && getsockopt(fd, SOL_SOCKET, SO_TYPE, (void *)&type, &len) == 0)
		st->st_mode = (st->st_mode & 07777) | 0140000;
	errno = e;
}

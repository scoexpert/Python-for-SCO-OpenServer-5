/* What CPython 3.14 needs on SCO OpenServer 5 and the system does not have (sco_python.c), and what the system's
 * headers have wrong. Read at the end of pyconfig.h, so by the core and by every extension module. */
#ifndef SCO_PYTHON_H
#define SCO_PYTHON_H
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <time.h>
/* SCO says INT32_MAX: half of what a size_t holds */
#undef SIZE_MAX
#define SIZE_MAX UINT32_MAX
#ifndef _CLOCKID_T_DEFINED
#define _CLOCKID_T_DEFINED
typedef int clockid_t;
#endif
/* time_t has 32 bits and ends in 2038: Python's own date functions calculate in this (sco_time.c) */
typedef long long sco_time64;
/* the system's utimes() rounds to the nearest second, which may not have come yet; utime() is given whole ones */
#undef HAVE_UTIMES
#ifdef __cplusplus
extern "C" {
#endif
extern int clock_gettime(int, struct timespec *);
struct stat;
extern void sco_socket_mode(int, struct stat *);
extern int clock_getres(int, struct timespec *);
#if defined(Py_BUILD_CORE) || defined(Py_BUILD_CORE_BUILTIN) || defined(Py_BUILD_CORE_MODULE)
extern int sethostname(char *, int);
extern int seteuid(uid_t);
extern int setegid(gid_t);
extern int shm_open(const char *, int, mode_t);
extern int shm_unlink(const char *);
/* the two thread-local variables of the interpreter: there is no __thread */
extern void **sco_tstate(void);
extern const char **sco_pkgcontext(void);
/* random bytes. strong: from the machine's entropy daemon, for keys; 0, or -1 and errno. weak: for hash tables. */
extern int sco_random_strong(void *, size_t);
extern void sco_random_weak(void *, size_t);
extern struct tm *sco_py_gmtime(const sco_time64 *, struct tm *);
extern struct tm *sco_py_localtime(const sco_time64 *, struct tm *);
extern sco_time64 sco_py_timegm(struct tm *);
extern sco_time64 sco_py_mktime(struct tm *);
extern size_t sco_py_strftime(char *, size_t, const char *, const struct tm *);
/* alarm() and the real-time timer, which the threads library has taken for itself */
#include <sys/time.h>
#include <unistd.h>
extern unsigned int sco_alarm(unsigned int);
extern int sco_getitimer(int, struct itimerval *);
extern int sco_setitimer(int, const struct itimerval *, struct itimerval *);
#define alarm sco_alarm
#define getitimer sco_getitimer
#define setitimer sco_setitimer
extern int login_tty(int);
extern int sco_open_slave(const char *);
extern int sco_open(const char *, int, int);
struct flock;
extern int sco_lock_wait(int, struct flock *);
extern int sco_lock(int, struct flock *);
struct termios; struct winsize;
extern int forkpty(int *, char *, const struct termios *, const struct winsize *);
#include <sys/socket.h>
extern int sco_setsockopt(int, int, int, const void *, socklen_t);
#define setsockopt sco_setsockopt
/* the name of the character set, from the locale's name */
#include <langinfo.h>
extern char *sco_nl_langinfo(int);
extern int sco_c_locale(const char *);
#undef nl_langinfo
#define nl_langinfo sco_nl_langinfo
/* the system's are wrong or set errno for no reason (sco_math.c) */
#include <math.h>
extern double sco_fma(double, double, double), sco_nextafter(double, double), sco_atan2(double, double), sco_erf(double), sco_erfc(double);
#undef fma
#undef nextafter
#undef atan2
#undef erf
#undef erfc
#define fma sco_fma
#define nextafter sco_nextafter
#define atan2 sco_atan2
#define erf sco_erf
#define erfc sco_erfc
/* the size of the stack the calling thread runs on, as far as it may be used */
extern size_t sco_stack_size(void);
extern int sco_cpu_count(void);
#endif
#ifdef __cplusplus
}
#endif
/* a thread's own default is 12 KB, a few calls deep */
#define THREAD_STACK_SIZE 0x100000
#endif

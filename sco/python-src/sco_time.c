/* 64-bit dates and a repaired strftime() for CPython 3.14 on SCO OpenServer 5: the functions written for jq. */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "sco-jq-time.h"
#undef time_t
struct tm *sco_py_gmtime(const long long *t, struct tm *tm) { return sco_gmtime64_r(t, tm); }
struct tm *sco_py_localtime(const long long *t, struct tm *tm) { return sco_localtime64_r(t, tm); }
long long sco_py_timegm(struct tm *tm) { return sco_timegm64(tm); }
long long sco_py_mktime(struct tm *tm) { return sco_mktime64(tm); }
/* These are written out here, as the system's go wrong before 1900 or are not there on 5.0.5; the rest is for the system
 * and the function above (%z %G %g %V %k %l %P). */
size_t sco_py_strftime(char *b, size_t n, const char *f, const struct tm *tm)
{
	char *g = malloc(20 * strlen(f) + 32), *o = g;
	long long y = 1900LL + tm->tm_year;
	int cc = (int)sco_floordiv(y, 100), yy = (int)(y - 100LL * cc);
	size_t r;
	if (!g) return 0;
	while (*f) {
		int c = f[0] == '%' ? f[1] : 0;
		if (c == 'y') o += sprintf(o, "%02d", yy);
		else if (c == 'Y') o += sprintf(o, "%lld", y);
		else if (c == 'C') o += sprintf(o, "%02d", cc);
		else if (c == 'F') o += sprintf(o, "%lld-%02d-%02d", y, tm->tm_mon + 1, tm->tm_mday);
		else if (c == 'D') o += sprintf(o, "%02d/%02d/%02d", tm->tm_mon + 1, tm->tm_mday, yy);
		else if (c == 'T') o += sprintf(o, "%02d:%02d:%02d", tm->tm_hour, tm->tm_min, tm->tm_sec);
		else if (c == 'R') o += sprintf(o, "%02d:%02d", tm->tm_hour, tm->tm_min);
		else if (c == 'e') o += sprintf(o, "%2d", tm->tm_mday);
		else if (c == 'u') o += sprintf(o, "%d", tm->tm_wday ? tm->tm_wday : 7);
		else if (c == 's') { struct tm a = *tm; o += sprintf(o, "%lld", sco_mktime64(&a)); }
		else {
			*o++ = *f++;
			if (c) *o++ = *f++;
			continue;
		}
		f += 2;
	}
	*o = 0;
	r = sco_strftime(b, n, g, tm);
	free(g);
	return r;
}

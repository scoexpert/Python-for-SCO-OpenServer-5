#!/bin/bash
# FSU pthreads 3.14 for the cross compiler:  fsu-build.sh <unpacked and patched source> <config.h>
# The library's own makefile runs two programs on the target to write config.h and offsets.h. Here the first is the
# file our native build made, and the numbers of the second are read from the compiler.
set -euo pipefail
T=i686-pc-sco3.2v5; cd "$1/src"
D="-DDEF_RR -DSCO5 -DC_CONTEXT_SWITCH -DCLEANUP_HEAP -D_POSIX -DAUTO_INIT -DNO_INLINE -DSRP -DC_INTERFACE -DIO -DUSE_POLL -DMALLOC -DNO_FIX_MALLOC"
# C of 1995, for compilers that drew no conclusions from aliasing, overflow and null pointers. Two of these the library
# depends on: it compares the ADDRESSES of functions in disp.c (their order is checked below), and it changes stacks in
# the middle of a function (nothing may be waiting to be popped).
W="-std=gnu89 -fcommon -fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -fno-omit-frame-pointer -fno-optimize-sibling-calls -fno-toplevel-reorder -fno-reorder-functions -fno-defer-pop -fpic -w"
cp "$2" ../include/pthread/config.h
echo '#define PTHREAD_SIGSET_T_SIZE_NP 1' > config_internals.h
size() { printf '#define PTHREAD_KERNEL\n#include "internals.h"\n#include "setjmp.h"\nchar answer[%s];\n' "$1" > q.c; $T-gcc $W $D -I../include -c q.c -o q.o; echo $((16#$($T-nm -S q.o | awk '$4=="answer"{print $2}'))); }
a=$(size 'sizeof(sigset_t)'); b=$(size 'sizeof(((struct context_t *)0)->sc_mask)')
printf '#define PTHREAD_SIGSET_T_SIZE_NP %d\n#define PTHREAD_SIGCONTEXT_MASK_T_SIZE_NP %d\n#define PTHREAD_SIGSET2SET_SIZE_NP %d\n' $a $b $((a<b?a:b)) > config_internals.h
sed 's/^main()/int main()/' get_offsets.c > go.c
$T-gcc $W -fdefer-pop $D -O2 -I../include -S go.c -o go.s
python3 -I - go.s > offsets.h <<'P'
import re, sys
s = open(sys.argv[1]).read()
text = dict(re.findall(r'\.(LC\d+):\n\s+\.string\t"(.*)"', s))
found = re.findall(r'leal\t\.(LC\d+)@GOTOFF\(%ebx\), %eax\n\tpushl\t\$(-?\d+)\n\tpushl\t%eax\n\tcall\tprintf', s)
if len(found) != 13 or not all('%d' in text[l] for l, v in found): sys.exit('fsu: %d offsets, not 13' % len(found))
print('#if defined(LOCORE) || defined(_ASM)')
for l, v in found: print(text[l].replace('\\n', '').replace('%d', v))
print('#endif')
P
C="$T-gcc $W $D -I../include"
for f in pthread stack mutex init signal queue io wait; do $C -O2 -c $f.c; done
$C -O1 -c disp.c; for f in cond signal_func; do $C -O0 -c $f.c; done
for f in sched p_aux opt; do $C -c $f.S; done
$C -O2 -I../malloc -c ../malloc/gmalloc.c -o gmalloc.o
mkdir -p ../lib; rm -f ../lib/libgthreads.a
$T-ar rcsD ../lib/libgthreads.a pthread.o stack.o mutex.o cond.o init.o signal.o signal_func.o sched.o p_aux.o opt.o queue.o io.o wait.o disp.o gmalloc.o 2>/dev/null
o=$($T-nm -n disp.o | awk '$3=="pthread_sched_wrapper"{a=NR} $3=="pthread_not_called_from_sighandler"{b=NR} END{print b-a}')
[ "$o" = 1 ] || { echo "fsu: the functions of disp.c are not in the order the library depends on" >&2; exit 1; }

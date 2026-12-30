"""What Python needed on OpenServer 5, one test for each thing that was wrong. python3.14 sco_test.py: every test in a
process of its own, with a time limit, as lines "ok <what>" / "not ok <what>"; sco_test.py <name>: that one, here."""
import errno, os, select, signal, socket, subprocess, sys, threading, time

def numbers():
    "numbers are right to the last digit, in every thread and after a signal"
    r = []
    def w():
        for i in range(100): time.sleep(0); r.append(1e16 + 2.9999)
    ts = [threading.Thread(target=w) for i in range(4)]; [t.start() for t in ts]; [t.join() for t in ts]
    signal.signal(signal.SIGUSR1, lambda *a: r.append(1e16 + 2.9999)); os.kill(os.getpid(), signal.SIGUSR1); time.sleep(.1)
    assert set(r) == {1.0000000000000002e16} and len(r) == 401 and repr(0.1 + 0.2) == '0.30000000000000004'
    import math
    assert math.fma(0.1, 10, -1) == 5.551115123125783e-17 and math.nextafter(1, 2) == 1.0000000000000002 and math.ldexp(1, -1074) == 5e-324 and math.erf(0.5) == 0.5204998778130465

def angles():
    "sin, cos and tan of large angles, in Python and in its SQLite"
    import math, cmath, sqlite3
    db = sqlite3.connect(':memory:')
    for x, s, c, t in (
        (150.0, -0.7148764296291646, 0.6992508064783751, -1.0223462354365875),
        (-150.0, 0.7148764296291646, 0.6992508064783751, 1.0223462354365875),
        (745.0, -0.42823715115227945, -0.9036663888697973, 0.47388854606827807),
        (1000.0, 0.8268795405320025, 0.5623790762907029, 1.4703241557027185),
        (1000000.0, -0.34999350217129294, 0.9367521275331447, -0.373624453987599),
        (2147483647.0, -0.7249165551445564, -0.6888366918779438, 1.0523779637351338),
        (1e+22, -0.8522008497671888, 0.523214785395139, -1.6287782256068988)):
        for a, b in ((math.sin(x), s), (math.cos(x), c), (math.tan(x), t), (cmath.exp(1j * x).real, c), (db.execute('select cos(?)', (x,)).fetchone()[0], c)):
            assert abs(a - b) <= 1e-12 * abs(b), (x, a, b)

def dates():
    "dates after 2038 and before 1970, and every form of strftime"
    import datetime as d
    assert d.datetime(2100, 1, 1, tzinfo=d.timezone.utc).timestamp() == 4102444800 and time.gmtime(4102444800)[:3] == (2100, 1, 1) and time.gmtime(-86400)[:3] == (1969, 12, 31)
    os.environ['TZ'] = 'GMT0BST'; time.tzset()
    assert time.strftime('%Y-%m-%d %H:%M %Z %z %G-W%V', time.localtime(2224152000)) == '2040-06-24 13:00 BST +0100 2040-W25', time.strftime('%Y-%m-%d %H:%M %Z %z %G-W%V', time.localtime(2224152000))

def randomness():
    "strong random numbers, different in a child process"
    import secrets, uuid
    r, w = os.pipe()
    if not os.fork(): os.write(w, os.urandom(32)); os._exit(0)
    a = os.read(r, 32); os.wait(); b = os.urandom(32)
    assert a != b and len(a) == len(b) == 32 and len(set(secrets.token_hex(16) for i in range(50))) == 50 and uuid.uuid4() != uuid.uuid4()

def libraries():
    "SQLite, zlib, bzip2, xz, Zstandard, OpenSSL, curses and ctypes are inside and work"
    import sqlite3, zlib, bz2, lzma, ssl, hashlib, curses, curses.panel, ctypes
    from compression import zstd
    b = b'hello world ' * 5000
    for m in (zlib, bz2, lzma, zstd): assert m.decompress(m.compress(b)) == b
    db = sqlite3.connect(':memory:'); assert db.execute('select sqrt(16)').fetchone() == (4.0,)
    db.execute('create virtual table t using fts5(x)'); db.execute("insert into t values('red bolt')"); assert db.execute("select x from t where t match 'bolt'").fetchall() == [('red bolt',)]
    assert ssl.OPENSSL_VERSION.startswith('OpenSSL 3.5.') and hashlib.new('sha512_256', b'x').digest_size == 32
    curses.setupterm('ansi', 1); assert curses.tigetnum('cols') == 80
    c = ctypes.CDLL('/usr/lib/libc.so.1'); C = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int))
    a = (ctypes.c_int * 5)(5, 3, 1, 4, 2); c.qsort(a, 5, 4, C(lambda x, y: x[0] - y[0])); assert list(a) == [1, 2, 3, 4, 5]

def memory():
    "large blocks that grow never overlap others"
    from email.feedparser import FeedParser
    for n in (1000, 5000, 20000):
        fp = FeedParser(); fp.feed('a:b\n\n')
        for i in range(n): fp.feed('x' * 1000)
        assert fp.close().get_payload() == 'x' * (1000 * n)

def children():
    "the end of a child is noticed, whatever is done with SIGCHLD"
    def one(name):
        t = time.time(); r = subprocess.run(['/bin/sh', '-c', 'sleep 1; exit 3'], timeout=8).returncode
        assert r == 3 and time.time() - t < 4, (name, r)
    one('untouched')
    signal.signal(signal.SIGCHLD, signal.SIG_DFL); one('default')
    signal.signal(signal.SIGCHLD, lambda *a: None); one('handler')
    signal.signal(signal.SIGCHLD, signal.SIG_DFL); one('default again')
    signal.pthread_sigmask(signal.SIG_BLOCK, [signal.SIGCHLD]); one('blocked'); signal.pthread_sigmask(signal.SIG_UNBLOCK, [signal.SIGCHLD])
    for i in range(50): subprocess.call(['/bin/echo'], stdout=subprocess.DEVNULL)

def children_of_threads():
    "a thread waits for a child while the others work"
    def job(c):
        pid = os.fork()
        if pid == 0:
            os.dup2(c.fileno(), 0); os.dup2(c.fileno(), 1); os.execv('/bin/sh', ['sh', '-c', 'read a; echo ok; exit 0'])
        os.waitpid(pid, 0)
    for n in range(20):
        a, b = socket.socketpair(); t = threading.Thread(target=job, args=(b,)); t.start(); a.send(b'hi\n'); assert a.recv(5) == b'ok\n'; t.join(); a.close(); b.close()

def quota():
    "a file at its size limit is an error, not the end of the program"
    import resource
    resource.setrlimit(resource.RLIMIT_FSIZE, (4096, resource.getrlimit(resource.RLIMIT_FSIZE)[1]))
    with open('sizelimit', 'wb', 0) as f:
        try:
            for i in range(3): f.write(b'x' * 4096)
            assert 0, 'no error'
        except OSError as e: assert e.errno == errno.EFBIG

def pipes():
    "waiting for a named pipe or a lock stops one thread only"
    import fcntl
    n = [0]; stop = []
    def busy():
        while not stop: n[0] += 1; time.sleep(.01)
    b = threading.Thread(target=busy, daemon=True); b.start()
    os.mkfifo('ff'); got = []
    def rd():
        with open('ff') as f: got.append(f.read())
    t = threading.Thread(target=rd); t.start(); time.sleep(.6); a = n[0]
    with open('ff', 'w') as f: f.write('through')
    t.join(); assert got == ['through'] and a >= 2, (got, a)
    open('lk', 'w').close()
    p = subprocess.Popen([sys.executable, '-c', 'import fcntl,time;f=open("lk","r+");fcntl.lockf(f,fcntl.LOCK_EX);print("have",flush=True);time.sleep(1.5)'], stdout=subprocess.PIPE)
    p.stdout.readline(); a = n[0]; t0 = time.time()
    with open('lk', 'r+') as f:
        try: fcntl.lockf(f, fcntl.LOCK_EX | fcntl.LOCK_NB); assert 0, 'got the lock'
        except BlockingIOError: pass
        fcntl.lockf(f, fcntl.LOCK_EX)
    assert time.time() - t0 > .7 and n[0] - a >= 3, (time.time() - t0, n[0] - a)
    stop.append(1); b.join(); p.wait()

def big_write():
    "a large write to a pipe is taken whole, and an alarm interrupts one"
    r, w = os.pipe(); got = [0]
    def rd():
        while got[0] < 3000000: got[0] += len(os.read(r, 7000))
    t = threading.Thread(target=rd); t.start(); assert os.write(w, b'x' * 3000000) == 3000000; t.join()
    def h(*a): raise ZeroDivisionError
    signal.signal(signal.SIGALRM, h); signal.alarm(1); t0 = time.time()
    try: os.write(w, b'y' * 3000000); assert 0, 'not interrupted'
    except ZeroDivisionError: assert time.time() - t0 < 3

def waiting():
    "waiting for input takes no processor time"
    c = os.times(); p = subprocess.Popen(['/bin/sh', '-c', 'sleep 2; cat > /dev/null'], stdin=subprocess.PIPE)
    for i in range(300): p.stdin.write(b'z' * 1000); p.stdin.flush()
    p.stdin.close(); p.wait(); d = os.times(); assert d.user + d.system - c.user - c.system < .6

def fair():
    "a busy thread leaves the others their share"
    n = [0]; end = time.time() + 2
    def spin():
        while time.time() < end: pass
    ts = [threading.Thread(target=spin) for i in range(2)]; [t.start() for t in ts]
    while time.time() < end: time.sleep(.01); n[0] += 1
    [t.join() for t in ts]; assert n[0] >= 3, n[0]

def null():
    "reading /dev/null ends at once, waiting for it does too, and a directory is refused"
    for w in ('sys.stdin.read()', 'os.read(0, 9)'):
        assert subprocess.run([sys.executable, '-c', 'import sys, os; print(%s)' % w], stdin=subprocess.DEVNULL, capture_output=True, timeout=20).returncode == 0
    n = os.open('/dev/null', os.O_RDWR); r, w = os.pipe()
    assert select.select([n, r], [n], [], 5) == ([n], [n], [])
    d = os.open('/', os.O_RDONLY)
    try: os.read(d, 9); assert 0, 'read'
    except OSError: pass

def upload():
    "ten megabytes in one go through TCP, waiting or not, and through asyncio"
    import asyncio
    N = 10 << 20; v = b'x' * N
    def end(s, got):
        while d := s.recv(65536): got[0] += len(d)
    for how in ('send', 'timeout', 'write'):
        with socket.create_server(('127.0.0.1', 0)) as l:
            c = socket.create_connection(l.getsockname()); s, _ = l.accept(); got = [0]
            t = threading.Thread(target=end, args=(s, got), daemon=True); t.start()
            if how == 'send': assert c.send(v) == N
            elif how == 'timeout': c.settimeout(20); c.sendall(v)
            else: assert os.write(c.fileno(), v) == N
            c.close(); t.join(20); s.close(); assert got[0] == N, (how, got)
    async def main():
        got = asyncio.get_running_loop().create_future()
        async def serve(r, w): got.set_result(len(await r.read())); w.close()
        srv = await asyncio.start_server(serve, '127.0.0.1', 0)
        r, w = await asyncio.open_connection(*srv.sockets[0].getsockname())
        w.write(v); w.write_eof(); assert await asyncio.wait_for(got, 30) == N
        w.close(); srv.close()
    asyncio.run(main())

def datagrams():
    "datagrams, UDP and local"
    for kind in ('udp', 'unix'):
        if kind == 'udp': a = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); a.bind(('localhost', 0)); addr = a.getsockname()
        else: addr = 'ud'; a = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM); a.bind(addr)
        s = socket.socket(a.family, socket.SOCK_DGRAM); a.settimeout(5)
        for i in range(20): s.sendto(b'm%d' % i, addr); assert a.recv(100) == b'm%d' % i
        s.close(); a.close()

def local_connect():
    "connect() to a local socket waits for a slow accept(), signals or not"
    signal.signal(signal.SIGUSR1, lambda *a: None)
    l = socket.socket(socket.AF_UNIX); l.bind('us'); l.listen(3)
    def srv():
        for i in range(3): time.sleep(.5); c, a = l.accept(); c.sendall(b'hi'); c.close()
    threading.Thread(target=srv, daemon=True).start()
    def sig():
        for i in range(5): time.sleep(.2); os.kill(os.getpid(), signal.SIGUSR1)
    threading.Thread(target=sig, daemon=True).start()
    for i in range(3): c = socket.socket(socket.AF_UNIX); c.connect('us'); assert c.recv(5) == b'hi'; c.close()

def sockets():
    "a socket is a socket; one that is not connected says so; no answers there is no socket for"
    import stat
    s = socket.socket(); assert stat.S_ISSOCK(os.fstat(s.fileno()).st_mode) and not stat.S_ISSOCK(os.fstat(os.open('/dev/null', 0)).st_mode)
    try: s.recv(5); assert 0
    except OSError as e: assert e.errno == errno.ENOTCONN
    assert {a[0] for a in socket.getaddrinfo('localhost', 80, type=socket.SOCK_STREAM)} == {socket.AF_INET}
    b = socket.socket(); b.bind(('127.0.0.1', 0)); a = b.getsockname(); b.close()      # nobody there
    try: socket.create_connection(a, 5); assert 0, 'connected'
    except ConnectionRefusedError: pass

def tls():
    "TLS both ways; a server that hangs up without a word is an end, not an error"
    import ssl
    subprocess_cert = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'keycert.pem')
    ls = socket.create_server(('127.0.0.1', 0))
    def srv():
        c = ls.accept()[0]; x = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); x.load_cert_chain(subprocess_cert)
        c = x.wrap_socket(c, server_side=True); c.recv(100); c.sendall(b'y' * 100000); c.close()
    threading.Thread(target=srv).start()
    x = ssl.create_default_context(cafile=subprocess_cert); c = x.wrap_socket(socket.create_connection(ls.getsockname()), server_hostname='localhost'); v = c.version(); c.sendall(b'GET\n'); n = 0
    while b := c.recv(5000): n += len(b)
    assert n == 100000 and v == 'TLSv1.3', (n, v)

def asyncio_child():
    "asyncio: tasks, and a child that is killed"
    import asyncio
    async def main():
        assert sum(await asyncio.gather(*[asyncio.sleep(.01, i) for i in range(10)])) == 45
        p = await asyncio.create_subprocess_exec('/bin/cat', stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        p.stdin.write(b'hello\n'); assert await p.stdout.readline() == b'hello\n'
        p.kill(); assert await asyncio.wait_for(p.wait(), 10) == -9
    asyncio.run(main())

def processes():
    "multiprocessing: a pool, a queue, a lock and shared memory"
    import multiprocessing as m
    from multiprocessing import shared_memory
    c = m.get_context('fork')
    with c.Pool(3) as p: assert p.map(abs, range(-50, 0)) == list(range(50, 0, -1))
    v = c.Value('i', 0); q = c.Queue()
    def add():
        for i in range(200):
            with v.get_lock(): v.value += 1
        q.put('done')
    ps = [c.Process(target=add) for i in range(3)]; [p.start() for p in ps]; assert [q.get(timeout=20) for p in ps] == ['done'] * 3; [p.join() for p in ps]; assert v.value == 600
    s = shared_memory.SharedMemory(create=True, size=5000); s.buf[4999] = 7; t = shared_memory.SharedMemory(s.name); assert t.buf[4999] == 7; t.close(); s.close(); s.unlink()

def files():
    "file times, big names, directories that exist"
    open('tt', 'w').close(); os.utime('tt', (1000000.9, 1000000.9)); assert os.stat('tt').st_mtime == 1000000
    try: os.mkdir('/'); assert 0
    except FileExistsError: pass
    open('caf\xe9 \u20ac', 'w').close(); assert 'caf\xe9 \u20ac' in os.listdir('.')
    try: os.utime('tt', (2**31, 2**31)); assert 0
    except OverflowError: pass

def deep():
    "deep recursion ends in an exception, in the main thread and in others"
    def r(n): return 0 if n == 0 else 1 + r(n - 1)
    res = []
    def go():
        try: r(10**6)
        except RecursionError: res.append(r(500))
    go(); t = threading.Thread(target=go); t.start(); t.join(); assert res == [500, 500]

def spawned():
    "a process pool with new processes"
    from concurrent.futures import ProcessPoolExecutor
    with ProcessPoolExecutor(2) as p: assert list(p.map(abs, [-1, -2, -3])) == [1, 2, 3]
    # a process that is done before start() has returned in the thread that made it
    import concurrent.futures.process as P, multiprocessing as m
    ctx = m.get_context('spawn'); start = ctx.Process.start
    def slow(self): start(self); time.sleep(threading.current_thread() is threading.main_thread())
    ctx.Process.start = slow
    with ProcessPoolExecutor(2, mp_context=ctx, max_tasks_per_child=1) as p: p.submit(time.sleep, 3); assert p.submit(abs, -5).result(20) == 5

def terminal():
    "a pseudo-terminal: size, line input, no echo for a password"
    import pty, tty, termios
    pid, fd = pty.fork()
    if pid == 0:
        import getpass
        print('name', input()); print('got', len(getpass.getpass('pw: ')), flush=True); os._exit(0)
    out = b''
    def until(s):
        nonlocal out
        while s not in out: b = os.read(fd, 1000); assert b, out; out += b
    os.write(fd, b'paul\n'); until(b'pw: '); time.sleep(.3); os.write(fd, b'secret\n'); until(b'got 6'); os.waitpid(pid, 0)
    assert b'name paul' in out and b'secret' not in out, out
    # a size nobody has set is 0 x 0; curses knows an accented letter
    m, s = os.openpty(); assert termios.tcgetwinsize(s) == (0, 0) and tuple(os.get_terminal_size(s)) == (0, 0)
    termios.tcsetwinsize(s, (30, 90)); assert tuple(os.get_terminal_size(s)) == (90, 30)
    pid, fd = pty.fork()
    if pid == 0:
        import curses
        os.environ['TERM'] = 'ansi'; curses.initscr(); u = curses.unctrl(0xe9); curses.endwin(); print('unctrl', u, flush=True); os._exit(0)
    out = b''; until(b'unctrl b'); until(b"'"); time.sleep(.2); out += os.read(fd, 1000) if b'xe9' not in out else b''; os.waitpid(pid, 0); assert b"b'\\xe9'" in out, out

tests = [f for f in list(globals().values()) if callable(f) and getattr(f, '__module__', None) == '__main__']
if __name__ == '__main__':
    if len(sys.argv) > 1: globals()[sys.argv[1]](); os._exit(0) if sys.argv[1] in ('sockets',) else sys.exit(0)
    here = os.path.abspath(__file__)
    for f in tests:
        d = f'd.{f.__name__}'; os.mkdir(d); t = time.time()
        try: p = subprocess.run([sys.executable, here, f.__name__], cwd=d, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=100); bad = p.stderr.strip().splitlines()[-6:] if p.returncode else []; rc = p.returncode
        except subprocess.TimeoutExpired: rc, bad = 'time limit', []
        print('not ok' if rc else 'ok', f.__doc__, flush=True)
        if rc: print('#', f.__name__, rc, *bad, sep='\n# ', flush=True)
        else: print(f'# {f.__name__}: {time.time() - t:.1f} s', flush=True)

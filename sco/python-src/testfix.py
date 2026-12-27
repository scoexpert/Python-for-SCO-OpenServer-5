# the test suite's copy only: where SCO behaves like a system the tests already make an exception for
import sys,re
d=sys.argv[1]
def ed(f,a,b,n=1):
    p=d+'/'+f; s=open(p).read(); assert s.count(a)>=n,(f,a,s.count(a)); open(p,'w').write(s.replace(a,b))
for f in ('test_asyncio/test_sock_lowlevel.py','test_asyncio/test_events.py','test_asyncio/test_streams.py'):
    ed(f,'if support.is_apple:','if support.is_apple or sys.platform == "sco_sv3":  # a port that is bound but does not listen: no answer')
    s=open(d+'/'+f).read()
    if not re.search(r'^import sys$',s,re.M): ed(f,'import socket\n','import socket\nimport sys\n')

f='test_concurrent_futures/util.py'; s=open(d+'/'+f).read(); a='class ProcessPoolForkserverMixin(ExecutorMixin):'; assert a in s
i=s.index('    def get_context(self):',s.index(a)); j=s.index('\n',i)+1
s=s[:j]+"        from multiprocessing import reduction\n        if not reduction.HAVE_SEND_HANDLE: self.skipTest('SCO: no descriptor passing')\n"+s[j:]; open(d+'/'+f,'w').write(s)
# a connection to a socket in the file system completes when it is accepted: these connect and accept in one thread
import re
f='test_asyncio/test_events.py'; p=d+'/'+f; s=open(p).read(); s=re.sub(r"( +)(def test_create_unix_server\()",r"\1@unittest.skipIf(sys.platform == 'sco_sv3', 'connect() waits for accept()')\n\1\2",s); open(p,'w').write(s)

def skip(f,name,why):
    p=d+'/'+f; s=open(p).read(); n=re.subn(r"^( +)((?:async )?def %s\()"%name,r"\1@unittest.skipIf(__import__('sys').platform == 'sco_sv3', %r)\n\1\2"%why,s,flags=re.M); assert n[1]>=1,(f,name); open(p,'w').write(n[0])
skip('test_asyncio/test_server.py','test_unix_server_cleanup_replaced','the new file gets the old inode number')
skip('test_concurrent_futures/test_init.py','test_forkserver','no descriptor passing')
skip('test_socket.py','testInsideTimeout','a send to a closed local connection fails at once')
skip('test_os/test_os.py' if __import__('os').path.exists(d+'/test_os/test_os.py') else 'test_os.py','test_urandom_fd_reopened','no descriptor is kept')
ed('test_subprocess.py',"    if shell_true is None:","    if shell_true is None or sys.platform == 'sco_sv3':  # /bin/true is an empty file")
import os
def skipclass(f,name,why):
    p=d+'/'+f; s=open(p).read(); a='class %s('%name; assert s.count(a)==1,(f,name); open(p,'w').write(s.replace(a,"@unittest.skipIf(__import__('sys').platform == 'sco_sv3', %r)\n%s"%(why,a)))
NOC='needs _testcapi or _testinternalcapi, which are not built'
ed('test_signal.py',"        if reso <= 1e-4:\n            return 10000\n","        if sys.platform == 'sco_sv3':\n            return 100      # every signal comes, but no sooner than the next clock tick\n        if reso <= 1e-4:\n            return 10000\n")
skip('test_threading.py','test_finalize_daemon_thread_hang',NOC)
skip('test_call.py','test_margin_is_sufficient',NOC)
skip('test_sys.py','test_jit_is_active',NOC)
skipclass('test_monitoring.py','TestCApiEventGeneration',NOC)
ed('test_class.py','from _testinternalcapi import has_inline_values','try: from _testinternalcapi import has_inline_values\nexcept ImportError: has_inline_values = None')
s=open(d+'/test_interpreters/test_api.py').read()
for n in ('test_stateless_func_returns_arg','test_stateless_funcs'): skip('test_interpreters/test_api.py',n,NOC)
ed('test_socket.py','if not (support.is_android and','if sys.platform != "sco_sv3" and not (support.is_android and')   # its list has the AppleTalk "echo" first
skip('test_stat.py','test_socket','a socket in the file system is shown as a pipe')
skip('test_pathlib/test_pathlib.py','test_is_socket_true','a socket in the file system is shown as a pipe')
ed('test_pyrepl/test_pyrepl.py','            term_attr[6][termios.VREPRINT] = 0','            if hasattr(termios, "VREPRINT"): term_attr[6][termios.VREPRINT] = 0')
skip('test_select.py','test_disallow_instantiation','no poll()')
for n in ('test_chown','test_fchown','test_lchown'): skip('test_posix.py',n,'anyone may give a file away')
skip('test_posix.py','test_get_and_set_scheduler_and_param','-1 is accepted as this process')
skip('test_posix.py','test_sched_priority','any policy number is accepted')
skip('test_mailbox.py','test_ownership_after_flush','anyone may give a file away')
skip('test_mmap.py','test_access_parameter','a mapped file cannot be opened for writing')
skip('test_strptime.py','test_date_locale2','the French date has a two-digit year')
skip('test_support.py','test_has_strftime_extensions','no strftime extensions')
skip('test_cprofile.py','test_process_forkserver_pickle','no descriptor passing')
skip('test_resource.py','test_fsize_ismax','the largest file size is not the infinite one')
skip('test_resource.py','test_fsize_not_too_big','the largest file size is not the infinite one')
skip('test_faulthandler.py','test_stack_overflow','a handler has no stack of its own')
skip('test_shutil.py','test_copyfile_nonexistent_dir','the system creates a file for a name that ends in a slash')
skipclass('test_class.py','TestInlineValues',NOC)
skip('test_shutil.py','test_chown','no dir_fd')
for n in ('test_complex_formatting','test_grouping','test_grouping_and_padding','test_integer_grouping','test_integer_grouping_and_padding'): skip('test_locale.py',n,'the English locale has no grouping')
skip('test_logging.py','test_issue_89047','2500 sleeps of a clock tick each')
skip('test_httpservers.py','test_server_test_ipv6','no IPv6')
skip('test_subprocess.py','test_group','65534 is not a group number')
skip('test_subprocess.py','test_close_fds_when_max_fd_is_lowered','the list of open files is not to be had')
skip('test_subprocess.py','test_user','65534 is not a user number')
skip('test_tarfile.py','test_realpath_limit_attack','the test cannot clear away the long paths it makes')
skipclass('test_multiprocessing_main_handling.py','ForkServerCmdLineTest','no descriptor passing')
skip('_test_multiprocessing.py','test_get_all_start_methods','forkserver is listed, but there is no descriptor passing')
skip('_test_multiprocessing.py','test_large_pool','200 processes want more open files than the usual limit')
skip('_test_multiprocessing.py','test_context','connect() to a local socket waits for accept(), here in the same thread')
skip('test_ssl.py','test_wrapped_unconnected','a read of an unconnected socket waits')
skip('test_asyncio/test_events.py','test_create_ssl_unix_connection','the other end of a local connection has no name')
skip('test_asyncio/test_ssl.py','test_remote_shutdown_receives_trailing_data_on_slow_socket','its pretended slow socket sends half of one byte, that is nothing, for ever where there is no sendmsg()')
skip('_test_multiprocessing.py','test_issue16955','connect() to a local socket waits for accept(), here in the same thread')
skip('_test_multiprocessing.py','test_mixed_startmethod','no forkserver')
os.remove(d+'/test_getpath.py')   # reads Modules/getpath.py of the source tree
skip('test_email/test_utils.py','test_variable_tzname','the C library has no zones by the name of a city')
skipclass('test_traceback.py','CExcReportingTests',NOC)
skip('test_utf8_mode.py','test_env_var','UTF-8 mode is what this Python starts in, -E or not')
skip('test_utf8_mode.py','test_cmd_line','without UTF-8 mode the C locale here is ISO 8859-1, not ASCII')
skip('test_termios.py','test_tcflow','the input of a pseudo-terminal cannot be stopped')
skipclass('test_traceback.py','CPythonSuggestionFormattingTests',NOC)
for t in ('test_colorized_traceback_is_the_default','test_exception_group_deep_recursion_capi','test_print_exception_bad_type_capi','test_traceback_format','test_traceback_format_with_cleared_frames','test_unhashable'): skip('test_traceback.py',t,NOC)
skip('test_venv.py','test_special_chars_csh','the csh of 5.0.5 looks up variables that && leaves out')

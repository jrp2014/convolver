import subprocess
import sys

cmd = [
    sys.executable,
    '-X',
    'faulthandler',
    'tests/native/stream_tests.py',
    'build/convolver-stream',
    '-v',
    *sys.argv[1:],
]
p = subprocess.Popen(cmd)
try:
    print('exit', p.wait(timeout=40), flush=True)
except subprocess.TimeoutExpired:
    print('=== HUNG after 40 s; processes:', flush=True)
    subprocess.run(['ps', '-ax', '-o', 'pid,ppid,stat,etime,command'])
    for pid in subprocess.run(['pgrep', '-f', 'convolver-stream'], capture_output=True, text=True).stdout.split():
        print('=== sample', pid, flush=True)
        subprocess.run(['sample', pid, '2'])
    print(p.wait(timeout=30))

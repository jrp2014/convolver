# SPDX-License-Identifier: GPL-2.0-or-later
"""Launch convolver-stream, passing PCM through unchanged at the pipe boundary."""

from __future__ import annotations

import argparse
import hmac
import json
import secrets
import signal
import socket
import socketserver
import subprocess
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

PAGE = b"""<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Convolver stream</title>
<style>
body{margin:8vh auto;padding:0 1em;max-width:34em;font:1.1em system-ui;color:#173a36;background:#f2f5ef}
form{display:grid;gap:1em;padding:1.4em;background:white;border-radius:.7em}
label{display:flex;align-items:center;justify-content:space-between;gap:1em}
select,input,button{font:inherit;max-width:65%;padding:.35em}
button{background:#15584e;color:white;border:0;border-radius:.3em;padding:.65em}
#message{color:#8a3212}output{display:block;white-space:pre-line}
</style>
<h1>Convolver stream</h1>
<form id="settings">
<label>Load filter <select id="load"><option value="">Keep current</option></select></label>
<label>Gain mode <select id="mode"><option>manual</option><option>estimated</option>
<option>clip-safe</option></select></label>
<label>Manual gain (dB) <input id="gain" type="number" min="-100" max="24" step="any" value="0" required></label>
<label>Wet mix (%) <input id="mix" type="number" min="0" max="100" step="any" value="100" required></label>
<label>Bypass <input id="bypass" type="checkbox"></label>
<button disabled>Apply together</button></form>
<p id="message" role="status"></p><output id="state" aria-live="off"></output>
<script>
const el=id=>document.getElementById(id), key=location.hash.slice(1);
let initialized=false, busy=false, names=[];
async function command(data){
 const r=await fetch('/control',{method:'POST',
 headers:{'Content-Type':'application/json','X-Control':key},body:JSON.stringify(data)});
 if(!r.ok)throw Error('Cannot reach the player. Check the link from the terminal.');
 const s=await r.json();if(!s.ok)throw Error(s.error);return s;
}
async function refresh(){
 if(busy)return;
 busy=true;
 try{
  const s=await command({status:true});
  if(!initialized){
   names=s.files;names.forEach((name,i)=>el('load').add(new Option(name,i)));
   el('gain').value=s.gain_db;el('mix').value=s.mix*100;el('bypass').checked=s.bypass;el('mode').value=s.gain_mode;
   initialized=true;
  }
  document.querySelector('button').disabled=s.pending;
  if(!s.pending && el('message').textContent==='Queued revision '+s.revision)
   el('message').textContent='Applied revision '+s.revision;
  const db=x=>x>0?(20*Math.log10(x)).toFixed(1):'-inf';
  el('state').textContent=[names[s.filter]+' / revision '+s.revision+(s.pending?' (change queued)':''),
   s.gain_mode+' / manual setting '+s.gain_db+' dB / '+(s.mix*100).toFixed(1)+'% wet'+(s.bypass?' / bypass':''),
   'Levels (dBFS)  '+s.levels.map(db).join('   '),'Peak holds (dBFS)  '+s.peaks.map(db).join('   '),
   s.frames+' frames processed'].join('\\n');
 }catch(e){el('message').textContent=e.message;document.querySelector('button').disabled=true}
 finally{busy=false}
}
el('settings').onsubmit=async event=>{
 event.preventDefault();
 const data={gain_db:+el('gain').value,gain_mode:el('mode').value,mix:el('mix').value/100,bypass:el('bypass').checked};
 if(el('load').value!=='')data.load=+el('load').value;
 try{const s=await command(data);el('message').textContent='Queued revision '+s.queued;el('load').value=''}
 catch(e){el('message').textContent=e.message}
 await refresh();
};
refresh();setInterval(refresh,350);
</script></html>"""


class Client:
    def __init__(self, channel):
        self.channel = channel
        self.reader = channel.makefile('rb')
        self.lock = threading.Lock()

    def exchange(self, data):
        if not 0 < len(data) <= 4096 or b'\n' in data or b'\r' in data:
            raise ValueError('Expected one NDJSON record')
        with self.lock:
            self.channel.sendall(data + b'\n')
            line = self.reader.readline(65536)
        if not line.endswith(b'\n'):
            raise ConnectionError('Player closed the control channel')
        return json.loads(line)


class LoopbackServer(ThreadingHTTPServer):
    def server_bind(self):
        # HTTPServer.server_bind looks up the host's fully qualified name,
        # which can wait about 30 s for DNS (seen on macOS runners). The
        # name is not used: the page is reached by its loopback address.
        socketserver.TCPServer.server_bind(self)
        self.server_name = '127.0.0.1'
        self.server_port = self.server_address[1]


def controller(client, names):
    token = secrets.token_urlsafe(32)

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, _format, *_args):
            pass

        def setup(self):
            super().setup()
            self.connection.settimeout(5)

        def respond(self, kind, data):
            self.send_response(200)
            self.send_header('Content-Type', kind)
            self.send_header('Content-Length', str(len(data)))
            self.send_header('Cache-Control', 'no-store')
            self.send_header('Referrer-Policy', 'no-referrer')
            self.send_header('X-Frame-Options', 'DENY')
            self.end_headers()
            self.wfile.write(data)

        def do_GET(self):
            if self.path != '/' or self.headers.get('Host') != host:
                self.send_error(404)
                return
            self.respond('text/html; charset=utf-8', PAGE)

        def do_POST(self):
            if (
                self.path != '/control'
                or self.headers.get('Host') != host
                or self.headers.get('Origin') != origin
                or not hmac.compare_digest(self.headers.get('X-Control', '').encode(), token.encode())
                or 'Transfer-Encoding' in self.headers
                or self.headers.get('Content-Type') != 'application/json'
            ):
                self.send_error(403)
                return
            try:
                size = int(self.headers.get('Content-Length', '0'))
                if not 0 < size <= 4096:
                    raise ValueError
                body = self.rfile.read(size)
                if len(body) != size:
                    # The browser went away part way: send nothing on.
                    raise ValueError
                result = client.exchange(body)
                if 'filter' in result:
                    result['files'] = names
                self.respond('application/json', json.dumps(result).encode('ascii'))
            except ValueError:
                self.send_error(400)
            except OSError:
                self.send_error(503)

    server = LoopbackServer(('127.0.0.1', 0), Handler)
    host = f'127.0.0.1:{server.server_port}'
    origin = f'http://{host}'
    return server, f'{origin}/#{token}'


def start_without_interrupts(thread):
    """Start the thread with Ctrl-C blocked in it, and in the request threads
    it starts, so that only the main thread can take the signal (TEST-12).
    The system gives a signal sent to the process to any thread that does not
    block it. On macOS a SIGINT sent to this script alone went to the server
    thread, so the main thread stayed in player.wait() and the script kept
    running (CI, 26 December 2026). From a terminal, Ctrl-C reaches
    convolver-stream too, which then ends and lets player.wait() return.
    A Ctrl-C that comes while the signal is blocked here waits, and arrives
    as soon as it is unblocked. Windows has no signal masks; Python raises
    KeyboardInterrupt in its main thread there, and a console Ctrl-C reaches
    convolver-stream too."""
    if not hasattr(signal, 'pthread_sigmask'):
        thread.start()
        return
    previous = signal.pthread_sigmask(signal.SIG_BLOCK, {signal.SIGINT})
    try:
        thread.start()
    finally:
        signal.pthread_sigmask(signal.SIG_SETMASK, previous)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--engine', type=Path, default=Path('build/convolver-stream'))
    parser.add_argument('rate', type=int)
    parser.add_argument('inputs', type=int)
    parser.add_argument('outputs', type=int)
    parser.add_argument('filters', nargs='+', type=Path)
    args = parser.parse_args()
    if sys.stdin.isatty() or sys.stdout.isatty():
        parser.error('Pipe raw float32 PCM into stdin and redirect stdout to a PCM consumer')
    parent, child = socket.socketpair()
    with parent, child:
        fd = child.fileno()
        command = [
            args.engine.resolve(),
            '--control-fd',
            str(fd),
            str(args.rate),
            str(args.inputs),
            str(args.outputs),
            *args.filters,
        ]
        with subprocess.Popen(command, pass_fds=(fd,)) as player:
            child.close()
            try:
                client = Client(parent)
                server, url = controller(client, [f'{i} - {p.name}' for i, p in enumerate(args.filters)])
                with server:
                    thread = threading.Thread(target=server.serve_forever, daemon=True)
                    start_without_interrupts(thread)
                    try:
                        # ROBUST-25: the address only once the server runs and
                        # shutdown() is sure to stop it. Printed earlier, a
                        # Ctrl-C as soon as it appeared could land while the
                        # thread started, and closing the server under it
                        # printed a traceback. One before the address can
                        # still do so; start() inside this block instead
                        # could leave shutdown() waiting for a thread that
                        # never ran.
                        print(url, file=sys.stderr, flush=True)
                        code = player.wait()
                        # Killed by a signal: the shell's 128 + signal number.
                        return 128 - code if code < 0 else code
                    finally:
                        server.shutdown()
            finally:
                if player.poll() is None:
                    player.terminate()


if __name__ == '__main__':
    try:
        raise SystemExit(main())
    except KeyboardInterrupt:
        raise SystemExit(130) from None

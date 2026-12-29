# SPDX-License-Identifier: GPL-2.0-or-later
"""Launch convolver-stream, passing PCM through unchanged at the pipe boundary."""

from __future__ import annotations

import argparse
import contextlib
import hmac
import json
import secrets
import socket
import socketserver
import subprocess
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

WINDOWS = sys.platform == 'win32'
ENGINE = Path('build/Release/convolver-stream.exe' if WINDOWS else 'build/convolver-stream')
MAX_REQUEST = 32768  # max_control_request in portable/stream_control.hpp.
PAGE = b"""<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Convolver stream</title>
<style>
body{margin:8vh auto;padding:0 1em;max-width:34em;font:1.1em system-ui;color:#173a36;background:#f2f5ef}
form{display:grid;grid-template-columns:minmax(0,1fr);gap:1em;padding:1.4em;background:white;border-radius:.7em}
label{display:flex;align-items:center;justify-content:space-between;gap:1em}
select,input,button{font:inherit;max-width:65%;padding:.35em}
button{background:#15584e;color:white;border:0;border-radius:.3em;padding:.65em}
button:disabled{opacity:.45}#pair{margin-bottom:1em;background:white}
#pair p{display:flex;gap:.5em;align-items:center;margin:.4em 0}
#pair span{flex:1}
fieldset{min-width:0;border:1px solid #9db3ad;border-radius:.4em;overflow-x:auto}
table{width:100%;text-align:center}th{font-weight:normal;font-size:.85em}td input{max-width:5em}
#message{color:#8a3212}output{display:block;white-space:pre-line}
</style>
<h1>Convolver stream</h1>
<fieldset id="pair" hidden><legend>Compare, at once</legend>
<p><span id="nameA"></span><button id="playA">Play A</button><button id="removeA">Remove A</button></p>
<p><span id="nameB"></span><button id="playB">Play B</button><button id="removeB">Remove B</button></p>
<label>Match levels <input id="match" type="checkbox"></label></fieldset>
<form id="settings">
<label>Load filter <select id="load"><option value="">Keep current</option></select></label>
<label>Load it <select id="into"><option value="">in place of the one playing</option>
<option value="beside">beside it, to compare</option></select></label>
<label>Gain mode <select id="mode"><option>manual</option><option>estimated</option>
<option>clip-safe</option></select></label>
<label>Manual gain (dB) <input id="gain" type="number" min="-100" max="24" step="any" value="0" required></label>
<label>Wet mix (%) <input id="mix" type="number" min="0" max="100" step="any" value="100" required></label>
<label>Bypass <input id="bypass" type="checkbox"></label>
<label>Never play unfiltered sound <input id="never" type="checkbox"></label>
<fieldset><legend>Outputs, after the filter</legend><table><thead><tr><th></th><th>Trim (dB)</th>
<th>Delay (ms)</th><th>Invert</th><th>Mute</th><th>Solo</th></tr></thead><tbody id="outputs"></tbody></table></fieldset>
<button id="apply" disabled>Apply together</button></form>
<p id="message" role="status"></p><output id="state" aria-live="off"></output>
<script>
const el=id=>document.getElementById(id), key=location.hash.slice(1);
// known: the newest revision whose settings, all of them, are in the controls.
let known=-1, removal=-1, playing='A', busy=false, names=[];
async function command(data){
 const r=await fetch('/control',{method:'POST',
 headers:{'Content-Type':'application/json','X-Control':key},body:JSON.stringify(data)});
 if(!r.ok)throw Error('Cannot reach the player. Check the link from the terminal.');
 const s=await r.json();if(!s.ok)throw Error(s.error);return s;
}
const fields=[['trim_db','number',-24,0],['delay_ms','number',0,50],['inverted','checkbox'],['muted','checkbox'],
 ['soloed','checkbox']];
const labels=['trim in dB','delay in ms','invert','mute','solo'];
function addOutput(o,i,soloed){
 const row=el('outputs').insertRow(),head=document.createElement('th');
 head.scope='row';head.textContent='Out '+(i+1);row.append(head);
 fields.forEach(([name,type,min,max],k)=>{
  const box=Object.assign(document.createElement('input'),{type,name});
  box.setAttribute('aria-label','Out '+(i+1)+' '+labels[k]);
  if(type==='number')Object.assign(box,{min,max,step:'any',required:true,value:o[name]});
  else box.checked=name==='soloed'?soloed:o[name];
  row.insertCell().append(box);
 });
}
const rows=()=>[...el('outputs').rows].map(row=>Object.fromEntries([...row.querySelectorAll('input')]
 .map(box=>[box.name,box.type==='number'?+box.value:box.checked])));
const inWords=s=>s.outputs.map((o,i)=>[o.muted&&'muted',o.trim_db&&o.trim_db+' dB',o.delay_ms&&o.delay_ms+' ms',
 o.inverted&&'inverted',s.soloed.includes(i)&&'soloed'].filter(Boolean).join(', '))
 .map((text,i)=>text&&'Out '+(i+1)+': '+text).filter(Boolean).join('; ');
const signed=x=>(x>0?'+':'')+x.toFixed(1)+' dB';
function showPair(s){
 playing=s.playing;el('pair').hidden=!(s.slots.A&&s.slots.B);el('match').checked=s.match_levels;
 for(const slot of ['A','B']){
  const f=s.slots[slot];if(!f)continue;
  const now=slot!==s.playing?'':s.waiting_frames?' (gets ready)':' (playing)';
  el('name'+slot).textContent=slot+': '+names[f.filter]+
   (f.plays_at_db===null?', silent':', plays at '+signed(f.plays_at_db))+
   (f.matched_db<0?', matched '+signed(f.matched_db):'')+now;
  el('play'+slot).disabled=s.pending||slot===s.playing;el('remove'+slot).disabled=s.pending;
 }
}
async function refresh(){
 if(busy)return;
 busy=true;
 try{
  const s=await command({status:true});
  // Read before this page's own change was queued: the next one says more.
  if(!s.pending && s.revision<known)return;
  if(!names.length){names=s.files;names.forEach((name,i)=>el('load').add(new Option(name,i)))}
  // Apply sends every control, so a page left open must not bring back what
  // another one has changed since.
  if(!s.pending && s.revision>known){
   if(known>=0)el('message').textContent='Changed from another page: these are the settings in force';
   el('load').value=''; // An unsent choice belonged to the old revision too.
   el('outputs').replaceChildren();
   s.outputs.forEach((o,i)=>addOutput(o,i,s.soloed.includes(i)));el('never').checked=s.never_unfiltered;
   el('gain').value=s.gain_db;el('mix').value=s.mix*100;el('bypass').checked=s.bypass;el('mode').value=s.gain_mode;known=s.revision;
  }
  // The filter kept takes over the level it was compared at, in Gain. This page
  // may have changed something else before it looked again.
  if(!s.pending && removal>=0 && s.revision>=removal){
   el('gain').value=s.gain_db;el('mode').value=s.gain_mode;removal=-1;
  }
  el('apply').disabled=s.pending;showPair(s);
  if(!s.pending && el('message').textContent==='Queued revision '+s.revision)
   el('message').textContent='Applied revision '+s.revision;
  const db=x=>x>0?(20*Math.log10(x)).toFixed(1):'-inf';
  el('state').textContent=[names[s.filter]+' / revision '+s.revision+(s.pending?' (change queued)':''),
   s.gain_mode+' / manual setting '+s.gain_db+' dB / '+(s.mix*100).toFixed(1)+'% wet'+(s.bypass?' / bypass':'')+
    (s.never_unfiltered?' / never unfiltered':''),'Outputs  '+(inWords(s)||'as the filter plays them'),
   'Levels (dBFS)  '+s.levels.map(db).join('   '),'Peak holds (dBFS)  '+s.peaks.map(db).join('   '),
   s.frames+' frames processed'].join('\\n');
 }catch(e){el('message').textContent=e.message;el('apply').disabled=true}
 finally{busy=false}
}
// With the revision this page knows, so that the player refuses it when another
// page or client has changed something that is not shown here yet. Accepted, it
// is the one change since. Apply waits for a status that includes it.
async function now(data){
 try{const s=await command({...data,revision:known});known=s.queued;el('apply').disabled=true;
  if(data.remove)removal=known;if('load' in data)el('load').value='';
  el('message').textContent='Queued revision '+known}
 catch(e){el('message').textContent=e.message}
 await refresh();
}
for(const slot of ['A','B']){
 el('play'+slot).onclick=()=>now({play:slot});el('remove'+slot).onclick=()=>now({remove:slot});
}
el('match').onchange=()=>now({match_levels:el('match').checked});
el('settings').onsubmit=async event=>{
 event.preventDefault();
 const data={gain_db:+el('gain').value,gain_mode:el('mode').value,mix:el('mix').value/100,bypass:el('bypass').checked,
  never_unfiltered:el('never').checked,soloed:[],outputs:rows()};
 data.outputs.forEach((o,i)=>{if(o.soloed)data.soloed.push(i);delete o.soloed;
  for(const name in o)if(!o[name])delete o[name]});
 if(el('load').value!=='')data.load=+el('load').value;
 if('load' in data&&el('into').value)data.slot=playing==='A'?'B':'A';
 await now(data);
};
refresh();setInterval(refresh,350);
</script></html>"""


class Client:
    def __init__(self, channel):
        self.channel = channel
        self.reader = channel.makefile('rb')
        self.lock = threading.Lock()
        self.broken = False

    def close(self):
        # A request that still waits for its answer holds the reader, and
        # closing that waits for it. The shutdown ends its wait.
        with contextlib.suppress(OSError):
            self.channel.shutdown(socket.SHUT_RDWR)
        with contextlib.suppress(OSError):
            self.reader.close()

    def exchange(self, data):
        if not 0 < len(data) <= MAX_REQUEST or b'\n' in data or b'\r' in data:
            raise ValueError('Expected one NDJSON record')
        with self.lock:
            if self.broken:
                raise ConnectionError('Control channel is closed')
            self.channel.sendall(data + b'\n')
            line = self.reader.readline(65536)
            if not line.endswith(b'\n'):
                self.broken = True
                self.close()
                with contextlib.suppress(OSError):
                    self.channel.close()
                raise ConnectionError('Player closed the control channel or sent an oversized reply')
        try:
            return json.loads(line)
        except json.JSONDecodeError as error:
            raise ConnectionError('Player sent malformed JSON') from error


class LoopbackServer(ThreadingHTTPServer):
    daemon_threads = True
    block_on_close = False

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
            self.send_header(
                'Content-Security-Policy',
                "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; "
                "connect-src 'self'; frame-ancestors 'none'",
            )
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
                if not 0 < size <= MAX_REQUEST:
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


def start(command, child, **streams):
    """Start the player, which inherits the socket `child` and `streams`."""
    if not WINDOWS:
        return subprocess.Popen(command, pass_fds=(child.fileno(),), **streams)
    # Only the handles named here, and those of `streams`, are inherited.
    child.set_inheritable(True)
    only = subprocess.STARTUPINFO(lpAttributeList={'handle_list': [child.fileno()]})
    return subprocess.Popen(command, startupinfo=only, **streams)


def wait_for(player):
    """Wait for the player to end, looking up every half second. Python raises
    KeyboardInterrupt only when its main thread runs again, and a Ctrl-C sent
    to this script alone does not always wake a wait without a limit: the
    system can give the signal to the server's thread (TEST-12), or deliver
    it just before the wait begins (TEST-30). The script then ran on until
    convolver-stream ended. From a terminal, Ctrl-C reaches convolver-stream
    too, which ends."""
    while True:
        with contextlib.suppress(subprocess.TimeoutExpired):
            return player.wait(timeout=0.5)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--engine', type=Path, default=ENGINE)
    parser.add_argument('rate', type=int)
    parser.add_argument('inputs', type=int)
    parser.add_argument('outputs', type=int)
    parser.add_argument('filters', nargs='+', type=Path)
    args = parser.parse_args()
    # On Windows isatty() is true for the NUL device as well; the player
    # itself refuses a console there.
    if not WINDOWS and (sys.stdin.isatty() or sys.stdout.isatty()):
        parser.error('Pipe raw float32 PCM into stdin and redirect stdout to a PCM consumer')
    parent, child = socket.socketpair()
    with parent, child:
        command = [
            args.engine.resolve(),
            '--control-fd',
            str(child.fileno()),
            str(args.rate),
            str(args.inputs),
            str(args.outputs),
            *args.filters,
        ]
        with start(command, child, stdin=sys.stdin, stdout=sys.stdout, stderr=sys.stderr) as player:
            child.close()
            client = None
            try:
                client = Client(parent)
                server, url = controller(client, [f'{i} - {p.name}' for i, p in enumerate(args.filters)])
                with server:
                    threading.Thread(target=server.serve_forever, daemon=True).start()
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
                        code = wait_for(player)
                        # Killed by a signal: the shell's 128 + signal number.
                        return 128 - code if code < 0 else code
                    finally:
                        server.shutdown()
            finally:
                if player.poll() is None:
                    player.terminate()
                    try:
                        player.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        player.kill()
                        player.wait()
                if client is not None:
                    client.close()


if __name__ == '__main__':
    try:
        raise SystemExit(main())
    except KeyboardInterrupt:
        raise SystemExit(130) from None

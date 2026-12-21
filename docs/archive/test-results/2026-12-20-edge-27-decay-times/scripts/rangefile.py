# SPDX-License-Identifier: GPL-2.0-or-later
"""A read-only file object over HTTP range requests, with a block cache."""
import io, os, subprocess, urllib.request, ssl, time

class RangeFile(io.RawIOBase):
    def __init__(self, url, block=1 << 20, cache_blocks=4096):
        self.url, self.block = url, block
        self.pos = 0
        self.cache = {}
        self.ctx = ssl.create_default_context(cafile=os.path.expanduser('~/.ccr/ca-bundle.crt'))
        req = urllib.request.Request(url, method='HEAD')
        with urllib.request.urlopen(req, context=self.ctx, timeout=60) as r:
            self.url = r.geturl()
            self.size = int(r.headers['Content-Length'])
        self.fetched = 0
    def _get(self, start, end):
        for attempt in range(5):
            try:
                req = urllib.request.Request(self.url, headers={'Range': f'bytes={start}-{end - 1}'})
                with urllib.request.urlopen(req, context=self.ctx, timeout=120) as r:
                    data = r.read()
                if len(data) == end - start:
                    self.fetched += len(data)
                    return data
            except Exception as e:
                err = e
            time.sleep(2 * (attempt + 1))
        raise IOError(f'range {start}-{end} failed')
    def readable(self): return True
    def seekable(self): return True
    def tell(self): return self.pos
    def seek(self, off, whence=0):
        self.pos = off if whence == 0 else self.pos + off if whence == 1 else self.size + off
        return self.pos
    def read(self, n=-1):
        if n < 0: n = self.size - self.pos
        n = min(n, self.size - self.pos)
        if n <= 0: return b''
        first, last = self.pos // self.block, (self.pos + n - 1) // self.block
        missing = [b for b in range(first, last + 1) if b not in self.cache]
        # Fetch runs of missing blocks in one request each.
        i = 0
        while i < len(missing):
            j = i
            while j + 1 < len(missing) and missing[j + 1] == missing[j] + 1: j += 1
            s, e = missing[i] * self.block, min((missing[j] + 1) * self.block, self.size)
            data = self._get(s, e)
            for k, b in enumerate(range(missing[i], missing[j] + 1)):
                self.cache[b] = data[k * self.block:(k + 1) * self.block]
            i = j + 1
        out = b''.join(self.cache[b] for b in range(first, last + 1))
        off = self.pos - first * self.block
        self.pos += n
        return out[off:off + n]
    def readinto(self, b):
        data = self.read(len(b))
        b[:len(data)] = data
        return len(data)

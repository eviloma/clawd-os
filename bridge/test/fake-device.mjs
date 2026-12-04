// Minimal Clawd stand-in for tests: HTTP + WebSocket /ws with pairing and hello (docs/protocol.md).
import { createServer } from 'node:http';
import { createHash } from 'node:crypto';

export function fakeDevice({ code = '123456', token = 'tok-' + 'x'.repeat(20) } = {}) {
  const received = [];
  const waiters = [];
  const clients = new Set();
  let unpaired = false;

  const server = createServer((req, res) => {
    if (req.url === '/api/system' && req.method === 'POST') {
      unpaired = req.headers['x-clawd-token'] === token;
      return res.writeHead(200).end('{"ok":true}');
    }
    res.writeHead(200, { 'Content-Type': 'text/html' }).end('<html>clawd</html>');
  });

  server.on('upgrade', (req, sock) => {
    const accept = createHash('sha1').update(req.headers['sec-websocket-key'] + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest('base64');
    sock.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${accept}\r\n\r\n`);
    const c = { sock, authed: false, send: (o) => sendFrame(sock, JSON.stringify(o)) };
    clients.add(c);
    let buf = Buffer.alloc(0);
    sock.on('data', (d) => {
      buf = Buffer.concat([buf, d]);
      for (;;) {
        const f = readFrame(buf);
        if (!f) break;
        buf = buf.subarray(f.size);
        if (f.op === 8) { sock.end(); break; }
        if (f.op !== 1) continue;
        const m = JSON.parse(f.text);
        if (m.t === 'pair_start') continue;
        if (m.t === 'pair') { c.send(m.code === code ? { t: 'paired', token } : { t: 'error', code: 'bad_code' }); continue; }
        if (m.t === 'hello') {
          if (m.token === token) { c.authed = true; c.send({ t: 'welcome', fw: '1.0.0', assets: '-', name: 'Clawd' }); }
          else c.send({ t: 'error', code: 'bad_token' });
          continue;
        }
        if (!c.authed) continue;
        received.push(m);
        for (const w of [...waiters]) if (w.pred(m)) { waiters.splice(waiters.indexOf(w), 1); w.resolve(m); }
      }
    });
    sock.on('close', () => clients.delete(c));
    sock.on('error', () => {});
  });

  return {
    received,
    get unpaired() { return unpaired; },
    listen: () => new Promise((r) => server.listen(0, '127.0.0.1', () => r(`127.0.0.1:${server.address().port}`))),
    /** Next message matching pred (or one already received after `from`). */
    waitFor(pred, ms = 5000, from = 0) {
      const hit = received.slice(from).find(pred);
      if (hit) return Promise.resolve(hit);
      return new Promise((resolve, reject) => {
        const w = { pred, resolve };
        waiters.push(w);
        setTimeout(() => reject(new Error('timeout waiting for device message')), ms);
      });
    },
    sendAll: (o) => { for (const c of clients) if (c.authed) c.send(o); },
    dropAll: () => { for (const c of clients) c.sock.destroy(); },
    close: () => new Promise((r) => { for (const c of clients) c.sock.destroy(); server.close(r); }),
  };
}

function sendFrame(sock, text) {
  const p = Buffer.from(text);
  const head = p.length < 126 ? Buffer.from([0x81, p.length])
    : p.length < 65536 ? Buffer.from([0x81, 126, p.length >> 8, p.length & 255])
    : (() => { const h = Buffer.alloc(10); h[0] = 0x81; h[1] = 127; h.writeBigUInt64BE(BigInt(p.length), 2); return h; })();
  sock.write(Buffer.concat([head, p]));
}

function readFrame(b) {
  if (b.length < 2) return null;
  const op = b[0] & 15, masked = b[1] & 128;
  let len = b[1] & 127, off = 2;
  if (len === 126) { if (b.length < 4) return null; len = b.readUInt16BE(2); off = 4; }
  else if (len === 127) { if (b.length < 10) return null; len = Number(b.readBigUInt64BE(2)); off = 10; }
  const mask = masked ? b.subarray(off, off + 4) : null;
  if (masked) off += 4;
  if (b.length < off + len) return null;
  const p = Buffer.from(b.subarray(off, off + len));
  if (mask) for (let i = 0; i < p.length; i++) p[i] ^= mask[i & 3];
  return { op, text: p.toString('utf8'), size: off + len };
}

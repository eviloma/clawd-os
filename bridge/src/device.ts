// WebSocket link to the device (ws://<host>/ws, docs/protocol.md). Node 22+ global WebSocket.
import type { Msg } from './tracker.js';

const PING_MS = 15_000;
const MAX_BACKOFF_MS = 30_000;

export class Device {
  private ws: WebSocket | null = null;
  private ready = false;
  private backoff = 1000;
  private timer: NodeJS.Timeout | null = null;
  private pinger: NodeJS.Timeout | null = null;
  private stopped = false;
  fw = '';

  constructor(
    private host: string,
    private token: string,
    private handlers: {
      onReady: () => void;
      onMessage: (m: Msg) => void;
      onDown: () => void;
      log: (s: string) => void;
    },
  ) {}

  get connected() { return this.ready; }

  start() {
    this.stopped = false;
    this.connect();
  }

  stop() {
    this.stopped = true;
    if (this.timer) clearTimeout(this.timer);
    this.ws?.close();
  }

  send(m: Msg): boolean {
    if (!this.ready || !this.ws) return false;
    this.ws.send(JSON.stringify(m));
    return true;
  }

  private connect() {
    let ws: WebSocket;
    try {
      ws = new WebSocket(`ws://${this.host}/ws`);
    } catch (e) {
      this.handlers.log(`connect failed: ${e}`);
      return this.retry();
    }
    this.ws = ws;
    ws.onopen = () => ws.send(JSON.stringify({ t: 'hello', token: this.token, v: 1 }));
    ws.onmessage = (ev) => {
      let m: Msg;
      try { m = JSON.parse(String(ev.data)); } catch { return; }
      if (m.t === 'welcome') {
        this.ready = true;
        this.backoff = 1000;
        this.fw = String(m.fw ?? '');
        this.handlers.log(`device ready, fw ${this.fw}`);
        this.pinger = setInterval(() => this.send({ t: 'ping' }), PING_MS);
        this.handlers.onReady();
      } else if (m.t === 'ping') {
        this.send({ t: 'pong' });
      } else if (m.t === 'error') {
        this.handlers.log(`device error: ${m.code}`);
        if (m.code === 'bad_token') this.backoff = MAX_BACKOFF_MS; // re-pair needed; do not hammer
      } else {
        this.handlers.onMessage(m);
      }
    };
    ws.onerror = () => {};
    ws.onclose = () => {
      const was = this.ready;
      this.ready = false;
      if (this.pinger) clearInterval(this.pinger);
      this.pinger = null;
      if (was) {
        this.handlers.log('device disconnected');
        this.handlers.onDown();
      }
      this.retry();
    };
  }

  private retry() {
    if (this.stopped) return;
    this.timer = setTimeout(() => this.connect(), this.backoff);
    this.backoff = Math.min(MAX_BACKOFF_MS, this.backoff * 2);
  }
}

/** One-off pairing (setup): pair_start, then the code typed by the person. */
export function pair(host: string, askCode: () => Promise<string>, name: string): Promise<string> {
  return new Promise((resolve, reject) => {
    const ws = new WebSocket(`ws://${host}/ws`);
    const fail = (e: Error) => { ws.close(); reject(e); };
    const timer = setTimeout(() => fail(new Error('пристрій не відповідає')), 180_000);
    ws.onerror = () => { clearTimeout(timer); reject(new Error(`не вдалося під'єднатися до ws://${host}/ws`)); };
    ws.onopen = async () => {
      ws.send(JSON.stringify({ t: 'pair_start' }));
      const code = (await askCode()).replace(/\D/g, '');
      ws.send(JSON.stringify({ t: 'pair', code, name }));
    };
    ws.onmessage = (ev) => {
      let m: any;
      try { m = JSON.parse(String(ev.data)); } catch { return; }
      if (m.t === 'paired' && typeof m.token === 'string') {
        clearTimeout(timer);
        ws.close();
        resolve(m.token);
      } else if (m.t === 'error') {
        clearTimeout(timer);
        fail(new Error(m.code === 'bad_code' ? 'невірний код' : `помилка пристрою: ${m.code}`));
      }
    };
  });
}

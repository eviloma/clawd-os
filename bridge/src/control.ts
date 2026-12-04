// Talking to the local daemon over 127.0.0.1, and starting it.
import { request } from 'node:http';
import { spawn } from 'node:child_process';

export function post(
  port: number, path: string, body: string, timeoutMs: number, method = 'POST',
): Promise<{ status: number; body: string }> {
  return new Promise((resolve, reject) => {
    const req = request(
      { host: '127.0.0.1', port, path, method, headers: { 'Content-Type': 'application/json' } },
      (res) => {
        let s = '';
        res.setEncoding('utf8');
        res.on('data', (c) => (s += c));
        res.on('end', () => resolve({ status: res.statusCode ?? 0, body: s }));
      },
    );
    req.setTimeout(timeoutMs, () => req.destroy(new Error('timeout')));
    req.on('error', reject);
    req.end(body);
  });
}

/** Starts `cli daemon` in the background (detached, no window). */
export function spawnDaemonFrom(cli: string) {
  spawn(process.execPath, [cli, 'daemon'], { detached: true, stdio: 'ignore', windowsHide: true }).unref();
}

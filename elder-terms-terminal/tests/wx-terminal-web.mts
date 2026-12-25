// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

import { strict as assert } from 'node:assert';
import { execFile, spawn, type ChildProcess } from 'node:child_process';
import { randomBytes } from 'node:crypto';
import { once } from 'node:events';
import {
  chmod,
  mkdtemp,
  mkdir,
  readFile,
  readdir,
  rm,
  writeFile,
} from 'node:fs/promises';
import { createServer, type RequestListener } from 'node:http';
import { createServer as createSecureServer } from 'node:https';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { promisify } from 'node:util';
import { createWebdavTestServer } from '../../elder-terms-file-transfer/tests/webdav-test-server.ts';

const exec = promisify(execFile);
const [binary, protocol, decision] = process.argv.slice(2);
const wine = binary.endsWith('.exe');
const folder = await mkdtemp(join(tmpdir(), 'wx-web-'));
const local = join(folder, 'local');
const profile = join(folder, 'connection.ini');
const prefix = wine ? 'Z:' : '';
const payload = randomBytes(168035);
const dav = protocol === 'webdav';
const name =
  decision === 'cancel' && dav
    ? 'cancel-upload.txt'
    : decision === 'collision'
      ? 'put-collision.txt'
      : '転送.bin';
const filename = join(local, name);
const encrypted = protocol === 'https';
const service = dav ? 'WebDAV' : protocol.toUpperCase();
const windows = async (title: string) => {
  const { stdout } = await exec(
    'xdotool',
    ['search', '--sync', '--onlyvisible', '--name', '^' + title + '$'],
    { timeout: 15000 }
  );
  await exec('xdotool', [
    'windowfocus',
    '--sync',
    stdout.trim().split('\n')[0],
  ]);
};
const keys = async (...items: string[]) => {
  await exec('xdotool', ['key', '--clearmodifiers', ...items]);
};

let client: ChildProcess | undefined;
const requests: string[] = [];
let received!: () => void;
const body = new Promise<void>((resolve) => {
  received = resolve;
});
const listener: RequestListener = (request, response) => {
  const url = decodeURIComponent(request.url ?? '');
  requests.push(url);
  const html = '<a href="inside.bin">inside</a>';
  if (url === '/pub/') {
    response.writeHead(200, { 'Content-Type': 'text/html; charset=utf-8' });
    response.end(
      (decision.startsWith('context-') ? '<a href="nested.html">nested</a>' : '') +
        '<a href="../unrelated.bin">outside</a><a href="' +
        encodeURIComponent(name) +
        '">download</a>'
    );
  } else if (url === '/pub/nested.html') {
    response.writeHead(200, {
      'Content-Type': decision === 'context-expand' ? 'text/plain' : 'text/html',
    });
    response.end(html);
  } else if (url === '/pub/inside.bin') {
    response.writeHead(200, { 'Content-Type': 'application/octet-stream' });
    response.end(payload);
  } else if (url === '/pub/' + name) {
    response.writeHead(200, {
      'Content-Type': 'application/octet-stream',
      'Content-Length': payload.length,
    });
    if (decision === 'cancel') {
      response.write(payload.subarray(0, 2048));
      received();
    } else response.end(payload);
  } else response.writeHead(404).end();
};

const startHttp = async () => {
  const key = join(folder, 'key');
  const cert = join(folder, 'cert');
  if (encrypted)
    await exec('openssl', [
      'req',
      '-newkey',
      'rsa:2048',
      '-x509',
      '-nodes',
      '-days',
      '1',
      '-subj',
      '/CN=localhost',
      '-addext',
      'subjectAltName=IP:127.0.0.1',
      '-keyout',
      key,
      '-out',
      cert,
    ]);
  const server = encrypted
    ? createSecureServer(
        { key: await readFile(key), cert: await readFile(cert) },
        listener
      )
    : createServer(listener);
  server.listen(0, '127.0.0.1');
  await once(server, 'listening');
  const addr = server.address();
  assert(addr && typeof addr !== 'string');
  return {
    port: addr.port,
    close: async () => {
      server.closeAllConnections();
      server.close();
      await once(server, 'close');
    },
  };
};
const storage = dav ? await createWebdavTestServer('none') : undefined;
const origin = storage ?? (await startHttp());
try {
  await mkdir(local);
  if (decision === 'readonly') await chmod(local, 0o555);
  const address = '127.0.0.1:' + origin.port;
  const settings = dav
    ? '[webdav]\nscheme=http\naddress=127.0.0.1\nport=' +
      origin.port +
      '\nbase_path=/dav/\nremote_directory=/\n'
    : '[http]\nbase_url=' + protocol + '://' + address + '/pub/\n';
  await writeFile(
    profile,
    '[general]\ntype=' +
      (dav ? 'webdav' : 'http') +
      '\n' +
      settings +
      'authentication=none\ncertificate_error_action=prompt\nlocal_directory=' +
      prefix +
      local +
      '\n'
  );
  if (storage) {
    storage.files.clear();
    storage.directories.delete('/dav/nested');
    await writeFile(filename, payload);
  }
  client = spawn(
    wine ? 'wine' : binary,
    [...(wine ? [binary] : []), '-c', prefix + profile],
    {
      env: {
        ...process.env,
        NO_AT_BRIDGE: '1',
        ...(wine ? {} : { HOME: folder }),
      },
      stdio: 'inherit',
    }
  );
  const ended = once(client, 'exit');
  if (encrypted) {
    await windows('Certificate verification');
    if (decision === 'reject') {
      await keys('Return');
      await windows('Transfer failed - HTTPS');
      assert.equal(requests.length, 0);
    } else await keys('Tab', 'Return');
  }
  if (decision !== 'reject') {
    await windows(service + ' - elder-terms');
    if (decision === 'context-directory' || decision === 'context-file') {
      const directory = decision === 'context-directory';
      await keys('ctrl+2', 'Home', 'shift+F10', directory ? 'd' : 'f');
      await windows('Downloaded - HTTP');
      const target = join(local, 'nested.html');
      if (directory) {
        assert.deepEqual(await readFile(join(target, 'inside.bin')), payload);
      } else {
        assert.equal(await readFile(target, 'utf8'), '<a href="inside.bin">inside</a>');
      }
      assert.equal(requests.includes('/pub/inside.bin'), directory);
      assert(!requests.includes('/unrelated.bin'));
    } else if (decision === 'context-expand') {
      await keys('ctrl+2', 'Home', 'shift+F10', 'e');
      await windows('/pub/nested.html - HTTP');
      assert(requests.includes('/pub/nested.html'));
      await keys('ctrl+2', 'Home', 'ctrl+d');
      await windows('Downloaded - HTTP');
      assert.deepEqual(await readFile(join(local, 'inside.bin')), payload);
      assert(requests.includes('/pub/inside.bin'));
      assert(!requests.includes('/unrelated.bin'));
    } else if (storage && (decision === 'cancel' || decision === 'collision')) {
      await keys('ctrl+1', 'Home', 'ctrl+u');
      if (decision === 'cancel') {
        await storage.uploadHeld;
        await keys('ctrl+k');
        await windows('Canceled - WebDAV');
      } else {
        if (!wine) {
          await windows('File transfer failed');
          await keys('Escape');
        }
        await windows('Transfer failed - WebDAV');
        assert.equal(
          [...storage.files.values()][0].content.toString(),
          'foreign temporary file'
        );
      }
      assert(!storage.files.has('/dav/' + name));
      assert(
        !storage.requests.some(
          (r) => r.method === 'MOVE' || r.method === 'DELETE'
        )
      );
    } else {
      if (storage) {
        await keys('ctrl+1', 'Home', 'ctrl+u');
        await windows('Uploaded - WebDAV');
        assert.deepEqual(storage.files.get('/dav/' + name)?.content, payload);
        assert.equal(storage.files.size, 1);
        assert.equal(
          storage.requests.find((r) => r.method === 'MOVE')?.overwrite,
          'F'
        );
        await rm(filename);
      }
      await keys('ctrl+2', 'Home', 'ctrl+d');
      if (decision === 'cancel') {
        await body;
        await keys('ctrl+k');
        await windows('Canceled - ' + service);
        assert.deepEqual(await readdir(local), []);
      } else if (decision === 'readonly') {
        if (!wine) {
          await windows('File transfer failed');
          await keys('Escape');
        }
        await windows('Transfer failed - ' + service);
        assert.deepEqual(await readdir(local), []);
        assert(requests.includes('/pub/'));
        assert(requests.includes('/pub/' + name));
      } else {
        await windows('Downloaded - ' + service);
        assert.deepEqual(await readFile(filename), payload);
        if (!storage) assert.deepEqual(requests, ['/pub/', '/pub/' + name]);
      }
    }
    assert(!requests.includes('/unrelated.bin'));
  }
  await keys('ctrl+w');
  assert.equal((await ended)[0], 0);
} catch (error) {
  console.error({
    requests,
    webdav: storage?.requests.map((r) => [r.method, r.url]),
  });
  throw error;
} finally {
  if (client?.exitCode === null) client.kill();
  await origin.close();
  await rm(folder, { recursive: true, force: true });
}

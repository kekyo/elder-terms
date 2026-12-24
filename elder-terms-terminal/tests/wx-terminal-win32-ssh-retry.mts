// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

import { execFile, spawn } from 'node:child_process';
import { once } from 'node:events';
import { mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { createServer, type Socket } from 'node:net';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { promisify } from 'node:util';
import { strict as assert } from 'node:assert';
import { startSshLatencyFixture } from '../../shared/tests/ssh-latency-fixture.mts';

const exec = promisify(execFile);
const binary = process.argv[2];
const directory = await mkdtemp(join(tmpdir(), 'wx-ssh-'));
const profile = join(directory, 'ssh.ini');
const hosts = join(directory, 'known_hosts');
const peer = join(directory, 'peer');
const marker = join(directory, 'connected');
const server = createServer();
const clients = new Set<Socket>();
server.on('connection', (socket) => {
  clients.add(socket);
  socket.on('close', () => clients.delete(socket));
  socket.on('error', () => socket.destroy());
});
const keys = async (...key: string[]) =>
  await exec('xdotool', ['key', '--clearmodifiers', ...key]);
const window = async (title: string) => {
  const result = await exec(
    'xdotool',
    ['search', '--onlyvisible', '--sync', '--name', '^' + title + '$'],
    { timeout: 12000 }
  );
  await exec('xdotool', [
    'windowfocus',
    '--sync',
    result.stdout.trim().split('\n')[0],
  ]);
};

try {
  await writeFile(
    peer,
    `#!/bin/sh
printf '\\033]2;ssh-peer\\007'
read -r line
echo "$line" >> "${marker}"
`,
    { mode: 0o700 }
  );
  const fixture = await startSshLatencyFixture(directory, [peer]);
  try {
    const configure = async (port: number) =>
      await writeFile(
        profile,
        `[general]
type=ssh
[ssh]
address=127.0.0.1
port=${port}
username=${fixture.username}
identity_file=Z:${fixture.clientKey}
`
      );
    await configure(fixture.port);
    // A valid but unrelated public key must never authorize this server.
    await writeFile(
      hosts,
      '[127.0.0.1]:' +
        fixture.port +
        ' ' +
        (await readFile(fixture.clientKey + '.pub', 'utf8'))
    );
    const child = spawn(
      'wine',
      [binary, '-c', 'Z:' + profile, '--test-ssh-known-hosts-file=Z:' + hosts],
      { stdio: ['ignore', 'ignore', 'pipe'] }
    );
    let errors = '';
    child.stderr.on('data', (data) => {
      errors += data;
    });
    const exited = once(child, 'exit');
    try {
      await window('Disconnected - elder-terms');
      assert.match(errors, /host key is unknown or has changed/);
      await writeFile(hosts, await readFile(fixture.knownHosts));
      for (const key of ['a', 'b']) {
        await keys('ctrl+shift+r');
        await window('ssh-peer');
        await keys(key, 'Return');
        await window('Disconnected - elder-terms');
      }
      assert.equal(await readFile(marker, 'utf8'), 'a\nb\n');

      // Leave the new connection waiting for a server identification line.
      server.listen(0, '127.0.0.1');
      await once(server, 'listening');
      const address = server.address();
      assert(address && typeof address !== 'string');
      await configure(address.port);
      const accepted = once(server, 'connection');
      await keys('ctrl+shift+r');
      const [pending] = await accepted;
      await window('elder-terms');
      const closed = once(pending, 'close');
      pending.resume();
      await keys('ctrl+shift+w');
      await closed;
      assert.equal((await exited)[0], 0);
    } catch (error) {
      console.error(errors);
      throw error;
    } finally {
      if (child.exitCode === null) child.kill();
      await exited;
    }
  } finally {
    await fixture.stop();
  }
} finally {
  for (const socket of clients) socket.destroy();
  server.close();
  await rm(directory, { recursive: true, force: true });
}

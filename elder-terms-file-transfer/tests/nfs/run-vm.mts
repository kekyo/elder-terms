// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { createServer } from 'node:http';
import { mkdir, writeFile } from 'node:fs/promises';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createNfsWireObserver } from './nfs-wire-observer.mts';
import { withSshGateway } from '../../../shared/tests/ssh-proxy-test-helper.mjs';

const directory = fileURLToPath(new URL('.', import.meta.url));
const root = resolve(directory, '../../..');
const vmDirectory = resolve(root, '.build/nfs-vm');
const wxTerminal = process.env.ELDER_NFS_WX_TERMINAL;
const evidence = resolve(
  root,
  wxTerminal ? '.build/nfs-wx-evidence' : '.build/nfs-evidence'
);
const driver =
  process.env.ELDER_NFS_PROBE ?? resolve(root, '.build/nfs/nfs-probe');
const clientDriver = resolve(dirname(driver), 'nfs-client-test');
const uiOnly = process.argv.includes('--ui-window-only');
const proxyOnly = process.argv.includes('--ssh-proxy-only');
const uiProxy = process.argv.includes('--ui-ssh-proxy');
const uiVersion = Number(
  process.argv
    .find((argument) => argument.startsWith('--ui-version='))
    ?.split('=')[1] ?? '3'
);
assert.ok([2, 3, 4].includes(uiVersion));
const run = async (
  command: string,
  args: string[],
  timeout = 60000,
  env: NodeJS.ProcessEnv = process.env
): Promise<string> => {
  const child = spawn(command, args, {
    stdio: ['ignore', 'pipe', 'pipe'],
    env,
  });
  let output = '';
  child.stdout.on('data', (bytes) => {
    output += bytes;
  });
  child.stderr.on('data', (bytes) => {
    output += bytes;
  });
  const watchdog = setTimeout(() => child.kill('SIGKILL'), timeout);
  try {
    const [status] = await once(child, 'exit');
    assert.equal(status, 0, `${command}: ${output}`);
    return output;
  } finally {
    clearTimeout(watchdog);
  }
};

if (!process.argv.includes('--isolated')) {
  await run('bash', [resolve(directory, 'prepare-vm.sh')], 600000);
  // A private rootless network namespace permits standard PORTMAP port 111
  // without privileged host ports or changing the host's networking settings.
  process.stdout.write(
    await run(
      'podman',
      [
        'unshare',
        'unshare',
        '--net',
        process.execPath,
        fileURLToPath(import.meta.url),
        '--isolated',
        ...(uiOnly ? ['--ui-window-only', `--ui-version=${uiVersion}`] : []),
        ...(proxyOnly ? ['--ssh-proxy-only'] : []),
        ...(uiProxy ? ['--ui-ssh-proxy'] : []),
      ],
      240000
    )
  );
} else {
  await run('ip', ['link', 'set', 'lo', 'up']);
  await mkdir(evidence, { recursive: true });
  const args = [
    '-enable-kvm',
    '-cpu',
    'host',
    '-m',
    '768',
    '-smp',
    '2',
    '-kernel',
    resolve(vmDirectory, 'kernel'),
    '-initrd',
    resolve(vmDirectory, 'initrd'),
    '-append',
    'root=/dev/vda rw console=ttyS0 init=/nfs-test-init net.ifnames=0',
    '-drive',
    `file=${resolve(vmDirectory, 'base.ext4')},format=raw,if=virtio,snapshot=on`,
    '-netdev',
    'user,id=nfs,hostfwd=tcp:127.0.0.1:111-:111,hostfwd=tcp:127.0.0.1:22049-:2049,hostfwd=tcp:127.0.0.1:22048-:20048,hostfwd=tcp:127.0.0.1:22022-:22',
    '-device',
    'virtio-net-pci,netdev=nfs',
    '-display',
    'none',
    '-serial',
    'stdio',
    '-no-reboot',
  ];
  const observer = await createNfsWireObserver();
  const control = createServer((request, response) => {
    if (request.method === 'POST' && request.url === '/pause')
      observer.pauseWritesAfter(uiVersion === 2 ? 8 : 1);
    else if (request.method === 'POST' && request.url === '/resume')
      observer.resumeWrites();
    response.setHeader('Content-Type', 'application/json');
    response.end(JSON.stringify({ waiting: observer.waitingWrites() }));
  });
  control.listen(0, '127.0.0.1');
  await once(control, 'listening');
  const controlAddress = control.address();
  assert.ok(controlAddress && typeof controlAddress !== 'string');
  const vm = spawn('qemu-system-x86_64', args, {
    stdio: ['ignore', 'pipe', 'pipe'],
  });
  const ended = once(vm, 'exit');
  let consoleOutput = '';
  const ready = new Promise<void>((resolveReady, reject) => {
    const collect = (bytes: Buffer) => {
      consoleOutput += bytes.toString();
      if (consoleOutput.includes('NFS_TEST_READY')) resolveReady();
      if (consoleOutput.includes('Kernel panic'))
        reject(new Error(consoleOutput));
    };
    vm.stdout.on('data', collect);
    vm.stderr.on('data', collect);
    vm.once('error', reject);
    vm.once('exit', () =>
      reject(new Error(`VM stopped before readiness: ${consoleOutput}`))
    );
  });
  const watchdog = setTimeout(() => vm.kill('SIGKILL'), 180000);
  const ssh = async (command: string): Promise<string> =>
    await run('ssh', [
      '-F',
      '/dev/null',
      '-i',
      resolve(vmDirectory, 'id_ed25519'),
      '-p',
      '22022',
      '-o',
      'StrictHostKeyChecking=no',
      '-o',
      'UserKnownHostsFile=/dev/null',
      '-o',
      'LogLevel=ERROR',
      'root@127.0.0.1',
      `set -e; ${command}`,
    ]);
  try {
    await ready;
    for (const version of uiOnly ? [uiVersion] : [2, 3, 4]) {
      const options =
        version === 2
          ? '-V 2 -N 3 -N 4'
          : version === 3
            ? '-N 2 -V 3 -N 4'
            : '-N 2 -N 3 -V 4 -N 4.1 -N 4.2';
      const state = await ssh(
        `rpc.nfsd 0; rpc.nfsd ${options} -U -G 10 -L 10 8; cat /proc/fs/nfsd/versions`
      );
      assert.match(state, new RegExp(`\\+${version}(?: |\\n)`));
      for (const other of [2, 3, 4].filter((value) => value !== version))
        assert.ok(
          !state.includes(`+${other}`),
          `Guest must serve only version ${version}: ${state}`
        );
      if (version === 4) {
        await ssh(
          'pkill -x rpc.mountd; rpc.mountd -N 2 -N 3; pkill -x rpcbind'
        );
        const services = await ssh('cat /proc/fs/nfsd/v4_end_grace; ss -lntu');
        assert.ok(
          !/:111\s|:20048\s/.test(services),
          `v4-only guest must not serve MOUNT/PORTMAP: ${services}`
        );
        // Test fixture has no clients to reclaim. The server exposes readiness,
        // so no fixed sleep or automatic replay of a failed OPEN is needed.
        await ssh(
          'test "$(cat /proc/fs/nfsd/v4_end_grace)" = Y || echo Y > /proc/fs/nfsd/v4_end_grace'
        );
      }
      await writeFile(resolve(evidence, `server-v${version}.txt`), state);
      if (uiOnly && wxTerminal) {
        const output = await run(
          'xvfb-run',
          [
            '-a',
            resolve(root, 'elder-terms-terminal/tests/wx-terminal-nfs.sh'),
            wxTerminal,
            String(version),
            resolve(vmDirectory, 'id_ed25519'),
            `http://127.0.0.1:${controlAddress.port}`,
          ],
          120000
        );
        process.stdout.write(output);
        assert.deepEqual(
          [
            ...new Set(
              observer.calls
                .filter((call) => call.program === 100003)
                .map((call) => call.version)
            ),
          ],
          [version]
        );
        continue;
      }
      if (uiOnly) {
        const output = await run(
          process.execPath,
          [
            resolve(root, 'node_modules/vitest/vitest.mjs'),
            'run',
            '--root',
            resolve(root, 'elder-terms-file-transfer'),
            uiProxy
              ? 'tests/nfs-proxy-window.test.ts'
              : 'tests/nfs-window.test.ts',
            '--testNamePattern',
            uiProxy
              ? `NFS v${version} through SSH proxy`
              : `NFS v${version} files`,
          ],
          180000,
          {
            ...process.env,
            ELDER_NFS_VM_ACTIVE: '1',
            ELDER_NFS_CONTROL: `http://127.0.0.1:${controlAddress.port}`,
          }
        );
        process.stdout.write(output);
        assert.deepEqual(
          [
            ...new Set(
              observer.calls
                .filter((call) => call.program === 100003)
                .map((call) => call.version)
            ),
          ],
          [version]
        );
        await writeFile(
          resolve(evidence, `window-v${version}-rpc.json`),
          JSON.stringify(observer.calls, null, 2)
        );
        continue;
      }
      for (const mode of ['discovery', 'fixed']) {
        await withSshGateway(
          resolve(root, '.build/shared/ssh-proxy-test-server'),
          evidence,
          async (gateway) => {
            const output = await run(
              resolve(
                root,
                '.build/elder-terms-file-transfer/nfs-ssh-proxy-test'
              ),
              [String(version), mode],
              60000,
              {
                ...process.env,
                ELDER_NFS_PROXY_PORT: String(gateway.port),
                ELDER_NFS_PROXY_KNOWN_HOSTS: gateway.knownHosts,
              }
            );
            assert.ok(
              gateway.requests.every(
                (request) => request.host === 'proxy-test.invalid'
              )
            );
            const ports = [
              ...new Set(gateway.requests.map((request) => request.port)),
            ].sort((a, b) => a - b);
            assert.deepEqual(
              ports,
              version === 4
                ? [mode === 'fixed' ? 22049 : 2049]
                : mode === 'fixed'
                  ? [22048, 22049]
                  : [111, 2049, 20048]
            );
            await writeFile(
              resolve(evidence, `ssh-proxy-v${version}-${mode}.log`),
              output
            );
            process.stdout.write(output);
          }
        );
      }
      if (proxyOnly) continue;
      for (const encoding of ['UTF-8', 'CP932', 'SHIFT-JIS', 'EUC-JP']) {
        for (const fixed of version === 4 ? [false] : [false, true]) {
          observer.calls.length = 0;
          const output = await run(driver, [
            String(version),
            '127.0.0.1',
            version === 4 ? '/public' : '/srv/public',
            fixed ? '2049' : '0',
            fixed ? '20048' : '0',
            encoding,
            'fixture',
          ]);
          const label = `v${version}-${encoding}-${fixed ? 'fixed' : 'discovery'}`;
          await writeFile(resolve(evidence, `${label}.log`), output);
          await writeFile(
            resolve(evidence, `${label}-rpc.json`),
            JSON.stringify(observer.calls, null, 2)
          );
          assert.deepEqual(observer.errors, []);
          const nfsCalls = observer.calls.filter(
            (call) => call.program === 100003
          );
          const mountCalls = observer.calls.filter(
            (call) => call.program === 100005
          );
          assert.ok(nfsCalls.length > 0, 'A real NFS request must be observed');
          assert.deepEqual(
            [...new Set(nfsCalls.map((call) => call.version))],
            [version]
          );
          assert.deepEqual(
            [...new Set(mountCalls.map((call) => call.version))],
            version === 4 ? [] : [version === 2 ? 1 : 3]
          );
          if (version === 4)
            assert.deepEqual(
              [
                ...new Set(
                  nfsCalls
                    .filter((call) => call.procedure === 1)
                    .map((call) => call.minor)
                ),
              ],
              [0]
            );
          assert.match(output, new RegExp(`PASS NFS ${version} ${encoding}`));
          console.log(`PASS ${label}`);
        }
      }
      if (version === 2) {
        const guards = await run(clientDriver, ['--v2-upload-guards']);
        await writeFile(
          resolve(evidence, 'client-v2-upload-guards.log'),
          guards
        );
        assert.match(guards, /PASS v2 upload ownership and commit guards/);
        for (const fault of [
          'nospace',
          'short',
          'disconnect',
          'cancel',
        ] as const) {
          if (fault !== 'cancel') observer.failV2Write(fault);
          const failure = await run(clientDriver, [`--v2-write-${fault}`]);
          await writeFile(
            resolve(evidence, `client-v2-write-${fault}.log`),
            failure
          );
          assert.match(failure, /PASS v2 interrupted write/);
        }
        observer.loseCreateReply();
        const lost = await run(clientDriver, ['--lost-create', '2']);
        await writeFile(resolve(evidence, 'client-v2-lost-create.log'), lost);
        assert.match(lost, /PASS lost CREATE/);
        await ssh(
          'mkdir -p /srv/public/pages /srv/public/limits; for item in $(seq 1 600); do touch /srv/public/pages/item-$item; done; truncate -s 4294967295 /srv/public/limits/at-limit; truncate -s 4294967296 /srv/public/limits/too-large'
        );
        const boundaries = await run(clientDriver, ['--v2-boundaries']);
        await writeFile(
          resolve(evidence, 'client-v2-boundaries.log'),
          boundaries
        );
        assert.match(boundaries, /PASS v2 directory and size boundary/);
        observer.repeatV2Cookie();
        const cookie = await run(clientDriver, ['--v2-cookie']);
        await writeFile(resolve(evidence, 'client-v2-cookie.log'), cookie);
        assert.match(cookie, /PASS v2 directory and size boundary/);
        observer.limitV2Reads(2);
        for (const encoding of ['UTF-8', 'CP932', 'SHIFT-JIS', 'EUC-JP']) {
          observer.calls.length = 0;
          const output = await run(clientDriver, [encoding, '2']);
          assert.match(output, /PASS NFS client 2/);
          assert.ok(
            observer.calls
              .filter((call) => call.program === 100003)
              .every((call) => call.version === 2)
          );
          await writeFile(
            resolve(evidence, `client-v2-${encoding}.log`),
            output
          );
          console.log(`PASS client-v2-${encoding}`);
        }
        observer.limitV2Reads(8192);
      }
      if (version === 2 || version === 3) {
        observer.rejectExports(true);
        try {
          const output = await run(clientDriver, [
            '--known-exports',
            String(version),
          ]);
          await writeFile(
            resolve(evidence, `client-v${version}-known-exports.log`),
            output
          );
          assert.match(output, /PASS NFS configured exports/);
          console.log(
            'PASS configured exports after discovery rejection, permissions, and handle cleanup'
          );
        } finally {
          observer.rejectExports(false);
        }
      }
      if (version === 3 || version === 4) {
        observer.loseCreateReply();
        const lost = await run(clientDriver, [
          '--lost-create',
          String(version),
        ]);
        await writeFile(
          resolve(evidence, `client-v${version}-lost-create.log`),
          lost
        );
        assert.match(lost, /PASS lost CREATE/);
        if (version === 4) {
          observer.omitV4Limits(true);
          try {
            const optionalLimits = await run(clientDriver, ['UTF-8', '4']);
            await writeFile(
              resolve(evidence, 'client-v4-optional-limits.log'),
              optionalLimits
            );
            assert.match(optionalLimits, /PASS NFS client 4/);
          } finally {
            observer.omitV4Limits(false);
          }
          observer.rejectV4Name(Buffer.from('8b9194db955c', 'hex'));
          const rejected = await run(clientDriver, ['--reject-name']);
          await writeFile(
            resolve(evidence, 'client-v4-rejected-name.log'),
            rejected
          );
          assert.match(rejected, /PASS v4 filename rejection/);
          observer.rejectNamespaceListing();
          const output = await run(clientDriver, ['--known-exports', '4']);
          await writeFile(
            resolve(evidence, 'client-v4-known-paths.log'),
            output
          );
          assert.match(output, /PASS NFS configured exports/);
          console.log(
            'PASS v4 registered paths, permissions, and handle cleanup'
          );
        }
        for (const encoding of ['UTF-8', 'CP932', 'SHIFT-JIS', 'EUC-JP']) {
          observer.calls.length = 0;
          const output = await run(clientDriver, [encoding, String(version)]);
          await writeFile(
            resolve(evidence, `client-v${version}-${encoding}.log`),
            output
          );
          assert.deepEqual(observer.errors, []);
          assert.deepEqual(
            [
              ...new Set(
                observer.calls
                  .filter((call) => call.program === 100003)
                  .map((call) => call.version)
              ),
            ],
            [version]
          );
          if (version === 4) {
            assert.ok(observer.calls.every((call) => call.program === 100003));
            assert.ok(
              observer.calls.every(
                (call) => call.procedure !== 1 || call.minor === 0
              )
            );
          }
          assert.match(output, new RegExp(`PASS NFS client ${version}`));
          console.log(`PASS client-v${version}-${encoding}`);
        }
      }
      if (version === 3) {
        await ssh(
          "sed -i '/^\\/srv\\/public /s/,insecure,/,secure,/' /etc/exports; exportfs -ra"
        );
        const parameters = [
          '3',
          '127.0.0.1',
          '/srv/public',
          '22049',
          '22048',
          'UTF-8',
          'fixture',
        ];
        const secureOutput = await run(driver, parameters);
        await writeFile(resolve(evidence, 'reserved-port.log'), secureOutput);
        await assert.rejects(
          async () =>
            await run('setpriv', [
              '--bounding-set=-net_bind_service',
              driver,
              ...parameters,
            ]),
          /denied|ACCES/i
        );
        await ssh(
          "sed -i '/^\\/srv\\/public /s/,secure,/,insecure,/' /etc/exports; exportfs -ra"
        );
        console.log(
          'PASS reserved source port with capability; denied without capability'
        );
      }
    }
  } finally {
    control.closeAllConnections();
    await new Promise<void>((resolve) => control.close(() => resolve()));
    await observer.close();
    clearTimeout(watchdog);
    vm.kill('SIGTERM');
    await ended;
    await writeFile(resolve(evidence, 'console.log'), consoleOutput);
  }
}

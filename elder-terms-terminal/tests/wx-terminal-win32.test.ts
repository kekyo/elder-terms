// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

import { execFile } from 'node:child_process';
import { mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join, win32 } from 'node:path';
import { promisify } from 'node:util';
import { connectRemoteAgent, type AppWindow } from 'agent-rover';
import { PNG } from 'pngjs';
import { expect, it } from 'vitest';

const directory = process.env.ELDER_TERMS_WIN32_DIR;
const executable = 'elder-terms-terminal-win32.exe';
const timeoutMs = 15000;

const connect = async () => {
  for (;;) {
    try {
      return await connectRemoteAgent({
        section: 'win11',
        timeoutMs: 30000,
        retry: false,
      });
    } catch (error) {
      if (!(
        error instanceof Error &&
        'code' in error &&
        error.code === 'AGENT_BUSY'
      )) {
        throw error;
      }
      await new Promise((resolve) => setTimeout(resolve, 10000));
    }
  }
};

it.runIf(directory)(
  'edits profiles, preserves ConPTY, reconnects TELNET, moves SSH during SFTP and downloads HTTP data on Windows',
  async () => {
    if (!directory) throw new Error('Missing Win32 build directory');
    const agent = await connect();
    try {
      const remote = await agent.files.mkdtemp('elder-terms-wx-');
      try {
        for (const name of [
          executable,
          'green-on.png',
          'green-off.png',
          'libcardio.dll',
          'libglib-2.0-0.dll',
          'libintl-8.dll',
          'libiconv-2.dll',
          'libpcre2-8-0.dll',
          'libssh.dll',
          'libcrypto-4-x64.dll',
          'libssl-4-x64.dll',
          'libcurl-4.dll',
          'libbrotlidec.dll',
          'libbrotlicommon.dll',
          'libssh2-1.dll',
          'libnghttp2-14.dll',
          'libnghttp3-9.dll',
          'libngtcp2-16.dll',
          'libngtcp2_crypto_ossl-0.dll',
          'libpsl-5.dll',
          'libidn2-0.dll',
          'libunistring-5.dll',
          'libzstd.dll',
          'zlib1.dll',
          'libxml2-16.dll',
          'libsmb2.dll',
          'elder-terms-smb1-worker.exe',
          'libdsm.dll',
          'libnfs.dll',
          'libtasn1-6.dll',
          'libwinpthread-1.dll',
          'libz-1.dll',
          'libgcc_s_seh-1.dll',
          'libstdc++-6.dll',
          'wxbase32u_gcc_custom.dll',
          'wxmsw32u_core_gcc_custom.dll',
        ]) {
          await agent.files.writeFile(
            win32.join(remote, name),
            await readFile(join(directory, name))
          );
        }
        const profile = win32.join(remote, '端末 接続.ini');
        await agent.files.writeFile(
          profile,
          Buffer.from(
            '[general]\ntype=local\n[local]\ncommand_line=cmd.exe /D /V:ON\nterminal_type=vt100\n'
          )
        );
        const child = await agent.processes.launchManaged({
          path: win32.join(remote, executable),
          arguments: ['-c', profile],
          workingDirectory: remote,
          createNoWindow: true,
          captureStderr: true,
        });
        try {
          const window = async (title?: string) =>
            await child.waitForWindow(
              { processId: child.id, visible: true, title },
              { timeoutMs }
            );
          const focus = async (frame: AppWindow) => {
            await frame.activate();
            expect((await frame.refresh()).active).toBe(true);
            const component = (await frame.descendants()).find(
              (w) => w.focused && w.className === 'boxrig_terminal_component'
            );
            if (!component) throw new Error('No focused terminal control');
            expect(frame.dpiAwareness).toBe('per-monitor-v2');
            expect(component.dpiAwareness).toBe('per-monitor-v2');
            expect(component.dpi).toBe(frame.dpi);
            return component;
          };
          const paste = async (
            frame: AppWindow,
            text: string,
            title: string
          ) => {
            await focus(frame);
            await agent.clipboard.withText(text, async () => {
              await agent.keyboard.press('v', {
                modifiers: ['Control', 'Shift'],
              });
              await agent.keyboard.press('Enter');
              await window(title);
            });
          };

          const grid = async (frame: AppWindow, title: string) => {
            await paste(
              frame,
              'powershell.exe -NoProfile -Command "[Console]::WindowWidth; [Console]::WindowHeight" >grid.txt & title ' +
                title,
              title
            );
            const report = await agent.files.readFile(
              win32.join(remote, 'grid.txt')
            );
            const dimensions = report
              .toString()
              .trim()
              .split(/\s+/)
              .map(Number);
            expect(dimensions).toHaveLength(2);
            expect(dimensions.every((value) => value > 0)).toBe(true);
            return dimensions;
          };
          const original = await window();
          const initial = await grid(original, 'measured');
          // Delayed variable expansion is enabled by /V:ON in this profile.
          await paste(original, 'set ET33=保持&title !TERM!', 'vt100');
          await focus(original);
          await agent.keyboard.press('F6');
          await original.waitForClosed({ timeoutMs });
          const moved = await window();
          expect(moved.id).not.toBe(original.id);
          expect(moved.title).toBe('vt100');
          await moved.setBounds({ ...moved.bounds, width: 920, height: 630 });
          await moved.waitForStableBounds({ timeoutMs });
          const resized = await grid(moved, 'resized');
          expect(resized[0]).toBeGreaterThan(initial[0]);
          expect(resized[1]).toBeGreaterThan(initial[1]);
          await paste(moved, 'title %ET33%', '保持');

          // Select the first word of the banner printed before moving.
          const { bounds } = await focus(moved);
          await agent.clipboard.withText('unchanged', async () => {
            const firstCell = async () => {
              const capture = await moved.screenshot();
              const png = PNG.sync.read(capture.image);
              const x = bounds.x - capture.visibleBounds.x + 2;
              const y = bounds.y - capture.visibleBounds.y;
              const offset = (y * png.width + x) * 4;
              return png.data.readUInt32BE(offset);
            };
            const background = await firstCell();
            const start = { x: bounds.x + 2, y: bounds.y + 7 };
            await agent.mouse.drag(start, { ...start, x: bounds.x + 61 });
            await expect
              .poll(firstCell, { timeout: timeoutMs })
              .not.toBe(background);
            await agent.keyboard.press('c', {
              modifiers: ['Control', 'Shift'],
            });
            // Wait for the shell to handle the next command before opening
            // the clipboard. Polling it can lock it against the copy itself.
            for (const key of [
              't',
              'i',
              't',
              'l',
              'e',
              'Space',
              'o',
              'k',
              'Enter',
            ])
              await agent.keyboard.press(key);
            await window('ok');
            expect(await agent.clipboard.readText()).toBe('Microsoft');
          });

          const exerciseTabs = async () => {
            await focus(moved);
            await agent.keyboard.press('F7');
            const compact = await grid(moved, 'compact');
            expect(compact[0]).toBe(resized[0]);
            expect(compact[1]).toBeGreaterThan(resized[1]);
            await agent.keyboard.press('F7');
            expect(await grid(moved, 'ok')).toEqual(resized);

            // The second pseudoconsole must own a different environment and
            // stay usable when its neighbor detaches, returns and then closes.
            await focus(moved);
            await agent.keyboard.press('t', {
              modifiers: ['Control', 'Shift'],
            });
            await expect
              .poll(async () => (await moved.refresh()).title, {
                timeout: timeoutMs,
              })
              .not.toBe('ok');
            await paste(moved, 'set ET33=second&title !ET33!', 'second');
            await agent.keyboard.press('Tab', { modifiers: ['Control'] });
            await window('ok');
            await paste(moved, 'title !ET33!', '保持');
            await agent.keyboard.press('F6');
            expect((await window('second')).id).toBe(moved.id);
            const detached = await window('保持');
            expect(detached.id).not.toBe(moved.id);
            await paste(detached, 'title away-!ET33!', 'away-保持');
            await agent.keyboard.press('F6');
            await detached.waitForClosed({ timeoutMs });
            expect((await window('away-保持')).id).toBe(moved.id);
            await paste(moved, 'title back-!ET33!', 'back-保持');
            await agent.keyboard.press('w', {
              modifiers: ['Control', 'Shift'],
            });
            expect((await window('second')).id).toBe(moved.id);
            await paste(moved, 'title remaining-!ET33!', 'remaining-second');
          };
          const video = process.env.ELDER_WX_WIN32_VIDEO;
          if (video) {
            const [recording] = await Promise.all([
              moved.recordVideo(6500, video, { fps: 30 }),
              exerciseTabs(),
            ]);
            expect(recording.frameCount).toBeGreaterThan(1);
          } else await exerciseTabs();
          // While ConPTY is receiving output, each key toggles a fixed block
          // on row one. Include the remote input and screenshot costs.
          const load = [
            '[Console]::Clear(); $n=0;',
            'for ($i=0; $i -le 12; $i++) {',
            '  [Console]::SetCursorPosition(0,0);',
            "  [Console]::BackgroundColor=@('Green','Yellow')[$i%2];",
            "  [Console]::Write('        '); [Console]::ResetColor();",
            "  [Console]::Title='sample-'+$i;",
            '  while (-not [Console]::KeyAvailable) {',
            '    [Console]::SetCursorPosition(0,2);',
            "    [Console]::Write('update '+$n++); Start-Sleep -Milliseconds 10",
            '  };',
            "  if ([Console]::ReadKey($true).KeyChar -ne 'k') {exit 1}",
            '};',
            'Set-Content -Encoding ASCII updates.txt $n',
          ].join(' ');
          await paste(
            moved,
            'powershell.exe -NoProfile -Command "' +
              load +
              '" && title load-complete',
            'sample-0'
          );
          const control = await focus(moved);
          const marker = async () => {
            const shot = await moved.screenshot();
            const png = PNG.sync.read(shot.image);
            const x = control.bounds.x - shot.visibleBounds.x + 9;
            const y = control.bounds.y - shot.visibleBounds.y + 6;
            return png.data.readUInt32BE((y * png.width + x) * 4);
          };
          const samples: number[] = [];
          let prior = await marker();
          for (let i = 1; i <= 12; ++i) {
            const start = performance.now();
            await agent.keyboard.press('k');
            let current = await marker();
            while (current === prior && performance.now() - start < timeoutMs)
              current = await marker();
            samples.push(performance.now() - start);
            expect(current).not.toBe(prior);
            prior = current;
            await window('sample-' + i);
          }
          await agent.keyboard.press('k');
          await window('load-complete');
          const updates = Number(
            (
              await agent.files.readFile(win32.join(remote, 'updates.txt'))
            ).toString()
          );
          expect(updates).toBeGreaterThan(0);
          const report = process.env.ELDER_WX_WIN32_LATENCY_REPORT;
          if (report)
            await writeFile(
              report,
              JSON.stringify({ updates, samplesMs: samples })
            );
          for (const key of ['e', 'x', 'i', 't', 'Enter']) {
            await agent.keyboard.press(key);
          }
          const result = await child.waitForExit({ timeoutMs });
          expect(result.root.exitCode, await child.stderrText()).toBe(0);
          expect(await child.stderrText()).toBe('');
        } finally {
          await child.releaseAsync({ timeoutMs });
        }

        // Only this Windows loopback peer can supply the download. It releases
        // the first read after receiving input on the moved shell channel.
        const keys = await mkdtemp(join(tmpdir(), 'elder-ssh-'));
        try {
          for (const name of ['client', 'host']) {
            await promisify(execFile)('ssh-keygen', [
              '-q',
              '-t',
              'ed25519',
              '-N',
              '',
              '-f',
              join(keys, name),
            ]);
          }
          for (const name of ['host', 'client', 'client.pub']) {
            await agent.files.writeFile(
              win32.join(remote, name),
              await readFile(join(keys, name))
            );
          }
          const serverPath = win32.join(remote, 'wx-ssh-peer.exe');
          await agent.files.writeFile(
            serverPath,
            await readFile(join(directory, 'wx-ssh-peer.exe'))
          );
          const ssh = await agent.processes.launchManaged({
            path: serverPath,
            workingDirectory: remote,
            createNoWindow: true,
            captureStdout: true,
            captureStderr: true,
          });
          try {
            await expect
              .poll(async () => (await ssh.stdoutText()).trim(), {
                timeout: timeoutMs,
              })
              .toMatch(/^\d+$/);
            const port = (await ssh.stdoutText()).trim();
            const hosts = win32.join(remote, 'known_hosts');
            await agent.files.writeFile(
              hosts,
              Buffer.from(
                '[127.0.0.1]:' +
                  port +
                  ' ' +
                  (await readFile(join(keys, 'host.pub'), 'utf8'))
              )
            );
            await agent.files.writeFile(
              profile,
              Buffer.from(
                '[general]\ntype=ssh\n[ssh]\naddress=127.0.0.1\nport=' +
                  port +
                  '\nusername=test\nidentity_file=' +
                  win32.join(remote, 'client').replace(/\\/g, '/') +
                  '\nterminal_type=xterm-256color\n'
              )
            );
            const term = await agent.processes.launchManaged({
              path: win32.join(remote, executable),
              arguments: [
                '-c',
                profile,
                '--test-ssh-known-hosts-file=' + hosts,
              ],
              workingDirectory: remote,
              createNoWindow: true,
              captureStderr: true,
            });
            try {
              const find = async (title: string, active: boolean | undefined) =>
                await term.waitForWindow(
                  { processId: term.id, visible: true, title, active },
                  { timeoutMs }
                );
              const switchTo = async (title: string) => {
                if (!(await find(title, undefined)).active) {
                  // Windows can deny SetForegroundWindow across processes.
                  await agent.keyboard.press('Tab', { modifiers: ['Alt'] });
                }
                return await find(title, true);
              };
              await (await find('ready', undefined)).activate();
              await agent.keyboard.press('x');
              await find('before', undefined);
              await agent.keyboard.press('f', {
                modifiers: ['Control', 'Shift'],
              });
              await (await find('SFTP - elder-terms', undefined)).activate();
              await agent.keyboard.press('2', { modifiers: ['Control'] });
              await agent.keyboard.press('Home');
              await agent.keyboard.press('d', { modifiers: ['Control'] });
              const original = await switchTo('pending');
              await agent.keyboard.press('F6');
              await original.waitForClosed({ timeoutMs });
              await (await find('pending', undefined)).activate();
              await agent.keyboard.press('y');
              await find('continued', undefined);
              await switchTo('Downloaded - SFTP');
              const file = win32.join(remote, '転送.bin');
              expect(
                Buffer.compare(
                  await agent.files.readFile(file),
                  Buffer.alloc(69023, 'x')
                )
              ).toBe(0);
              await agent.keyboard.press('w', { modifiers: ['Control'] });
              await find('continued', true);
              await agent.keyboard.press('w', {
                modifiers: ['Control', 'Shift'],
              });
              expect(
                (await term.waitForExit({ timeoutMs })).root.exitCode
              ).toBe(0);
              expect(await term.stderrText()).toBe('');
              expect((await ssh.waitForExit({ timeoutMs })).root.exitCode).toBe(
                0
              );
              expect(await ssh.stderrText()).toBe('');
              await agent.files.remove(file);
            } finally {
              await term.releaseAsync({ timeoutMs });
            }
          } finally {
            await ssh.releaseAsync({ timeoutMs });
          }
        } finally {
          await rm(keys, { recursive: true });
        }

        // Keep this fixture and all traffic on the Windows loopback interface.
        const peer = await agent.processes.launchManaged({
          path: 'powershell.exe',
          workingDirectory: remote,
          createNoWindow: true,
          captureStdout: true,
          captureStderr: true,
          arguments: [
            '-NoProfile',
            '-NonInteractive',
            '-Command',
            `$ErrorActionPreference = 'Stop'
$listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
$listener.Start()
try {
  [Console]::WriteLine($listener.LocalEndpoint.Port)
  foreach ($stage in 'first','second') {
    $client = $listener.AcceptTcpClient()
    try {
      $stream = $client.GetStream()
      $stream.ReadTimeout = 20000
      $title = [Text.Encoding]::ASCII.GetBytes(([char]27).ToString()+']2;'+$stage+[char]7)
      $stream.Write($title,0,$title.Length)
      do {
        $byte = $stream.ReadByte()
        if ($byte -lt 0) {throw 'Missing terminal input'}
        if ($byte -eq 98) { $stream.WriteByte(7) }
      } until ($byte -eq 106)
      [Console]::WriteLine($stage)
    } finally { $client.Dispose() }
  }
} finally { $listener.Stop() }`,
          ],
        });
        try {
          await expect
            .poll(async () => (await peer.stdoutText()).trim(), {
              timeout: timeoutMs,
            })
            .toMatch(/^\d+$/);
          const port = Number((await peer.stdoutText()).trim());
          await agent.files.writeFile(
            profile,
            Buffer.from(
              '[general]\ntype=telnet\n[telnet]\naddress=127.0.0.1\nport=' +
                port +
                '\n'
            )
          );
          const network = await agent.processes.launchManaged({
            path: win32.join(remote, executable),
            arguments: ['-c', profile],
            workingDirectory: remote,
            createNoWindow: true,
            captureStderr: true,
          });
          try {
            const find = async (title: string) =>
              await network.waitForWindow(
                { processId: network.id, title, visible: true },
                { timeoutMs }
              );
            const shortcut = async (key: string) =>
              await agent.keyboard.press(key, {
                modifiers: ['Control', 'Shift'],
              });
            for (const stage of ['first', 'second']) {
              const original = await find(stage);
              await original.activate();
              await agent.keyboard.press('F6');
              await original.waitForClosed({ timeoutMs });
              await (await find(stage)).activate();
              await agent.keyboard.press('b');
              await find('[BEL] ' + stage);
              await find(stage);
              await agent.keyboard.press('j');
              await (await find('Disconnected - elder-terms')).activate();
              await shortcut(stage === 'first' ? 'r' : 'w');
            }
            expect(
              (await network.waitForExit({ timeoutMs })).root.exitCode
            ).toBe(0);
            expect(await network.stderrText()).toBe('');
            expect((await peer.waitForExit({ timeoutMs })).root.exitCode).toBe(
              0
            );
            expect((await peer.stdoutText()).trim().split(/\s+/)).toEqual([
              String(port),
              'first',
              'second',
            ]);
          } finally {
            await network.releaseAsync({ timeoutMs });
          }
        } finally {
          await peer.releaseAsync({ timeoutMs });
        }

        const server = await agent.processes.launchManaged({
          path: 'powershell.exe',
          workingDirectory: remote,
          createNoWindow: true,
          captureStdout: true,
          captureStderr: true,
          arguments: [
            '-NoProfile',
            '-NonInteractive',
            '-Command',
            `$ErrorActionPreference = 'Stop'
$listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
$listener.Start()
try {
  [Console]::WriteLine($listener.LocalEndpoint.Port)
  do {
    $client = $listener.AcceptTcpClient()
    try {
      $stream = $client.GetStream()
      $stream.ReadTimeout = 20000
      $reader = [IO.StreamReader]::new($stream)
      $request = $reader.ReadLine()
      while ($reader.ReadLine()) {}
      $download = $request -match '^GET /%E8%BB%A2%E9%80%81.bin '
      if ($download) {
        $type = 'application/octet-stream'
        $body = 'Windows transfer'
      } else {
        $type = 'text/html'
        $body = '<a href=%E8%BB%A2%E9%80%81.bin>file</a>'
      }
      $crlf = [Environment]::NewLine
      $headers = 'HTTP/1.1 200 OK'+$crlf+'Connection: close'+$crlf+'Content-Type: '+$type+$crlf+'Content-Length: '+$body.Length+$crlf+$crlf
      $data = [Text.Encoding]::ASCII.GetBytes($headers+$body)
      $stream.Write($data,0,$data.Length)
    } finally { $client.Dispose() }
  } until ($download)
} finally { $listener.Stop() }`,
          ],
        });
        try {
          await expect
            .poll(async () => (await server.stdoutText()).trim(), {
              timeout: timeoutMs,
            })
            .toMatch(/^\d+$/);
          const port = Number((await server.stdoutText()).trim());
          await agent.files.writeFile(
            profile,
            Buffer.from(
              '[general]\ntype=http\n[http]\nbase_url=http://127.0.0.1:' +
                port +
                '/\nauthentication=none\nlocal_directory=' +
                remote.replace(/\\/g, '/') +
                '\n'
            )
          );
          const browser = await agent.processes.launchManaged({
            path: win32.join(remote, executable),
            arguments: ['-c', profile],
            workingDirectory: remote,
            createNoWindow: true,
            captureStderr: true,
          });
          try {
            const find = async (title: string) =>
              await browser.waitForWindow(
                { processId: browser.id, title, visible: true },
                { timeoutMs }
              );
            await (await find('HTTP - elder-terms')).activate();
            await agent.keyboard.press('2', { modifiers: ['Control'] });
            await agent.keyboard.press('Home');
            await agent.keyboard.press('d', { modifiers: ['Control'] });
            await find('Downloaded - HTTP');
            expect(
              (
                await agent.files.readFile(win32.join(remote, '転送.bin'))
              ).toString()
            ).toBe('Windows transfer');
            await agent.keyboard.press('w', { modifiers: ['Control'] });
            expect(
              (await browser.waitForExit({ timeoutMs })).root.exitCode
            ).toBe(0);
            expect(
              (await server.waitForExit({ timeoutMs })).root.exitCode
            ).toBe(0);
            expect(await browser.stderrText()).toBe('');
          } finally {
            await browser.releaseAsync({ timeoutMs });
          }
        } finally {
          await server.releaseAsync({ timeoutMs });
        }

        await agent.files.writeFile(
          win32.join(remote, 'global.ini'),
          Buffer.from(
            '[general]\nstartup_mode=tray\nopen_application=ctrl+alt+f9\n'
          )
        );
        const launcher = await agent.processes.launchManaged({
          path: win32.join(remote, executable),
          arguments: ['--launcher', remote],
          workingDirectory: remote,
          createNoWindow: true,
          captureStderr: true,
        });
        try {
          const find = async (title: string) =>
            await launcher.waitForWindow(
              { processId: launcher.id, visible: true, title },
              { timeoutMs }
            );
          const control = async (key: string) =>
            await agent.keyboard.press(key, { modifiers: ['Control'] });
          const showFromTray = async () => {
            const title = 'New connection - elder-terms';
            await launcher.waitForWindow(
              { processId: launcher.id, visible: false, title },
              { timeoutMs }
            );
            await agent.keyboard.press('F9', { modifiers: ['Control', 'Alt'] });
            return await find(title);
          };
          const initial = await showFromTray();
          await initial.activate();
          await agent.keyboard.press('F4', { modifiers: ['Alt'] });
          const frame = await showFromTray();
          await frame.activate();
          await frame.setBounds({ ...frame.bounds, width: 560, height: 370 });
          await control('1');
          await agent.keyboard.pasteText('新しい 接続');
          await control('2');
          await agent.keyboard.pasteText("cmd '");
          await control('s');
          await find('Invalid settings - elder-terms');
          await control('2');
          await control('a');
          await agent.keyboard.pasteText('cmd.exe /D /V:ON');
          await control('s');
          const title = '新しい 接続 - elder-terms';
          await find(title);
          await control('3');
          await control('a');
          await agent.keyboard.pasteText('vt220');
          await control('s');
          await find(title);
          const ini = await agent.files.readFile(
            win32.join(remote, 'connections', '新しい 接続.ini')
          );
          expect(ini.toString()).toContain('terminal_type=vt220');
          await control('r');
          await agent.keyboard.press('F5');
          const terminal = await launcher.waitForWindow(
            {
              processId: launcher.id,
              visible: true,
              active: true,
              titleRegex: /^(?!新しい 接続 - elder-terms$).+/,
            },
            { timeoutMs }
          );
          expect((await frame.refresh()).visible).toBe(true);
          await terminal.activate();
          await agent.clipboard.withText('title !TERM!', async () => {
            await agent.keyboard.press('v', {
              modifiers: ['Control', 'Shift'],
            });
            await agent.keyboard.press('Enter');
            await find('vt220');
          });
          await agent.keyboard.press('w', { modifiers: ['Control', 'Shift'] });
          await (await find(title)).activate();
          // Exercise each remote editor without contacting a real device.
          for (const [index, kind, field, value, replacement] of [
            [1, 'ssh', 'address', 'one.example', 'two.example'],
            [2, 'telnet', 'address', 'one.example', 'two.example'],
            [3, 'serial', 'device', 'COM77', 'COM78'],
            [4, 'ftp', 'address', 'one.example', 'two.example'],
            [
              5,
              'http',
              'base_url',
              'https://one.example/',
              'https://two.example/',
            ],
          ] as const) {
            const name = kind + ' 接続';
            const target = win32.join(remote, 'connections', name + '.ini');
            await control('n');
            await find('New connection - elder-terms');
            await control('1');
            await agent.keyboard.pasteText(name);
            for (let choice = 0; choice < index; ++choice) {
              await control('4');
              await agent.keyboard.press('Down');
            }
            await control('2');
            await control('a');
            await agent.keyboard.pasteText(value);
            if (kind === 'ssh') {
              await control('3');
              await control('a');
              await agent.keyboard.pasteText('70000');
              await control('s');
              await find('Invalid settings - elder-terms');
              await control('3');
              await control('a');
              await agent.keyboard.pasteText('2222');
            }
            await control('s');
            await find(name + ' - elder-terms');
            const first = (await agent.files.readFile(target)).toString();
            expect(first).toContain('type=' + kind);
            expect(first).toContain(field + '=' + value);
            if (kind === 'ssh') expect(first).toContain('port=2222');
            await control('r');
            await control('2');
            await control('a');
            await agent.keyboard.pasteText(replacement);
            await find('* ' + name + ' - elder-terms');
            await control('s');
            await find(name + ' - elder-terms');
            expect((await agent.files.readFile(target)).toString()).toContain(
              field + '=' + replacement
            );
          }
          await control('q');
          expect(
            (await launcher.waitForExit({ timeoutMs })).root.exitCode
          ).toBe(0);
          expect(await launcher.stderrText()).toBe('');
        } finally {
          await launcher.releaseAsync({ timeoutMs });
        }
      } finally {
        await agent.files.remove(remote, { recursive: true });
      }
    } finally {
      agent.release();
    }
  },
  0
);

// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

import { readFile } from 'node:fs/promises';
import { join, win32 } from 'node:path';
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
  'keeps ConPTY input, screen contents and shell variables across a frame change',
  async () => {
    if (!directory) throw new Error('Missing Win32 build directory');
    const agent = await connect();
    try {
      const remote = await agent.files.mkdtemp('elder-terms-wx-');
      try {
        for (const name of [
          executable,
          'libcardio.dll',
          'libglib-2.0-0.dll',
          'libintl-8.dll',
          'libiconv-2.dll',
          'libpcre2-8-0.dll',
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

          const original = await window();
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

          await focus(moved);
          for (const key of ['e', 'x', 'i', 't', 'Enter']) {
            await agent.keyboard.press(key);
          }
          const result = await child.waitForExit({ timeoutMs });
          expect(result.root.exitCode).toBe(0);
          expect(await child.stderrText()).toBe('');
        } finally {
          await child.releaseAsync({ timeoutMs });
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

// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

import { execFile, spawn } from 'node:child_process';
import { once } from 'node:events';
import { readFile, writeFile } from 'node:fs/promises';
import { join } from 'node:path';
import { promisify } from 'node:util';
import { waitForResult } from 'gestament/testing';
import { expect, it } from 'vitest';
import { withTemporaryDirectory } from '../../shared/tests/connection-test-helpers.ts';
import {
  readWindowCellLayout,
  runGtkTest,
  scrollWheelWithControl,
} from './gtk-test-helpers.ts';

it.for([true, false])(
  'resizes in whole cells after a window-preserving zoom (colored frame %s)',
  async (colored, context) => {
    await withTemporaryDirectory(async (directory) => {
      const peer = join(directory, 'peer.mjs');
      const size = join(directory, 'pty-size');
      const config = join(directory, 'drag.ini');
      await writeFile(
        peer,
        `import { writeFileSync } from 'node:fs';
const report = () => writeFileSync(process.argv[2], process.stdout.getWindowSize().join('x'));
process.stdout.on('resize', report);
report();
process.stdin.resume();`
      );
      await writeFile(
        config,
        `[general]\ncompact_mode=true\nshow_border=${colored}\nborder_width=8\n[terminal]\nwidth=72\nheight=16\nfont_zoom_mode=preserve-window\n[local]\ncommand_line=${process.execPath} ${peer} ${size}\n`
      );
      await runGtkTest(
        context,
        ['-c', config],
        async (app) => {
          const env = await app.environment();
          const wm = spawn('kwin_x11', ['--replace'], {
            env: { ...env, KWIN_COMPOSE: 'N' },
            stdio: 'ignore',
          });
          const stopped = once(wm, 'close');
          try {
            await promisify(execFile)(
              'gdbus',
              ['wait', '--session', '--timeout=20', 'org.kde.KWin'],
              { env }
            );
            const initial = await waitForResult(async () => {
              expect(await readFile(size, 'utf8')).toBe('72x16');
              return await readWindowCellLayout(app);
            });
            await initial.mainWindow.activate();
            await app.input.moveMouseTo(initial.gridX + 20, initial.gridY + 10);
            await scrollWheelWithControl(app, -1);
            let before = await waitForResult(async () => {
              const layout = await readWindowCellLayout(app);
              expect(layout.fontSizeDip).toBeGreaterThan(initial.fontSizeDip);
              expect(layout.mainBounds).toEqual(initial.mainBounds);
              expect(await readFile(size, 'utf8')).toBe(
                layout.columns + 'x' + layout.rows
              );
              return layout;
            });
            for (const side of ['end', 'bottom'] as const) {
              const horizontal = side === 'end';
              const rect = colored
                ? (
                    await (
                      await app.getById('frame_' + side + '_border')
                    ).capture()
                  ).bounds
                : before.mainBounds;
              const x =
                rect.x +
                (horizontal && !colored
                  ? rect.width - 1
                  : Math.floor(rect.width / 2));
              const y =
                rect.y +
                (!horizontal && !colored
                  ? rect.height - 1
                  : Math.floor(rect.height / 2));
              await app.input.moveMouseTo(x, y);
              await app.input.setMouseButton('left', true);
              let held = before;
              try {
                for (const cells of [2, 4]) {
                  const step = horizontal
                    ? before.cellWidth
                    : before.cellHeight;
                  const distance = cells * step + Math.floor(step / 2);
                  let motion = 0;
                  held = await waitForResult(async () => {
                    // Keep moving until KWin owns the pointer grab.
                    const delta = distance + (motion++ % 2);
                    await app.input.moveMouseTo(
                      x + (horizontal ? delta : 0),
                      y + (horizontal ? 0 : delta)
                    );
                    const layout = await readWindowCellLayout(app);
                    const extent = horizontal
                      ? layout.mainBounds.width - layout.chromeWidth
                      : layout.mainBounds.height - layout.chromeHeight;
                    const count = horizontal ? layout.columns : layout.rows;
                    expect(count).toBeGreaterThan(
                      horizontal ? held.columns : held.rows
                    );
                    expect(extent - 4).toBe(count * step);
                    expect(await readFile(size, 'utf8')).toBe(
                      layout.columns + 'x' + layout.rows
                    );
                    return layout;
                  });
                }
              } finally {
                await app.input.setMouseButton('left', false);
              }
              const released = await waitForResult(
                async () => await readWindowCellLayout(app)
              );
              expect(released.mainBounds).toEqual(held.mainBounds);
              expect(await readFile(size, 'utf8')).toBe(
                held.columns + 'x' + held.rows
              );
              before = released;
            }
          } finally {
            wm.kill();
            await stopped;
          }
        },
        { isolatedDisplay: true, trayHost: false }
      );
    });
  }
);

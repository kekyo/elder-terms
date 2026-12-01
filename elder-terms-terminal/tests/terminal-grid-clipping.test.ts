// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

import { execFile, spawn } from 'node:child_process';
import { once } from 'node:events';
import { readFile, writeFile } from 'node:fs/promises';
import { join } from 'node:path';
import { promisify } from 'node:util';
import { PNG } from 'pngjs';
import { waitForResult } from 'gestament/testing';
import { expect, it } from 'vitest';
import { withTemporaryDirectory } from '../../shared/tests/connection-test-helpers.ts';
import { readWindowCellLayout, runGtkTest } from './gtk-test-helpers.ts';

for (const backend of ['cairo', 'opengl']) {
  it.for(['auto', 'top'])(
    backend + ' paints a 24-row terminal one pixel short (%s)',
    async (alignment, context) => {
      await withTemporaryDirectory(async (directory) => {
        const config = join(directory, 'terminal.ini');
        const peer = join(directory, 'peer.mjs');
        const size = join(directory, 'pty-size');
        await writeFile(
          peer,
          `import { writeFileSync } from 'node:fs';
const report = () => writeFileSync(process.argv[2], process.stdout.getWindowSize().join('x'));
process.stdout.on('resize', report);
report();
process.stdout.write('\\x1b[?25l' + '\\r\\n'.repeat(process.stdout.rows + 2));
process.stdin.setRawMode(true);
process.stdin.on('data', () => {
  let rows = ['\\x1b[2J\\x1b[H'];
  for (let i = 0; i <= process.stdout.rows; ++i) {
    const color = i === 1 ? '220;48;66' : i === process.stdout.rows ? '32;207;116' : '89;89;89';
    rows.push((i ? '\\r\\n' : '') + '\\x1b[48;2;' + color + 'm' + ' '.repeat(process.stdout.columns) + '\\x1b[0m');
  }
  process.stdout.write(rows.join(''));
});`
        );
        await writeFile(
          config,
          `[terminal]\nwidth=48\nheight=22\nfont_size_dip=14\npadding_dip=2\ngrid_vertical_alignment=${alignment}\n[local]\ncommand_line=${process.execPath} ${peer} ${size}\n`
        );
        await runGtkTest(
          context,
          ['--test-maximize-window', '-c', config],
          async (app, evidence) => {
            const terminal = await app.getById('terminal_view');
            const initial = await waitForResult(async () => {
              const layout = await readWindowCellLayout(app);
              expect(layout.rows).toBe(24);
              const state = await app.getById('fixture_terminal_state_label');
              if (state.kind !== 'label')
                throw new Error('Missing renderer state');
              expect(await state.text()).toContain('backend=' + backend);
              return layout;
            });
            const { cellWidth, cellHeight, mainWindow } = initial;
            const width =
              initial.chromeWidth + 4 + 48 * cellWidth + cellWidth - 1;
            const height = initial.chromeHeight + 4 + 24 * cellHeight;
            await mainWindow.resizeTo(width, height);
            await waitForResult(async () => {
              expect((await mainWindow.bounds()).height).toBe(height);
              expect(await readFile(size, 'utf8')).toBe('48x24');
            });
            await mainWindow.activate();
            await app.input.pressKey('p');
            const area = (await terminal.capture()).bounds;
            const left = area.x + 2;
            const top = area.y + 2;
            const rowsHeight = 24 * cellHeight;
            const green = [32, 207, 116],
              red = [220, 48, 66],
              gray = [89, 89, 89];
            const checkRows = (short: boolean) =>
              waitForResult(async () => {
                const image = PNG.sync.read((await app.capture()).image);
                const rgb = (x: number, y: number) => {
                  const offset = 4 * (y * image.width + x);
                  return [...image.data.subarray(offset, offset + 3)];
                };
                const complete = short ? 23 : 24;
                expect(await readFile(size, 'utf8')).toBe('48x' + complete);
                const bottom =
                  top +
                  (alignment === 'auto' && short
                    ? rowsHeight - 1
                    : complete * cellHeight) -
                  1;
                const first = !short || alignment === 'auto' ? red : gray;
                expect(rgb(left, top)).toEqual(first);
                if (!short || alignment === 'auto') {
                  const firstHeight = cellHeight - Number(short);
                  expect(rgb(left, top + firstHeight - 1)).toEqual(red);
                  expect(rgb(left, top + firstHeight)).toEqual(gray);
                }
                expect(rgb(left, bottom - cellHeight + 1)).toEqual(green);
                expect(rgb(left + 48 * cellWidth - 1, bottom)).toEqual(green);
                expect(rgb(left + 48 * cellWidth, bottom)).not.toEqual(green);
                expect(rgb(left, bottom + 1)).not.toEqual(green);
              });
            await checkRows(false);
            await evidence.captureEvidence('24-complete-rows', () =>
              mainWindow.capture()
            );
            await mainWindow.resizeTo(width, height - 1);
            await checkRows(true);
            await evidence.captureEvidence('one-pixel-short', () =>
              mainWindow.capture()
            );
            if (alignment === 'top') return;

            // Record a narrow strip containing both marker rows during consecutive allocations.
            const env = await app.environment();
            const movie = join(evidence.directory, 'one-pixel-resize.mkv');
            const stripWidth = 4;
            const recorder = spawn(
              'ffmpeg',
              [
                '-y',
                '-v',
                'error',
                '-f',
                'x11grab',
                '-framerate',
                '60',
                '-draw_mouse',
                '0',
                '-video_size',
                stripWidth + 'x' + rowsHeight,
                '-i',
                env.DISPLAY + '+' + left + ',' + top,
                '-threads',
                '1',
                '-c:v',
                'ffv1',
                '-stats_period',
                '0.05',
                '-progress',
                'pipe:1',
                movie,
              ],
              { env, stdio: ['pipe', 'pipe', 'pipe'] }
            );
            const finished = once(recorder, 'close');
            let recorderError = '';
            recorder.stderr.on('data', (data: Buffer) => {
              recorderError += data.toString();
            });
            try {
              await Promise.race([once(recorder.stdout, 'data'), finished]);
              expect(recorder.exitCode, recorderError).toBeNull();
              for (let i = 0; i < 6; ++i) {
                const short = i % 2 === 1;
                await mainWindow.resizeTo(width, height - Number(short));
                await checkRows(short);
              }
            } finally {
              if (recorder.exitCode === null) recorder.stdin.end('q\n');
              expect((await finished)[0], recorderError).toBe(0);
            }
            const { stdout } = await promisify(execFile)(
              'ffmpeg',
              [
                '-v',
                'error',
                '-i',
                movie,
                '-threads',
                '1',
                '-pix_fmt',
                'rgb24',
                '-fps_mode',
                'passthrough',
                '-f',
                'rawvideo',
                'pipe:1',
              ],
              { encoding: 'buffer', maxBuffer: 64 * 1024 * 1024 }
            );
            const stride = stripWidth * 3;
            const frameSize = stride * rowsHeight;
            expect(stdout.length % frameSize).toBe(0);
            const ends = new Set<number>();
            for (let offset = 0; offset < stdout.length; offset += frameSize) {
              const positions = [];
              for (let y = 0; y < rowsHeight; ++y) {
                const pixel = offset + y * stride;
                if (green.every((v, channel) => stdout[pixel + channel] === v))
                  positions.push(y);
              }
              expect(
                positions.length,
                'bottom row at frame ' + offset / frameSize
              ).toBe(cellHeight);
              expect(positions[positions.length - 1] - positions[0] + 1).toBe(
                cellHeight
              );
              ends.add(positions[positions.length - 1]);
            }
            expect([...ends].sort((a, b) => a - b)).toEqual([
              rowsHeight - 2,
              rowsHeight - 1,
            ]);
          },
          {
            env: {
              LIBGL_ALWAYS_SOFTWARE: '1',
              ...(backend === 'cairo' ? { GDK_GL: 'disable' } : {}),
            },
          }
        );
      });
    }
  );
}

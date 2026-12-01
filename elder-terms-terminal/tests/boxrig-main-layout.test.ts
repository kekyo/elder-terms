// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

import { withTemporaryDirectory } from '../../shared/tests/connection-test-helpers.ts';
import { spawn } from 'node:child_process';
import { readFile, writeFile } from 'node:fs/promises';
import { createRequire } from 'node:module';
import { join } from 'node:path';
import { describe, expect, it } from 'vitest';
import { waitForResult } from 'gestament/testing';
import {
  expectWindowCellSize,
  readWindowCellLayout,
  runGtkTest,
  scrollWheelBurstWithControl,
  scrollWheelWithControl,
} from './gtk-test-helpers';

const require = createRequire(import.meta.url);
const { PNG } = require('pngjs') as typeof import('pngjs');

describe.concurrent('boxrig main window layout', () => {
  for (const backend of ['opengl', 'cairo']) {
    for (const mode of ['preserve-grid', 'preserve-window']) {
      it(`keeps text visible and the PTY grid consistent throughout zoom and resize (${backend}, ${mode})`, async (context) => {
        const preserveWindow = mode === 'preserve-window';
        const padding = preserveWindow ? 4 : 0;
        await withTemporaryDirectory(async (directory) => {
          const peerPath = join(directory, 'peer.mjs');
          const sizesPath = join(directory, 'sizes.jsonl');
          const inputPath = join(directory, 'input.txt');
          const configPath = join(directory, 'terminal.ini');
          await writeFile(
            peerPath,
            `
import { appendFileSync } from 'node:fs';
const report = () => appendFileSync(process.argv[2], JSON.stringify({
  columns: process.stdout.columns, rows: process.stdout.rows,
}) + '\\n');
process.stdout.on('resize', report);
report();
process.stdin.setRawMode(true);
process.stdin.resume();
process.stdin.on('data', (bytes) => appendFileSync(process.argv[3], bytes));
process.stdout.write('\\x1b[?25l\\x1b[2J\\x1b[H\\x1b[38;2;255;0;255mZOOM-STABLE');
`,
            'utf8'
          );
          await writeFile(
            configPath,
            `[general]\nauto_close=false\n[terminal]\nwidth=80\nheight=18\nfont_size_dip=14.5\nfont_zoom_mode=${mode}\npadding_dip=${padding}\nscrollback_lines=1234\n[local]\ncommand_line=${process.execPath} ${peerPath} ${sizesPath} ${inputPath}\n`,
            'utf8'
          );
          await runGtkTest(
            context,
            ['-c', configPath],
            async (app, evidence) => {
              const readSizes = async (): Promise<
                { columns: number; rows: number }[]
              > =>
                (await readFile(sizesPath, 'utf8'))
                  .trim()
                  .split('\n')
                  .map((line) => JSON.parse(line));
              const initial = await waitForResult(async () => {
                expect(await readSizes()).toEqual([{ columns: 80, rows: 18 }]);
                const status = await app.getById(
                  'fixture_terminal_state_label'
                );
                if (status.kind !== 'label')
                  throw new Error('Missing native presentation state');
                expect(await status.text()).toContain(`backend=${backend}`);
                expect(await status.text()).toContain('history=1234');
                const layout = await readWindowCellLayout(app);
                expectWindowCellSize(layout, 80, 18, padding);
                expect(layout.fontSizeDip).toBe(14.5);
                return layout;
              });
              const terminal = await app.getById('terminal_view');
              const bounds = (await terminal.capture()).bounds;
              await app.input.moveMouseTo(bounds.x + 150, bounds.y + 30);
              await app.input.setMouseButton('left', true);
              await app.input.setMouseButton('left', false);
              await app.input.pressKey('a');
              await waitForResult(async () => {
                expect(await readFile(inputPath, 'utf8')).toBe('a');
              });
              const screen = PNG.sync.read((await app.capture()).image);
              const env = await app.environment();
              const frameSize = screen.width * screen.height * 4;
              let pending = Buffer.alloc(0);
              let frameNumber = 0;
              let armed = false;
              let checking = true;
              let failure = '';
              const samples: { frame: number; ink: number }[] = [];
              const recorder = spawn(
                'ffmpeg',
                [
                  '-y',
                  '-hide_banner',
                  '-loglevel',
                  'error',
                  '-f',
                  'x11grab',
                  '-framerate',
                  '30',
                  '-draw_mouse',
                  '0',
                  '-video_size',
                  `${screen.width}x${screen.height}`,
                  '-i',
                  env.DISPLAY ?? '',
                  '-map',
                  '0:v',
                  '-c:v',
                  'ffv1',
                  '-threads',
                  '1',
                  '-pix_fmt',
                  'bgr0',
                  '-fps_mode',
                  'passthrough',
                  join(evidence.directory, 'zoom-resize.mkv'),
                  '-map',
                  '0:v',
                  '-c:v',
                  'rawvideo',
                  '-threads',
                  '1',
                  '-pix_fmt',
                  'bgr0',
                  '-fps_mode',
                  'passthrough',
                  '-f',
                  'rawvideo',
                  'pipe:1',
                ],
                { env, stdio: ['pipe', 'pipe', 'pipe'] }
              );
              const finished = new Promise<number | null>((resolve) => {
                recorder.once('error', (error) => {
                  failure = error.message;
                  resolve(null);
                });
                recorder.once('close', resolve);
              });
              recorder.stderr.on('data', (bytes: Buffer) => {
                failure += bytes.toString();
              });
              recorder.stdout.on('data', (bytes: Buffer) => {
                pending = Buffer.concat([pending, bytes]);
                while (pending.length >= frameSize) {
                  const frame = pending.subarray(0, frameSize);
                  pending = pending.subarray(frameSize);
                  frameNumber += 1;
                  let ink = 0;
                  for (let y = bounds.y; y < bounds.y + 45; y += 1) {
                    for (let x = bounds.x; x < bounds.x + 180; x += 1) {
                      const index = (y * screen.width + x) * 4;
                      if (
                        frame[index] > 150 &&
                        frame[index + 1] < 100 &&
                        frame[index + 2] > 150
                      )
                        ink += 1;
                    }
                  }
                  if (armed && checking)
                    samples.push({ frame: frameNumber, ink });
                  else if (ink > 50) armed = true;
                }
              });
              const states: unknown[] = [];
              try {
                await waitForResult(async () => {
                  expect(failure).toBe('');
                  expect(armed).toBe(true);
                });
                let previous = initial;
                const expectedSizes = [{ columns: 80, rows: 18 }];
                for (const step of [-1, -1, -1, 1, 1, 1]) {
                  const before = frameNumber;
                  await scrollWheelWithControl(app, step);
                  const next = await waitForResult(async () => {
                    const layout = await readWindowCellLayout(app);
                    expect(layout.fontSizeDip).not.toBe(previous.fontSizeDip);
                    if (preserveWindow)
                      expect(layout.mainBounds).toEqual(initial.mainBounds);
                    else expectWindowCellSize(layout, 80, 18, padding);
                    expect((await readSizes()).pop()).toEqual({
                      columns: layout.columns,
                      rows: layout.rows,
                    });
                    expect(frameNumber).toBeGreaterThan(before);
                    return layout;
                  });
                  states.push({
                    frame: frameNumber,
                    font: next.fontSizeDip,
                    columns: next.columns,
                    rows: next.rows,
                  });
                  previous = next;
                  const size = { columns: next.columns, rows: next.rows };
                  if (
                    JSON.stringify(size) !==
                    JSON.stringify(expectedSizes[expectedSizes.length - 1])
                  )
                    expectedSizes.push(size);
                  expect(await readSizes()).toEqual(expectedSizes);
                }
                expect(previous.fontSizeDip).toBe(initial.fontSizeDip);
                expect((await readSizes()).pop()).toEqual({
                  columns: 80,
                  rows: 18,
                });
                await scrollWheelBurstWithControl(app, [-1, -1, -1, 1, 1, 1]);
                // Input acknowledgement establishes that GTK has processed the
                // injected burst before we issue a separate window allocation.
                await app.input.pressKey('x');
                await waitForResult(async () => {
                  expect(await readFile(inputPath, 'utf8')).toBe('ax');
                  const layout = await readWindowCellLayout(app);
                  expect(layout.fontSizeDip).toBe(initial.fontSizeDip);
                  expectWindowCellSize(layout, 80, 18, padding);
                  expect((await readSizes()).pop()).toEqual({
                    columns: 80,
                    rows: 18,
                  });
                });
                if (preserveWindow) {
                  // Move the dialog away from the marked text before checking
                  // frames; its initial placement may intentionally cover it.
                  checking = false;
                  const menu = await app.getById('application_menu_button');
                  if (menu.kind !== 'toggleButton')
                    throw new Error('Missing application menu');
                  await menu.click();
                  const settings = await app.getById('settings_menu_item');
                  if (settings.kind !== 'menuItem')
                    throw new Error('Missing settings action');
                  await settings.click();
                  const dialog = await app.getById('settings_dialog');
                  if (dialog.kind !== 'window')
                    throw new Error('Missing settings dialog');
                  await dialog.moveTo(220, 0);
                  const notebook = await app.getById('settings_notebook');
                  if (notebook.kind !== 'tabList')
                    throw new Error('Missing settings tabs');
                  for (
                    let index = 0;
                    index < (await notebook.getChildCount());
                    ++index
                  ) {
                    const tab = await notebook.childAt(index);
                    if (
                      tab &&
                      (await tab.info()).name === 'Terminal appearance'
                    )
                      await tab.select();
                  }
                  const choice = await app.getById(
                    'settings_terminal_font_zoom_mode_combo'
                  );
                  const apply = await app.getById('settings_apply_button');
                  if (choice.kind !== 'comboBox' || apply.kind !== 'button')
                    throw new Error('Missing zoom settings');
                  checking = true;
                  for (const selection of [1, 2]) {
                    await choice.selectChildAt(selection);
                    const beforeApply = frameNumber;
                    await apply.click();
                    await waitForResult(async () => {
                      const layout = await readWindowCellLayout(app);
                      expect(layout.mainBounds).toEqual(initial.mainBounds);
                      expect(layout.fontSizeDip).toBe(initial.fontSizeDip);
                      expectWindowCellSize(layout, 80, 18, padding);
                      expect(frameNumber).toBeGreaterThan(beforeApply);
                      expect((await readSizes()).pop()).toEqual({
                        columns: 80,
                        rows: 18,
                      });
                    });
                  }
                  const close = await app.getById('settings_cancel_button');
                  if (close.kind !== 'button')
                    throw new Error('Missing settings close action');
                  await close.click();
                  await initial.mainWindow.activate();
                }
                const sizesBeforeResize = await readSizes();
                const beforeResize = frameNumber;
                await initial.mainWindow.resizeTo(
                  initial.mainBounds.width + 4 * initial.cellWidth,
                  initial.mainBounds.height + 2 * initial.cellHeight
                );
                await waitForResult(async () => {
                  const layout = await readWindowCellLayout(app);
                  expectWindowCellSize(layout, 84, 20, padding);
                  expect(layout.fontSizeDip).toBe(initial.fontSizeDip);
                  expect(await readSizes()).toEqual([
                    ...sizesBeforeResize,
                    { columns: 84, rows: 20 },
                  ]);
                  expect(frameNumber).toBeGreaterThan(beforeResize);
                });
                await evidence.captureEvidence('final-terminal', async () =>
                  terminal.capture()
                );
              } finally {
                recorder.stdin.write('q\n');
                const code = await finished;
                await writeFile(
                  join(evidence.directory, 'layout-timeline.json'),
                  JSON.stringify(
                    { states, sizes: await readSizes(), samples },
                    null,
                    2
                  )
                );
                expect(code, failure).toBe(0);
              }
              expect(samples.length).toBeGreaterThan(6);
              expect(
                samples.every(({ ink }) => ink > 50),
                JSON.stringify(samples)
              ).toBe(true);
            },
            {
              env: {
                LIBGL_ALWAYS_SOFTWARE: '1',
                GTK_IM_MODULE: 'gtk-im-context-simple',
                ...(backend === 'cairo' ? { GDK_GL: 'disable' } : {}),
              },
            }
          );
        });
      });
    }
  }
});

for (const backend of ['cairo', 'opengl']) {
  for (const mode of ['preserve-window', 'preserve-grid']) {
    it.for([1, 2])(
      `aligns the padded grid and mouse input before and after overflow (${backend}, ${mode}, scale %i)`,
      async (scale, context) => {
        await withTemporaryDirectory(async (directory) => {
          const config = join(directory, 'layout.ini');
          const peer = join(directory, 'peer.mjs');
          const keys = join(directory, 'mouse');
          const inset = mode === 'preserve-window' ? 2 : 4;
          const placement =
            mode === 'preserve-window'
              ? ''
              : 'padding_dip=4\ngrid_vertical_alignment=top\n';
          await writeFile(
            peer,
            `import { appendFileSync } from 'node:fs';
process.stdin.setRawMode(true);
const marker = rgb => '\\x1b[H\\x1b[48;2;' + rgb + 'm \\x1b[0m';
process.stdin.on('data', data => {
  if (data.toString() === 'f') process.stdout.write('\\r\\n'.repeat(process.stdout.rows + 1) + marker('41;45;213'));
  else appendFileSync(process.argv[2], data);
});
process.stdout.write('\\x1b[?25l\\x1b[?1000h\\x1b[?1006h' + marker('213;45;41'));`
          );
          await writeFile(
            config,
            `[terminal]\nwidth=${scale === 1 ? 79 : 40}\nheight=${scale === 1 ? 17 : 9}\nfont_size_dip=14\n${placement}font_zoom_mode=${mode}\n[local]\ncommand_line=${process.execPath} ${peer} ${keys}\n`
          );
          await runGtkTest(
            context,
            [
              ...(mode === 'preserve-grid' ? ['--test-maximize-window'] : []),
              '-c',
              config,
            ],
            async (app) => {
              const terminal = await app.getById('terminal_view');
              const initial = await waitForResult(() =>
                readWindowCellLayout(app)
              );
              if (mode === 'preserve-grid') {
                await initial.mainWindow.resizeTo(
                  initial.mainBounds.width + 3,
                  initial.mainBounds.height + 7
                );
              }
              const initialArea = (await terminal.capture()).bounds;
              await app.input.moveMouseTo(
                (initialArea.x + 24) * scale,
                (initialArea.y + 10) * scale
              );
              await scrollWheelWithControl(app, -1);
              if (mode === 'preserve-window') {
                const zoomed = await waitForResult(async () => {
                  const layout = await readWindowCellLayout(app);
                  expect(layout.fontSizeDip).toBeGreaterThan(
                    initial.fontSizeDip
                  );
                  return layout;
                });
                const area = (await terminal.capture()).bounds;
                const targetHeight =
                  2 * inset + Math.ceil(zoomed.rows * zoomed.cellHeight) + 3;
                await zoomed.mainWindow.resizeTo(
                  zoomed.mainBounds.width,
                  zoomed.mainBounds.height - area.height + targetHeight
                );
              }
              const gridOrigin = (bottom: boolean, color: number[]) =>
                waitForResult(async () => {
                  const layout = await readWindowCellLayout(app);
                  expect(layout.fontSizeDip).toBeGreaterThan(14);
                  const area = (await terminal.capture()).bounds;
                  const picture = PNG.sync.read((await app.capture()).image);
                  const padding = inset * scale;
                  const cellHeight = layout.cellHeight * scale;
                  const remainder =
                    area.height * scale -
                    2 * padding -
                    layout.rows * cellHeight;
                  expect(remainder).toBeGreaterThan(0);
                  expect(remainder).toBeLessThan(cellHeight);
                  const left = area.x * scale + padding;
                  const y = area.y * scale + padding + (bottom ? remainder : 0);
                  const rgb = (x: number, y: number) => [
                    ...picture.data.subarray(
                      (y * picture.width + x) * 4,
                      (y * picture.width + x) * 4 + 3
                    ),
                  ];
                  expect(rgb(left, y)).toEqual(color);
                  expect(rgb(left - 1, y)).not.toEqual(color);
                  expect(rgb(left, y - 1)).not.toEqual(color);
                  return { x: left + 1, y };
                });
              await gridOrigin(false, [213, 45, 41]);
              await app.input.pressKey('f');
              const top = await gridOrigin(
                mode === 'preserve-window',
                [41, 45, 213]
              );
              for (const y of [top.y - 1, top.y + 1]) {
                // Keep the two presses outside the GTK double-click distance.
                await app.input.moveMouseTo(y < top.y ? top.x + 110 : top.x, y);
                await app.input.setMouseButton('left', true);
                await app.input.setMouseButton('left', false);
              }
              await waitForResult(async () =>
                expect(await readFile(keys, 'utf8')).toBe(
                  '\x1b[<0;1;1M\x1b[<0;1;1m'
                )
              );
            },
            {
              env: {
                LIBGL_ALWAYS_SOFTWARE: '1',
                GDK_SCALE: String(scale),
                ...(backend === 'cairo' ? { GDK_GL: 'disable' } : {}),
              },
            }
          );
        });
      }
    );
  }
}

// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

import { withTemporaryDirectory } from '../../shared/tests/connection-test-helpers.ts';
import { chmod, mkdir, readFile, writeFile } from 'node:fs/promises';
import { join } from 'node:path';
import { execFile } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { promisify } from 'node:util';
import { describe, expect, it } from 'vitest';
import { waitForResult } from 'gestament/testing';
import {
  readTerminalGridPixels,
  readWindowCellLayout,
  runGtkTest,
} from './gtk-test-helpers.ts';

const shellQuote = (value: string): string =>
  `'${value.split("'").join("'\\''")}'`;

describe.concurrent('elder-terms-terminal terminal links', () => {
  it('opens and copies only the URL in prose, logs and wrapped Markdown text', async (context) => {
    await withTemporaryDirectory(async (directory) => {
      const docs = 'https://docs.pipewire.org/page_module_combine_stream.html';
      const code =
        'https://github.com/PipeWire/pipewire/blob/1.0.5/src/modules/module-combine-stream.c';
      const prose = `"[Combine Streamの仕様](${docs})、[PipeWire 1.0.5のcombine-stream実装](${code})"`;
      const peer = join(directory, 'prose.mjs');
      const config = join(directory, 'connection.ini');
      const recorded = join(directory, 'opened.txt');
      const opener = join(directory, 'xdg-open');
      const fixture = `\x1b[?25l参照: https://host/a、詳細は後述\r\nurl="https://host/b" status=200\r\n${prose}`;
      await writeFile(
        peer,
        `process.stdin.setRawMode(true); process.stdin.resume(); process.stdout.write(${JSON.stringify(fixture)});`
      );
      await writeFile(
        config,
        `[local]\ncommand_line=${process.execPath} ${peer}\n`
      );
      await writeFile(
        opener,
        `#!/bin/sh\nprintf '%s' "$1" > ${shellQuote(recorded)}\n`
      );
      await chmod(opener, 0o755);
      await runGtkTest(
        context,
        ['-c', config],
        async (app, evidence) => {
          const layout = await readWindowCellLayout(app);
          const readClipboard = promisify(execFile);
          const reader = fileURLToPath(
            new URL(
              '../../.build/elder-terms-terminal/clipboard-read-helper',
              import.meta.url
            )
          );
          for (const [row, column, target] of [
            [0, 8, 'https://host/a'],
            [1, 8, 'https://host/b'],
            [2, 25, docs],
            [3, 42, code],
          ] as const) {
            await app.input.moveMouseTo(
              Math.trunc(layout.gridX + layout.cellWidth * (column + 0.5)),
              Math.trunc(layout.gridY + layout.cellHeight * (row + 0.5))
            );
            await app.input.setModifier('control', true);
            try {
              await app.input.setMouseButton('left', true);
              await app.input.setMouseButton('left', false);
            } finally {
              await app.input.setModifier('control', false);
            }
            await waitForResult(async () =>
              expect(await readFile(recorded, 'utf8')).toBe(target)
            );
            await app.input.setMouseButton('right', true);
            await app.input.setMouseButton('right', false);
            const copy = await app.getById('terminal_context_copy_link_item');
            if (copy.kind !== 'menuItem')
              throw new Error('Missing copy link command');
            await copy.click();
            await waitForResult(async () => {
              const result = await readClipboard(reader, [], {
                env: await app.environment(),
              });
              expect(result.stdout).toBe(target);
            });
          }
          await evidence.captureEvidence('prose-url-boundaries', async () =>
            app.capture()
          );
        },
        { env: { PATH: `${directory}:${process.env.PATH ?? ''}` } }
      );
    });
  });

  for (const backend of ['opengl', 'cairo']) {
    it(`keeps the arrow over the terminal scrollbar after hovering a link with ${backend}`, async (context) => {
      await withTemporaryDirectory(async (directory) => {
        const exec = promisify(execFile);
        const probe = join(directory, 'x11-pointer');
        await exec('cc', [
          fileURLToPath(
            new URL('../../shared/tests/x11-pointer.c', import.meta.url)
          ),
          '-lX11',
          '-lXfixes',
          '-o',
          probe,
        ]);
        const peer = join(directory, 'scrollback.mjs');
        const config = join(directory, 'connection.ini');
        const output =
          'history\r\n'.repeat(72) +
          '\x1b[2J\x1b[Hhttps://example.test/ ordinary text';
        await writeFile(
          peer,
          `process.stdin.resume(); process.stdout.write(${JSON.stringify(output)});`
        );
        await writeFile(
          config,
          `[local]\ncommand_line=${process.execPath} ${peer}\n`
        );
        await runGtkTest(
          context,
          ['-c', config],
          async (app) => {
            const env = await app.environment();
            // Give this virtual desktop a named arrow so XFixes can identify it.
            await exec('xsetroot', ['-cursor_name', 'left_ptr'], { env });
            const bar = await app.getById('terminal_scrollbar');
            if (bar.kind !== 'scrollbar')
              throw new Error('Missing terminal scrollbar');
            await waitForResult(async () =>
              expect((await bar.valueInfo()).value).toBeGreaterThan(0)
            );
            const layout = await readWindowCellLayout(app);
            const bounds = (await bar.capture()).bounds;
            const barX = bounds.x + bounds.width / 2;
            const rowY = layout.gridY + layout.cellHeight / 2;
            const plainX = layout.gridX + 25.5 * layout.cellWidth;
            const expectCursorAt = async (
              x: number,
              y: number,
              name: RegExp
            ) => {
              await app.input.moveMouseTo(Math.floor(x), Math.floor(y));
              await waitForResult(async () =>
                expect((await exec(probe, [], { env })).stdout.trim()).toMatch(
                  name
                )
              );
            };
            await app.input.moveMouseTo(Math.floor(plainX), Math.floor(rowY));
            await expectCursorAt(
              layout.gridX + 2.5 * layout.cellWidth,
              rowY,
              /^(hand2?|pointer)$/
            );
            await expectCursorAt(
              barX,
              bounds.y + bounds.height / 4,
              /^(left_ptr|default|arrow)$/
            );
            await expectCursorAt(plainX, rowY, /^(xterm|text|ibeam)$/);
            await expectCursorAt(
              barX,
              bounds.y + bounds.height * 0.9,
              /^(left_ptr|default|arrow)$/
            );
          },
          {
            isolatedDisplay: true,
            env: backend === 'cairo' ? { GDK_GL: 'disable' } : {},
          }
        );
      });
    });

    it(`opens and copies delimited local paths with ${backend}`, async (context) => {
      await withTemporaryDirectory(async (directory) => {
        const homeDirectory = join(directory, 'local home');
        const target = '~/Downloads/';
        const expanded = `${homeDirectory}/Downloads/`;
        await mkdir(expanded, { recursive: true });
        const peer = join(directory, 'delimited-paths.mjs');
        const config = join(directory, 'connection.ini');
        const recorded = join(directory, 'opened.txt');
        const opener = join(directory, 'xdg-open');
        const prefix = 'kouji@banshee:';
        const fixture = `\x1b[?25l\x1b[1;32m${prefix}\x1b[1;34m${target}\x1b[0m$ \r\npath=${target};\r\n「${target}」`;
        await writeFile(
          peer,
          `process.stdin.setRawMode(true); process.stdin.resume(); process.stdout.write(${JSON.stringify(fixture)});`
        );
        await writeFile(
          config,
          `[local]\ncommand_line=${process.execPath} ${peer}\n`
        );
        await writeFile(
          opener,
          `#!/bin/sh\nprintf '%s\\n' "$1" >> ${shellQuote(recorded)}\n`
        );
        await chmod(opener, 0o755);
        await runGtkTest(
          context,
          ['-c', config],
          async (app, evidence) => {
            const layout = await readWindowCellLayout(app);
            const readClipboard = promisify(execFile);
            const reader = fileURLToPath(
              new URL(
                '../../.build/elder-terms-terminal/clipboard-read-helper',
                import.meta.url
              )
            );
            for (const [row, column] of [
              [0, prefix.length + 2],
              [1, 7],
              [2, 4],
            ]) {
              await app.input.moveMouseTo(
                Math.trunc(layout.gridX + layout.cellWidth * (column + 0.5)),
                Math.trunc(layout.gridY + layout.cellHeight * (row + 0.5))
              );
              await app.input.setMouseButton('right', true);
              await app.input.setMouseButton('right', false);
              const copy = await app.getById('terminal_context_copy_link_item');
              if (copy.kind !== 'menuItem')
                throw new Error('Missing copy link command');
              await copy.click();
              await waitForResult(async () => {
                const result = await readClipboard(reader, [], {
                  env: await app.environment(),
                });
                expect(result.stdout).toBe(target);
              });
              await app.input.moveMouseTo(
                Math.trunc(layout.gridX + layout.cellWidth * (column + 0.5)),
                Math.trunc(layout.gridY + layout.cellHeight * (row + 0.5))
              );
              await app.input.setModifier('control', true);
              try {
                await app.input.setMouseButton('left', true);
                await app.input.setMouseButton('left', false);
              } finally {
                await app.input.setModifier('control', false);
              }
              await waitForResult(async () =>
                expect(await readFile(recorded, 'utf8')).toBe(
                  `${expanded}\n`.repeat(row + 1)
                )
              );
              if (row === 0)
                await evidence.captureEvidence(
                  'delimited-prompt-path',
                  async () => app.capture()
                );
            }
          },
          {
            env: {
              PATH: `${directory}:${process.env.PATH ?? ''}`,
              HOME: homeDirectory,
              ...(backend === 'cairo' ? { GDK_GL: 'disable' } : {}),
            },
          }
        );
      });
    });
  }

  it('runs the configured argv after Ctrl+clicking an OSC 8 link', async (context) => {
    await withTemporaryDirectory(async (directory) => {
      const actionPath = join(directory, 'record-link-action.sh');
      const actionTemporaryPath = join(directory, 'action-arguments.tmp');
      const actionArgumentsPath = join(directory, 'action-arguments.txt');
      const shellPath = join(directory, 'osc-link-shell.sh');
      const shellReadyPath = join(directory, 'shell-ready.txt');
      const shellReleasePath = join(directory, 'shell-release.txt');
      const configPath = join(directory, 'connection.ini');

      await writeFile(
        actionPath,
        [
          '#!/bin/sh',
          `{ printf '%s\\n' "$#"; printf '%s\\n' "$@"; } > ${shellQuote(
            actionTemporaryPath
          )}`,
          `mv ${shellQuote(actionTemporaryPath)} ${shellQuote(
            actionArgumentsPath
          )}`,
          '',
        ].join('\n'),
        'utf8'
      );
      await chmod(actionPath, 0o755);

      await writeFile(
        shellPath,
        [
          '#!/bin/sh',
          "printf '\\033]8;;test://open/tmp/source%%20file.cpp:42:7\\033\\\\LINK\\033]8;;\\033\\\\\\r\\n'",
          `printf ready > ${shellQuote(shellReadyPath)}`,
          `while [ ! -f ${shellQuote(shellReleasePath)} ]; do sleep 0.02; done`,
          '',
        ].join('\n'),
        'utf8'
      );
      await chmod(shellPath, 0o755);

      const connectionSettings = [
        '[hyperlink]',
        'enabled=true',
        '',
        '[hyperlink.test]',
        'regex=^test://open(?<path>/[^:]+):(?<line>[1-9][0-9]*):(?<column>[1-9][0-9]*)$',
        `command=${actionPath}`,
        'arguments=--goto;${path|uri-decode}:${line}:${column};two words;',
        '',
      ].join('\n');
      await writeFile(configPath, connectionSettings, 'utf8');

      try {
        await runGtkTest(
          context,
          ['-c', configPath],
          async (app) => {
            await waitForResult(
              async () => {
                expect(await readFile(shellReadyPath, 'utf8')).toBe('ready');
              },
              {
                message: 'local shell should emit the OSC 8 hyperlink',
                timeoutMs: 5_000,
              }
            );

            const layout = await readWindowCellLayout(app);
            const linkX = Math.trunc(layout.gridX + layout.cellWidth * 1.5);
            const linkY = Math.trunc(layout.gridY + layout.cellHeight * 0.5);

            await waitForResult(
              async () => {
                await app.input.moveMouseTo(linkX, linkY);
                await app.input.setModifier('control', true);
                try {
                  await app.input.setMouseButton('left', true);
                  await app.input.setMouseButton('left', false);
                } finally {
                  await app.input.setModifier('control', false);
                }
                expect(await readFile(actionArgumentsPath, 'utf8')).toBe(
                  '3\n--goto\n/tmp/source file.cpp:42:7\ntwo words\n'
                );
              },
              {
                message: 'Ctrl+click should run the configured hyperlink argv',
                timeoutMs: 5_000,
              }
            );
          },
          {
            env: { SHELL: shellPath },
          }
        );
      } finally {
        await writeFile(shellReleasePath, 'release\n', 'utf8');
      }
    });
  });

  for (const kind of ['url', 'directory', 'file', 'home-directory']) {
    it(`opens a visible ${kind} with the built-in xdg-open rule`, async (context) => {
      await withTemporaryDirectory(async (directory) => {
        const targetFile = join(directory, 'target.txt');
        await writeFile(targetFile, 'target\n', 'utf8');
        const homeDirectory = join(directory, 'local home');
        await mkdir(join(homeDirectory, 'Downloads'), { recursive: true });
        const target =
          kind === 'url'
            ? 'https://example.test/docs'
            : kind === 'directory'
              ? directory
              : kind === 'home-directory'
                ? '~/Downloads/'
                : targetFile;
        const expectedTarget =
          kind === 'home-directory' ? `${homeDirectory}/Downloads/` : target;
        const actionPath = join(directory, 'xdg-open');
        const actionTemporaryPath = join(directory, 'url.tmp');
        const actionArgumentsPath = join(directory, 'url.txt');
        const shellPath = join(directory, 'plain-url-shell.sh');
        const shellReadyPath = join(directory, 'shell-ready.txt');
        const shellReleasePath = join(directory, 'shell-release.txt');

        await writeFile(
          actionPath,
          [
            '#!/bin/sh',
            `printf '%s\n' "$1" > ${shellQuote(actionTemporaryPath)}`,
            `mv ${shellQuote(actionTemporaryPath)} ${shellQuote(
              actionArgumentsPath
            )}`,
            '',
          ].join('\n'),
          'utf8'
        );
        await chmod(actionPath, 0o755);

        await writeFile(
          shellPath,
          [
            '#!/bin/sh',
            `printf '%s\\r\\n' ${shellQuote(kind === 'home-directory' ? `"${target}"` : target)}`,
            `printf ready > ${shellQuote(shellReadyPath)}`,
            `while [ ! -f ${shellQuote(shellReleasePath)} ]; do sleep 0.02; done`,
            '',
          ].join('\n'),
          'utf8'
        );
        await chmod(shellPath, 0o755);

        try {
          await runGtkTest(
            context,
            [],
            async (app) => {
              await waitForResult(
                async () => {
                  expect(await readFile(shellReadyPath, 'utf8')).toBe('ready');
                },
                {
                  message: 'local shell should emit the visible link',
                  timeoutMs: 5_000,
                }
              );

              const layout = await readWindowCellLayout(app);
              const linkX = Math.trunc(layout.gridX + layout.cellWidth * 1.5);
              const linkY = Math.trunc(layout.gridY + layout.cellHeight * 0.5);

              await waitForResult(
                async () => {
                  await app.input.moveMouseTo(linkX, linkY);
                  await app.input.setModifier('control', true);
                  try {
                    await app.input.setMouseButton('left', true);
                    await app.input.setMouseButton('left', false);
                  } finally {
                    await app.input.setModifier('control', false);
                  }
                  expect(await readFile(actionArgumentsPath, 'utf8')).toBe(
                    `${expectedTarget}\n`
                  );
                },
                {
                  message:
                    'Ctrl+click should run xdg-open for the visible link',
                  timeoutMs: 5_000,
                }
              );
            },
            {
              env: {
                PATH: `${directory}:${process.env.PATH ?? ''}`,
                SHELL: shellPath,
                HOME: homeDirectory,
              },
            }
          );
        } finally {
          await writeFile(shellReleasePath, 'release\n', 'utf8');
        }
      });
    });
  }

  for (const backend of ['opengl', 'cairo']) {
    it(`dims invalid paths and shows their modal error with ${backend}`, async (context) => {
      await withTemporaryDirectory(async (directory) => {
        const missing = join(directory, 'missing');
        const peer = join(directory, 'paths.mjs');
        const config = join(directory, 'connection.ini');
        const output = `\x1b[?25l\x1b]10;#ffffff\x07\x1b]11;#000000\x07${missing}\r\n${directory}\r\nhttps://example.test/tmp\r\n`;
        await writeFile(
          peer,
          `process.stdin.setRawMode(true); process.stdin.resume(); process.stdout.write(${JSON.stringify(output)});`
        );
        await writeFile(
          config,
          `[terminal]\nregex_link_decoration=validated\n[local]\ncommand_line=${process.execPath} ${peer}\n`
        );
        await runGtkTest(
          context,
          ['-c', config],
          async (app, evidence) => {
            const terminal = await app.getById('terminal_view');
            const layout = await readWindowCellLayout(app);
            await waitForResult(async () => {
              const frame = readTerminalGridPixels(
                await terminal.capture(),
                layout
              );
              const { cellWidth, cellHeight } = layout;
              let underlinePixels = 0;
              let validPixels = 0;
              let urlPixels = 0;
              for (let y = 0; y < Math.floor(cellHeight * 3); y++) {
                let dimRow = 0;
                for (
                  let x = 0;
                  x < Math.floor(cellWidth * missing.length);
                  x++
                ) {
                  const offset = (y * frame.width + x) * 4;
                  const [r, g, b] = frame.data.subarray(offset, offset + 3);
                  if (y < cellHeight && r === 99 && g === 99 && b === 99)
                    dimRow++;
                  if (r === 255 && g === 255 && b === 255) {
                    if (y >= cellHeight && y < cellHeight * 2) validPixels++;
                    if (y >= cellHeight * 2) urlPixels++;
                  }
                }
                underlinePixels = Math.max(underlinePixels, dimRow);
              }
              expect(underlinePixels).toBeGreaterThan(
                missing.length * cellWidth * 0.6
              );
              expect(validPixels).toBeGreaterThan(50);
              expect(urlPixels).toBeGreaterThan(50);
            });
            await evidence.captureEvidence('invalid-path-dimmed', async () =>
              app.capture()
            );
            await app.input.moveMouseTo(
              Math.trunc(layout.gridX + layout.cellWidth * 2.5),
              Math.trunc(layout.gridY + layout.cellHeight * 0.5)
            );
            await app.input.setModifier('control', true);
            try {
              await app.input.setMouseButton('left', true);
              await app.input.setMouseButton('left', false);
            } finally {
              await app.input.setModifier('control', false);
            }
            const dialog = await app.getById('hyperlink_command_error_dialog');
            expect((await dialog.info()).states).toContain('showing');
            expect((await app.output()).stderr).toContain(
              `expanded path does not exist: ${missing}`
            );
            await evidence.captureEvidence('invalid-path-error', async () =>
              app.capture()
            );
          },
          {
            env:
              backend === 'cairo'
                ? { GDK_GL: 'disable' }
                : { LIBGL_ALWAYS_SOFTWARE: '1' },
          }
        );
      });
    });
  }
});

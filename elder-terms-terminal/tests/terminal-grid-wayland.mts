// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.

import assert from 'node:assert/strict';
import { spawn, spawnSync } from 'node:child_process';
import { once } from 'node:events';
import { readFile, writeFile } from 'node:fs/promises';
import { renameSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { withWaylandHarness } from './docking-prototype/wayland-harness.mjs';

if (process.argv[2] === '--pty') {
  const path = process.argv[3];
  let acknowledgements = 0;
  const report = () => {
    writeFileSync(
      path + '.tmp',
      JSON.stringify({ grid: process.stdout.getWindowSize(), acknowledgements })
    );
    renameSync(path + '.tmp', path);
  };
  process.stdout.on('resize', report);
  process.stdin.setRawMode(true);
  process.stdin.on('data', () => {
    ++acknowledgements;
    report();
  });
  report();
  process.stdout.write('\x1b[?25l\x1b[48;2;220;48;66m \x1b[0m');
} else {
  const binary = resolve(process.argv[2]);
  await withWaylandHarness(null, async (h) => {
    const config = join(h.directory, 'drag.ini');
    const size = join(h.directory, 'pty-size');
    const input = (...args: string[]) => h.run('xdotool', args);
    const position = (x: number, y: number) =>
      input('mousemove', String(Math.floor(x)), String(Math.floor(y)));
    const pty = async (): Promise<{
      grid: number[];
      acknowledgements: number;
    }> => JSON.parse(await readFile(size, 'utf8'));
    const picture = async () => {
      const image = await h.capture('geometry');
      const frame = h.findColor(image, 24, 108, 164);
      const mark = h.findColor(image, 220, 48, 66);
      if (!mark || !frame) return;
      return {
        frame,
        cell: [mark.right - mark.left + 1, mark.bottom - mark.top + 1],
        extent: [frame.right - frame.left + 1, frame.bottom - frame.top + 1],
      };
    };
    await writeFile(
      config,
      `[general]\nname=Grid\ntype=local\ncompact_mode=true\nshow_border=true\nborder_width=8\nbackground=#186ca4\nexterior_background=#186ca4\n[terminal]\nwidth=72\nheight=16\nfont_zoom_mode=preserve-window\n[local]\ncommand_line=${process.execPath} ${fileURLToPath(import.meta.url)} --pty ${size}\n`
    );
    const app = spawn(binary, ['-c', config], {
      env: {
        ...h.env,
        WAYLAND_DEBUG: 'client',
        GIO_USE_VFS: 'local',
        XDG_CONFIG_HOME: join(h.directory, 'config'),
        XDG_DATA_HOME: join(h.directory, 'data'),
      },
      stdio: ['ignore', 'ignore', 'pipe'],
    });
    const closed = once(app, 'close');
    let protocol = '';
    app.stderr.on('data', (data: Buffer) => {
      protocol += data.toString();
    });
    try {
      await h.waitUntil(picture, 'painted terminal and marker');
      const maps = await readFile('/proc/' + app.pid + '/maps', 'utf8');
      const gdk = maps.match(/(\/\S+\/libgdk-3\.so\.\S+)/)?.[1];
      assert(gdk, 'missing GTK3 Wayland runtime');
      // This Ubuntu build restores an earlier size on Weston's release
      // configure. Check the actual loaded library; a local GTK build can
      // report the same version as the system package.
      const owner = spawnSync('dpkg-query', ['-S', gdk], {
        encoding: 'utf8',
      }).stdout?.split(': ')[0];
      const version =
        owner &&
        spawnSync('dpkg-query', ['-W', '-f=${Version}', owner], {
          encoding: 'utf8',
        }).stdout;
      const knownRestore =
        version === '3.24.41-4ubuntu1.3' &&
        (await h.run('weston', ['--version'])).trim() === 'weston 13.0.0' &&
        !process.argv.includes('--check-release');
      console.log('GTK3 runtime', gdk);
      const initial = (await picture())!;
      await position(initial.frame.left + 35, initial.frame.top + 60);
      await input('keydown', 'Super_L', 'mousedown', '1');
      await position(220, 220);
      await input('mouseup', '1', 'keyup', 'Super_L');
      await h.waitUntil(
        async () => ((await picture())?.frame.left ?? 1280) < 600,
        'window on desktop'
      );
      const grid = (await pty()).grid;
      const chrome = initial.extent.map(
        (value, i) => value - grid[i] * initial.cell[i]
      );
      const placed = (await picture())!;
      await position(placed.frame.left + 45, placed.frame.top + 65);
      await input('click', '1', 'key', 'ctrl+equal');
      await h.waitUntil(
        async () => ((await picture())?.cell[1] ?? 0) > initial.cell[1],
        'zoomed cell'
      );
      assert.deepEqual(
        (await picture())!.extent,
        initial.extent,
        'zoom must keep the window size'
      );
      for (const axis of [1, 0]) {
        const start = (await picture())!;
        const { left, top, right, bottom } = start.frame;
        const x = axis === 0 ? right - 2 : (left + right) / 2;
        const y = axis === 1 ? bottom - 2 : (top + bottom) / 2;
        await position(x, y);
        await input('mousedown', '1');
        let held = (await pty()).grid;
        const dragGrids = [held];
        let offset = 0;
        try {
          for (const cells of [2, 4]) {
            const distance = Math.floor(start.cell[axis] * (cells + 0.5));
            await position(
              x + (axis === 0 ? distance : 0),
              y + (axis === 1 ? distance : 0)
            );
            await h.waitUntil(
              async () => {
                const now = await picture();
                const count = (await pty()).grid[axis];
                return (
                  now &&
                  count > held[axis] &&
                  now.extent[axis] === chrome[axis] + count * start.cell[axis]
                );
              },
              'whole-cell drag on ' + ['width', 'height'][axis]
            );
            held = (await pty()).grid;
            dragGrids.push(held);
          }
        } finally {
          offset = protocol.length;
          await input('mouseup', '1');
        }
        await h.waitUntil(
          () =>
            /xdg_toplevel[@#]\d+\.configure\(0, 0,[\s\S]*xdg_surface[@#]\d+\.ack_configure/.test(
              protocol.slice(offset)
            ),
          'release configure'
        );
        const ack = (await pty()).acknowledgements;
        await input('key', 'z');
        await h.waitUntil(
          async () => (await pty()).acknowledgements > ack,
          'PTY after release'
        );
        const released = (await pty()).grid;
        const after = (await picture())!;
        assert.equal(
          after.extent[axis],
          chrome[axis] + released[axis] * start.cell[axis],
          'released grid matches visible cells'
        );
        const geometries = (text: string): string[] =>
          text.match(/xdg_surface[@#]\d+\.set_window_geometry\([^)]+\)/g) ?? [];
        const beforeRelease = geometries(protocol.slice(0, offset));
        const lastHeld = beforeRelease[beforeRelease.length - 1];
        const submissions = geometries(protocol.slice(offset));
        assert(lastHeld);
        if (knownRestore) {
          assert(
            dragGrids.some((grid) =>
              grid.every((value, i) => value === released[i])
            ),
            'unexpected release grid'
          );
          assert(
            submissions.every((value) => beforeRelease.includes(value)),
            'unexpected release geometry'
          );
        } else {
          assert.deepEqual(released, held);
          assert(
            submissions.every((value) => value === lastHeld),
            'intermediate resize on release'
          );
        }
        console.log(
          ['width', 'height'][axis],
          'held',
          held,
          'released',
          released,
          'intermediate resize',
          submissions.some((value) => value !== lastHeld)
        );
      }
      const normal = (await picture())!.extent;
      const normalGrid = (await pty()).grid;
      const assignedSize = (offset: number, width: number, height: number) => {
        const sizes =
          protocol
            .slice(offset)
            .match(/xdg_surface[@#]\d+\.set_window_geometry\([^)]+\)/g) ?? [];
        return sizes[sizes.length - 1]?.endsWith(
          ', ' + width + ', ' + height + ')'
        );
      };
      for (const key of ['m', 'f']) {
        const offset = protocol.length;
        await input('key', 'Super_L+Shift_L+' + key);
        await h.waitUntil(
          async () =>
            assignedSize(offset, 1280, 720) &&
            (await pty()).grid[1] > normalGrid[1],
          'desktop allocation'
        );
        await input('key', 'Super_L+Shift_L+' + key);
        await h.waitUntil(async () => {
          const now = await picture();
          return (
            now &&
            now.extent.every((v, i) => v === normal[i]) &&
            (await pty()).grid.every((v, i) => v === normalGrid[i])
          );
        }, 'restored normal window and PTY');
      }
      const offset = protocol.length;
      await input('key', 'Super_L+Shift_L+Left');
      await h.waitUntil(
        async () =>
          assignedSize(offset, 640, 720) &&
          (await pty()).grid[1] > normalGrid[1],
        'half-screen tile and PTY'
      );
    } finally {
      app.kill();
      await closed;
    }
  });
}

// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

import { strict as assert } from 'node:assert';
import { execFileSync } from 'node:child_process';

// The Adwaita window is at the Xvfb origin. Sample a vertical strip clear
// of its caption and menu labels. Detect the first dark row of the empty PTY.
const frames = execFileSync('ffmpeg', [
  '-loglevel',
  'error',
  '-i',
  process.argv[2],
  '-vf',
  'crop=2:128:114:0',
  '-pix_fmt',
  'rgb24',
  '-f',
  'rawvideo',
  '-',
]);
const stride = 2 * 3;
const size = stride * 128;
const heights: number[] = [];
const tones = new Set<number>();
for (let offset = 0; offset + size <= frames.length; offset += size) {
  let row = 40;
  while (row < 128 && frames[offset + row * stride] >= 64) ++row;
  if (row === 40 || row === 128) continue;
  heights.push(row);
  tones.add(frames.readUIntBE(offset + 16 * stride, 3));
}
const first = heights[0];
const smaller = heights.findIndex((height) => height < first - 4);
assert.ok(
  smaller > 0,
  'compact title bar must give more space to the terminal'
);
assert.ok(
  heights.slice(smaller).includes(first),
  'title bar height must recover'
);
assert.ok(
  tones.size >= 3,
  'header must show multiple stages of the visual alert'
);

// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

import { strict as assert } from 'node:assert';
import { execFileSync } from 'node:child_process';

const width = 180;
const height = 54;
const size = width * height * 3;
const frames = execFileSync(
  'ffmpeg',
  [
    '-loglevel',
    'error',
    '-i',
    process.argv[2],
    '-pix_fmt',
    'rgb24',
    '-f',
    'rawvideo',
    '-',
  ],
  { maxBuffer: 8 * 1024 * 1024 }
);

// Measure the painted lamps, including shading and curved edges. The gap
// between CONN and SD must leave room for an inactive LOG indicator.
const counts: number[] = [];
for (let frame = 0; frame + size <= frames.length; frame += size) {
  const spans = new Map<number, Set<number>>();
  for (let y = 0; y < height; ++y) {
    for (let x = 0; x < width; ++x) {
      const index = frame + (y * width + x) * 3;
      const [r, g, b] = frames.subarray(index, index + 3);
      if (g < Math.max(r, b) + 30) continue;
      if (!spans.has(x)) spans.set(x, new Set<number>());
      spans.get(x)!.add(g);
    }
  }
  const columns = [...spans.keys()].sort((a, b) => a - b);
  const starts = columns.filter((x) => !spans.has(x - 1));
  for (const x of starts) {
    let end = x;
    while (spans.has(end)) ++end;
    assert.ok(end - x >= 14 && end - x <= 18, 'lamp diameter');
    const centre = spans.get(Math.floor((x + end) / 2))!;
    assert.ok(
      centre.size > 6 && centre.size > spans.get(x)!.size,
      'shaded round lamp'
    );
  }
  if (starts.length === 3) {
    assert.ok(starts[1] - starts[0] >= 48 && starts[2] - starts[1] >= 24);
  }
  counts.push(starts.length);
}
assert.ok(counts.includes(1), 'CONN must remain lit at rest');
assert.ok(counts.includes(3), 'SD and RD must light on the round-trip');
assert.equal(counts[counts.length - 1], 1, 'traffic lights must extinguish');

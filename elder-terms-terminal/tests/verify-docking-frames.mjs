// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

// Two 64x64 crops each straddle a straight edge on the black Xvfb desktop.
const pixels = readFileSync(0);
const stride = 128 * 64 * 3;
assert.equal(pixels.length % stride, 0);
assert.ok(pixels.length >= 2 * stride, 'expected recorded docking frames');
let initial;
for (let frame = 0; frame < pixels.length / stride; ++frame) {
  const solid = (x, y) => {
    const index = frame * stride + (y * 128 + x) * 3;
    return Math.max(pixels[index], pixels[index + 1], pixels[index + 2]) > 48;
  };
  let right = -1;
  let bottom = -1;
  for (let i = 0; i < 64; ++i) {
    if (solid(i, 20)) right = i;
    if (solid(64 + 20, i)) bottom = i;
  }
  if (!initial) {
    assert.ok(
      right > 8 && bottom > 8 && right < 63 && bottom < 63,
      'window edges in the first frame'
    );
    initial = [right, bottom];
  }
  assert.deepEqual([right, bottom], initial, 'window edges in frame ' + frame);
}
console.log('Verified window edges in ' + pixels.length / stride + ' frames');

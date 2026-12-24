// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

import { readFileSync } from 'node:fs';
import { PNG } from 'pngjs';

// The peer clears the terminal. Find the top of the empty black client area
// beside the first cell, independently of title bar and menu heights.
const { data, width, height } = PNG.sync.read(readFileSync(process.argv[2]));
const light = (x: number, y: number) => data[4 * (y * width + x) + 1];
const dark = (row: number) => [64, 115, 175].every((x) => light(x, row) < 56);
let row = 30;
while (row + 28 < height && !(dark(row) && dark(row + 8))) ++row;
let filled = 0;
for (let y = row; y < row + 26; ++y) {
  let run = 0;
  for (let x = 3; x < 36; ++x) {
    run = light(x, y) >= 128 ? run + 1 : 0;
    if (run >= 5) {
      ++filled;
      break;
    }
  }
}
console.log(filled);

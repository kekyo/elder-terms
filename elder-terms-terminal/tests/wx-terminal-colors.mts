// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

import { readFileSync } from 'node:fs';
import { PNG } from 'pngjs';

// Count pixels on the shaded faces of the lit red (CONN, LOG) and inactive
// blue (SD, RD) lamps. Ignore neutral reflections, text and the panel itself.
const { data } = PNG.sync.read(readFileSync(process.argv[2]));
let lit = 0;
let unlit = 0;
for (let i = 0; i < data.length; i += 4) {
  if (data[i] > data[i + 2] + 60) ++lit;
  if (data[i + 2] > data[i] + 60) ++unlit;
}
if (lit < 320 || lit > 530 || unlit < 320 || unlit > 530) process.exitCode = 1;

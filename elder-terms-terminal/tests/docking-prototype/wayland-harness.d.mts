// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.

import type { PNG } from 'pngjs';
import type { ChildProcess } from 'node:child_process';

interface Bounds {
  left: number;
  top: number;
  right: number;
  bottom: number;
}

interface WaylandHarness {
  directory: string;
  env: NodeJS.ProcessEnv;
  app: ChildProcess | undefined;
  readonly output: string;
  readonly errors: string;
  pause(milliseconds: number): Promise<void>;
  point(x: number, y: number): Promise<void>;
  drag(
    from: { x: number; y: number },
    to: { x: number; y: number },
    steps?: number,
    cancel?: boolean,
    beforeRelease?: () => Promise<void>
  ): Promise<void>;
  run(
    program: string,
    args: string[],
    env?: NodeJS.ProcessEnv
  ): Promise<string>;
  capture(name: string): Promise<PNG>;
  findColor(
    image: PNG,
    red: number,
    green: number,
    blue: number,
    tolerance?: number,
    bounds?: Partial<Bounds>
  ): (Bounds & { count: number }) | undefined;
  waitUntil(
    predicate: () => unknown,
    description: string,
    timeout?: number
  ): Promise<void>;
}

/**
 * Starts an isolated Weston compositor on the outer X display.
 * @param binary Optional GTK pilot executable. Pass null to launch a product terminal.
 * @param callback Runs while the compositor and its screenshot helpers are available.
 * @returns Completion after releasing the compositor and its temporary directory.
 */
export declare const withWaylandHarness: (
  binary: string | null,
  callback: (harness: WaylandHarness) => Promise<void>
) => Promise<void>;

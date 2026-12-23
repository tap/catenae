// Copyright 2026 Timothy Place
import assert from "node:assert/strict";
import {set_channel_1_gain, set_channel_1_pan} from "./mixer.ts";

const writes = [];
const write = (path, value) => { writes.push([path, value]); return true; };
assert.equal(set_channel_1_gain(write, -6), true);
assert.equal(set_channel_1_pan(write, 0.1), true);
for (const invalid of [NaN, Infinity, -6, "0", 1e64]) {
    assert.equal(set_channel_1_pan(write, invalid), false);
}
assert.equal(set_channel_1_gain(() => false, -6), false);
assert.deepEqual(writes, [["/channel/1/gain", -6], ["/channel/1/pan", Math.fround(0.1)]]);

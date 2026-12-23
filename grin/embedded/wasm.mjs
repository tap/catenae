// Copyright 2026 Timothy Place
// The Python harness supplies the independent vectors. Limit each module to two pages.
import { readFileSync } from 'node:fs';
import assert from 'node:assert/strict';

const [, , path, inputHex, outputHex, bits] = process.argv;
const mod = new WebAssembly.Module(readFileSync(path));
assert.deepEqual(WebAssembly.Module.imports(mod), []);
const {memory, probe, __heap_base} = new WebAssembly.Instance(mod).exports;
const address = __heap_base.value + 1;
const input = Buffer.from(inputHex, 'hex');
assert.equal(memory.buffer.byteLength, 131072);
assert.equal(address % 4, 1);
const view = Buffer.from(memory.buffer, address - 1, input.length + 2);
for (const short of [1, 0]) {
    view.fill(0x5a);
    input.copy(view, 1);
    assert.equal(probe(address, input.length - short, Number(bits)), 1 - short);
    assert.equal(view[0], 0x5a);
    assert.equal(view.at(-1), 0x5a);
    assert.equal(view.subarray(1, -1).toString('hex'), short ? inputHex : outputHex);
}

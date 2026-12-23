// Copyright 2026 Timothy Place
// The Python harness supplies the independent vectors. Limit each module to two pages.
import { readFileSync } from 'node:fs';
import assert from 'node:assert/strict';

const [, , path, inputHex, outputHex, bits, nativeHex, resultHex] = process.argv;
const mod = new WebAssembly.Module(readFileSync(path));
assert.deepEqual(WebAssembly.Module.imports(mod), []);
const {memory, probe, __heap_base} = new WebAssembly.Instance(mod).exports;
const address = __heap_base.value + 1;
const input = Buffer.from(inputHex, 'hex');
assert.equal(memory.buffer.byteLength, 131072);
assert.equal(address % 4, 1);
const view = Buffer.from(memory.buffer, address - 1, input.length + 2);
const aligned = __heap_base.value + 128;
const native = Buffer.from(nativeHex, 'hex');
const words = Buffer.from(memory.buffer, aligned - 1, native.length + 2);
assert.equal(aligned % 4, 0);
assert.ok(address + input.length + 1 < aligned - 1);
for (const short of [1, 0]) {
    view.fill(0x5a);
    input.copy(view, 1);
    words.fill(0xcc);
    native.copy(words, 1);
    assert.equal(probe(address, input.length - short, native.length ? aligned : Number(bits)), 1 - short);
    assert.equal(words[0], 0xcc);
    assert.equal(words.at(-1), 0xcc);
    assert.equal(words.subarray(1, -1).toString('hex'), short ? nativeHex : resultHex);
    assert.equal(view[0], 0x5a);
    assert.equal(view.at(-1), 0x5a);
    assert.equal(view.subarray(1, -1).toString('hex'), short ? inputHex : outputHex);
}

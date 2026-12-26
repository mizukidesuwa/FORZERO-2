// @ts-check
import assert from 'node:assert/strict';
import test from 'node:test';
import { deflateRawSync, inflateRawSync } from 'node:zlib';
import { createDeterministicZip } from './deterministic-zip.mjs';
import { makeMapAuthorKit } from './build-map-author-kit.mjs';
import { readDeterministicZipEntries } from './zip-test-reader.mjs';

function origReadLocalZip(archive) {
  const files = new Map();
  for (let at = 0; archive.readUInt32LE(at) === 0x04034b50;) {
    const end = at + 30 + archive.readUInt16LE(at + 26);
    const size = archive.readUInt32LE(at + 18);
    const name = archive.toString('utf8', at + 30, end);
    files.set(name, inflateRawSync(archive.subarray(end, end + size)));
    at = end + size;
  }
  return files;
}

function makeManualLocalHeader({ name, raw, method = 8, flags = 0x800, extra = Buffer.alloc(0) }) {
  const nameBuf = Buffer.from(name, 'utf8');
  const comp = method === 8 ? deflateRawSync(raw) : raw;
  const h = Buffer.alloc(30);
  h.writeUInt32LE(0x04034b50, 0);
  h.writeUInt16LE(20, 4);
  h.writeUInt16LE(flags, 6);
  h.writeUInt16LE(method, 8);
  h.writeUInt32LE(comp.length, 18);
  h.writeUInt32LE(raw.length, 22);
  h.writeUInt16LE(nameBuf.length, 26);
  h.writeUInt16LE(extra.length, 28);
  const eocd = Buffer.alloc(22);
  eocd.writeUInt32LE(0x06054b50, 0);
  return Buffer.concat([h, nameBuf, extra, comp, eocd]);
}

test('readDeterministicZipEntries handles single, multi, nested, empty, UTF-8, binary, and real kit zip', async () => {
  const single = createDeterministicZip([{ name: 'hello.txt', data: Buffer.from('hello') }]);
  assert.deepEqual([...readDeterministicZipEntries(single).entries()], [['hello.txt', Buffer.from('hello')]]);

  const multi = createDeterministicZip([
    { name: 'a/b/nested.bin', data: Buffer.from([0, 1, 2, 255, 128]) },
    { name: 'empty.txt', data: Buffer.alloc(0) },
    { name: '目录/测试文件.json', data: Buffer.from('{"ok":true}', 'utf8') },
  ]);
  const parsedMulti = readDeterministicZipEntries(multi);
  const origMulti = origReadLocalZip(multi);
  assert.deepEqual([...parsedMulti.keys()], [...origMulti.keys()]);
  for (const [k, v] of origMulti) assert.ok(parsedMulti.get(k)?.equals(v), k);

  // Uint8Array input view works identically
  const u8View = new Uint8Array(multi.buffer, multi.byteOffset, multi.byteLength);
  assert.deepEqual([...readDeterministicZipEntries(u8View).keys()], [...origMulti.keys()]);

  // Real kit archive parity
  const { archive } = await makeMapAuthorKit();
  const parsedKit = readDeterministicZipEntries(archive);
  const origKit = origReadLocalZip(archive);
  assert.equal(parsedKit.size, origKit.size);
  for (const [k, v] of origKit) assert.ok(parsedKit.get(k)?.equals(v), `Mismatch for ${k}`);

  // Stored method (0) with extra field supported cleanly
  const stored = makeManualLocalHeader({
    name: 'stored.bin',
    raw: Buffer.from('abc123'),
    method: 0,
    extra: Buffer.from([0xaa, 0xbb, 0xcc, 0xdd]),
  });
  assert.ok(readDeterministicZipEntries(stored).get('stored.bin')?.equals(Buffer.from('abc123')));
});

test('readDeterministicZipEntries rejects truncated and unsupported entries explicitly', () => {
  const valid = createDeterministicZip([{ name: 'a.txt', data: Buffer.from('abcdef') }]);
  assert.throws(() => readDeterministicZipEntries(valid.subarray(0, 10)), /Truncated/);
  assert.throws(() => readDeterministicZipEntries(valid.subarray(0, 34)), /Truncated/);
  assert.throws(() => readDeterministicZipEntries(valid.subarray(0, 36)), /Truncated/);

  const badTail = Buffer.from(valid);
  const firstEntryEnd = 30 + badTail.readUInt16LE(26) + badTail.readUInt16LE(28) + badTail.readUInt32LE(18);
  badTail.writeUInt32LE(0x11223344, firstEntryEnd);
  assert.throws(() => readDeterministicZipEntries(badTail), /Unexpected ZIP record signature/);

  const badMethod = makeManualLocalHeader({ name: 'bad.bin', raw: Buffer.from('x'), method: 12 });
  assert.throws(() => readDeterministicZipEntries(badMethod), /Unsupported ZIP compression method/);

  const withDataDesc = makeManualLocalHeader({ name: 'dd.bin', raw: Buffer.from('x'), flags: 0x08 });
  assert.throws(() => readDeterministicZipEntries(withDataDesc), /data descriptor/);
});

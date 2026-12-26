// @ts-check
import { inflateRawSync } from 'node:zlib';

const LOCAL_FILE_HEADER_SIG = 0x04034b50;
const CENTRAL_DIR_HEADER_SIG = 0x02014b50;
const END_OF_CENTRAL_DIR_SIG = 0x06054b50;
const FLAG_DATA_DESCRIPTOR = 0x08;
const METHOD_STORED = 0;
const METHOD_DEFLATE = 8;

/**
 * Test-layer reader for deterministic ZIP32 archives produced by `createDeterministicZip`.
 * Parses local file headers only and fails clearly on truncation or unsupported features.
 * @param {Buffer | Uint8Array} archive
 * @returns {Map<string, Buffer>}
 */
export function readDeterministicZipEntries(archive) {
  const buf = Buffer.isBuffer(archive)
    ? archive
    : Buffer.from(archive.buffer, archive.byteOffset, archive.byteLength);
  /** @type {Map<string, Buffer>} */
  const files = new Map();
  let at = 0;

  while (at + 4 <= buf.length && buf.readUInt32LE(at) === LOCAL_FILE_HEADER_SIG) {
    if (at + 30 > buf.length) {
      throw new Error(`Truncated ZIP local file header at offset ${at}`);
    }
    const flags = buf.readUInt16LE(at + 6);
    if ((flags & FLAG_DATA_DESCRIPTOR) !== 0) {
      throw new Error(`Unsupported ZIP data descriptor flag (0x${flags.toString(16)}) at offset ${at}`);
    }
    const method = buf.readUInt16LE(at + 8);
    if (method !== METHOD_STORED && method !== METHOD_DEFLATE) {
      throw new Error(`Unsupported ZIP compression method ${method} at offset ${at}`);
    }
    const compressedSize = buf.readUInt32LE(at + 18);
    const uncompressedSize = buf.readUInt32LE(at + 22);
    const nameLen = buf.readUInt16LE(at + 26);
    const extraLen = buf.readUInt16LE(at + 28);

    const nameStart = at + 30;
    const nameEnd = nameStart + nameLen;
    const dataStart = nameEnd + extraLen;
    const dataEnd = dataStart + compressedSize;
    if (dataEnd > buf.length) {
      throw new Error(`Truncated ZIP entry payload at offset ${at} (need ${dataEnd}, have ${buf.length})`);
    }

    const name = buf.toString('utf8', nameStart, nameEnd);
    const slice = buf.subarray(dataStart, dataEnd);
    const data = method === METHOD_DEFLATE ? inflateRawSync(slice) : Buffer.from(slice);
    if (data.length !== uncompressedSize) {
      throw new Error(`ZIP uncompressed size mismatch for '${name}': expected ${uncompressedSize}, got ${data.length}`);
    }
    files.set(name, data);
    at = dataEnd;
  }

  if (at + 4 > buf.length) {
    throw new Error(`Truncated ZIP archive tail at offset ${at} (have ${buf.length})`);
  }
  const endSig = buf.readUInt32LE(at);
  if (endSig !== CENTRAL_DIR_HEADER_SIG && endSig !== END_OF_CENTRAL_DIR_SIG) {
    throw new Error(`Unexpected ZIP record signature 0x${endSig.toString(16)} at offset ${at}`);
  }
  return files;
}

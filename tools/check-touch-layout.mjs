// Offline layout check for the UniversalHID 90.1 DigitizerReport fixture.
// No network, device access or dependencies. Run with Node.js 18+.
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'

function checkDescriptor(file) {
  const line = readFileSync(file, 'utf8').split(/\r?\n/).find(s => s.includes('DigitizerReport descriptor '))
  assert.ok(line, 'Expected the DigitizerReport line in descriptors.txt')
  const hex = line.slice(line.indexOf(':') + 1).trim().split(/\s+/)
  assert.ok(hex.every(x => /^[\da-f]{2}$/i.test(x)))
  const bytes = Buffer.from(hex.join(''), 'hex')
  assert.equal(bytes.length, 481)
  // Only the short items used by this fixture. Offsets include the report ID.
  let page, size, count, max, id, usages = [], bit = 8
  const fields = []
  for (let i = 0; i < bytes.length;) {
    const op = bytes[i++]
    const len = [0, 1, 2, 4][op & 3]
    const value = len ? bytes.readUIntLE(i, len) : 0
    i += len
    switch (op & 0xfc) {
      case 0x04: page = value; break
      case 0x08: usages.push(value); break
      case 0x14: break // Logical minimum
      case 0x24: max = value; break
      case 0x74: size = value; break
      case 0x84: assert.equal(id, undefined); id = value; break
      case 0x94: count = value; break
      case 0x80:
        fields.push({page, usages, bit, size, count, max})
        bit += size * count
        usages = []
        break
      case 0xa0: case 0xc0: usages = []; break
      default: throw Error('Unexpected HID item 0x' + op.toString(16))
    }
  }
  assert.equal(id, 9)
  assert.equal(bit, 464)
  const find = (p, u) => fields.filter(f => f.page === p && f.usages.includes(u))
  const shape = f => [f.bit, f.size, f.count]
  for (const [usage, offset] of [[0x54, 8], [0x55, 16]]) {
    assert.deepEqual(find(13, usage).map(f => [...shape(f), f.max]), [[offset, 8, 1, 5]])
  }
  assert.deepEqual(find(13, 0x51).map(f => [...shape(f), f.max]),
    [24, 64, 104, 144, 184].map(start => [start, 5, 1, 4]))
  assert.deepEqual(find(0xff1a, 0xe0f4).map(shape), [[320, 8, 5]])
  assert.deepEqual(find(0xff00, 0x102).map(shape), [[360, 8, 8]])
  console.log('Descriptor OK (ID 9, 58 bytes, five contacts, vendor fields at 40 and 45)')
}

if (process.argv[2]) checkDescriptor(process.argv[2])
// Artificial byte markers, never sent to a device.
const sample = Buffer.alloc(58)
sample.set([1, 2, 3, 4, 5], 40)
const tag = 0x0807060504030201n
sample.writeBigUInt64LE(tag, 45)
assert.equal(sample[44], 5)
assert.equal(sample.readBigUInt64LE(45), tag)
const shifted = Buffer.from(sample)
shifted.writeUIntLE(0x060504030201, 44, 6)
assert.equal(shifted[44], 1)
assert.notEqual(shifted.readBigUInt64LE(45), tag)
console.log('Synthetic check OK (a write at 44 changes the fifth marker from 5 to 1)')

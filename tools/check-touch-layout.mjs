// Offline layout check for:
//   1. The compressed 12-contact BLE HID report map in firmware/ios_ble_hid_multitouch_12/
//   2. The UniversalHID 90.1 DigitizerReport fixture (optional descriptors.txt arg)
// No network, device access or dependencies. Run with Node.js 18+.
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { fileURLToPath } from 'node:url'
import { dirname, join } from 'node:path'

const repoRoot = dirname(dirname(fileURLToPath(import.meta.url)))

function parseHidItems(bytes) {
  let g = { page: undefined, size: undefined, count: undefined, max: undefined, min: undefined, id: undefined }
  const stack = []
  let usages = []
  let bit = 0
  const fields = []

  for (let i = 0; i < bytes.length;) {
    const op = bytes[i++]
    const len = [0, 1, 2, 4][op & 3]
    const value = len ? bytes.readUIntLE(i, len) : 0
    i += len
    switch (op & 0xfc) {
      case 0x04: g.page = value; break
      case 0x08: usages.push(value); break
      case 0x14: g.min = value; break
      case 0x24: g.max = value; break
      case 0x74: g.size = value; break
      case 0x84:
        assert.equal(g.id, undefined, 'Expected a single Report ID in this descriptor')
        g.id = value
        break
      case 0x94: g.count = value; break
      case 0xa4: stack.push({ ...g }); break // Push
      case 0xb4:
        assert.ok(stack.length > 0, 'HID Pop underflow')
        g = stack.pop()
        break // Pop
      case 0x80:
        fields.push({ ...g, usages: [...usages], bit })
        bit += g.size * g.count
        usages = []
        break
      case 0xa0: case 0xc0: usages = []; break
      default: throw Error('Unexpected HID item 0x' + op.toString(16))
    }
  }
  assert.equal(stack.length, 0, 'Unbalanced HID Push/Pop stack')
  return { id: g.id, totalBits: bit, fields }
}

function checkCompressed12Sketch() {
  const sketchPath = join(repoRoot, 'firmware', 'ios_ble_hid_multitouch_12', 'ios_ble_hid_multitouch_12.ino')
  const src = readFileSync(sketchPath, 'utf8')
  const macroMatch = src.match(/#define\s+HID_TOUCH_FINGER_SLOT_12_DESC\s+([\s\S]*?)\n\n/)
  const mapMatch = src.match(/static uint8_t multitouch12ReportMap\[\]\s*=\s*\{([\s\S]*?)\};/)
  assert.ok(macroMatch, 'Expected HID_TOUCH_FINGER_SLOT_12_DESC macro')
  assert.ok(mapMatch, 'Expected multitouch12ReportMap array')

  const stripComments = s => s.replace(/\/\*[\s\S]*?\*\//g, '').replace(/\/\/.*$/gm, '')
  const expanded = stripComments(mapMatch[1])
    .replace(/HID_TOUCH_FINGER_SLOT_12_DESC/g, stripComments(macroMatch[1]).replace(/\\\r?\n/g, ' '))
    .replace(/MAX_CONTACTS/g, '12')
  const tokens = expanded.split(',').map(s => s.trim()).filter(Boolean)
  const bytes = Buffer.from(tokens.map(t => Number(t)))

  assert.equal(bytes.length, 511, `Expected 511-byte report map, got ${bytes.length}`)
  assert.ok(bytes.length <= 512, 'Report map must fit within 512-byte BLE GATT limit')

  const { id, totalBits, fields } = parseHidItems(bytes)
  assert.equal(id, 1)
  assert.equal(totalBits, 73 * 8, 'Expected 73-byte input report payload (excluding Report ID)')

  const find = (p, u) => fields.filter(f => f.page === p && f.usages.includes(u))
  assert.equal(find(0x0d, 0x42).length, 12, 'Expected 12 Tip Switch fields')
  assert.equal(find(0x0d, 0x30).length, 12, 'Expected 12 Tip Pressure fields')
  assert.equal(find(0x0d, 0x51).length, 12, 'Expected 12 Contact ID fields')
  assert.equal(find(0x01, 0x30).length, 12, 'Expected 12 X/Y coordinate pairs')
  for (let i = 0; i < 12; i++) {
    const base = i * 48
    assert.deepEqual([find(0x0d, 0x42)[i].bit, find(0x0d, 0x42)[i].size], [base, 1])
    assert.deepEqual([find(0x0d, 0x30)[i].bit, find(0x0d, 0x30)[i].size, find(0x0d, 0x30)[i].max], [base + 1, 7, 127])
    assert.deepEqual([find(0x0d, 0x51)[i].bit, find(0x0d, 0x51)[i].size], [base + 8, 8])
    const xy = find(0x01, 0x30)[i]
    assert.deepEqual([xy.bit, xy.size, xy.count, xy.max], [base + 16, 16, 2, 10000])
    assert.deepEqual(xy.usages, [0x30, 0x31])
  }
  const cc = find(0x0d, 0x54)
  assert.equal(cc.length, 1)
  assert.deepEqual([cc[0].bit, cc[0].size, cc[0].count, cc[0].max], [12 * 48, 8, 1, 12])
  console.log('12-finger BLE descriptor OK (ID 1, 511 B map <= 512 B, 73 B report, 12 full-precision slots)')
}

function checkCoreDeviceDescriptor(file) {
  const line = readFileSync(file, 'utf8').split(/\r?\n/).find(s => s.includes('DigitizerReport descriptor '))
  assert.ok(line, 'Expected the DigitizerReport line in descriptors.txt')
  const hex = line.slice(line.indexOf(':') + 1).trim().split(/\s+/)
  assert.ok(hex.every(x => /^[\da-f]{2}$/i.test(x)))
  const bytes = Buffer.from(hex.join(''), 'hex')
  assert.equal(bytes.length, 481)

  const { id, totalBits, fields } = parseHidItems(bytes)
  assert.equal(id, 9)
  // parseHidItems counts payload bits excluding Report ID; CoreDevice table adds 8 bits for ID 9.
  assert.equal(totalBits + 8, 464)
  const find = (p, u) => fields.filter(f => f.page === p && f.usages.includes(u))
  const shape = f => [f.bit + 8, f.size, f.count]
  for (const [usage, offset] of [[0x54, 8], [0x55, 16]]) {
    assert.deepEqual(find(13, usage).map(f => [...shape(f), f.max]), [[offset, 8, 1, 5]])
  }
  assert.deepEqual(find(13, 0x51).map(f => [...shape(f), f.max]),
    [24, 64, 104, 144, 184].map(start => [start, 5, 1, 4]))
  assert.deepEqual(find(0xff1a, 0xe0f4).map(shape), [[320, 8, 5]])
  assert.deepEqual(find(0xff00, 0x102).map(shape), [[360, 8, 8]])
  console.log('CoreDevice descriptor OK (ID 9, 58 bytes, five contacts, vendor fields at 40 and 45)')
}

checkCompressed12Sketch()
if (process.argv[2]) checkCoreDeviceDescriptor(process.argv[2])

// Artificial byte markers for CoreDevice offset check, never sent to a device.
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
console.log('Synthetic CoreDevice check OK (a write at 44 changes the fifth marker from 5 to 1)')

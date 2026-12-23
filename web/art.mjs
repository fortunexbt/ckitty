// Draws the few picture files the page needs, from the same C as everything
// else: the wall tile and first window shown before the script runs, the icons
// and the link preview. Run: node web/art.mjs
import { readFileSync, writeFileSync } from 'node:fs'
import { deflateSync } from 'node:zlib'

const here = new URL('./public/', import.meta.url)
const { instance } = await WebAssembly.instantiate(readFileSync(new URL('ckitty.wasm', here)), { env: {}, wasi_snapshot_preview1: { proc_exit() {} } })
const c = instance.exports, mem = new Uint8Array(c.memory.buffer)
c._initialize?.()
const say = s => { const b = Buffer.from(s); mem.set(b, c.text_at()); mem[c.text_at() + b.length] = 0 }

const crcTable = Array.from({ length: 256 }, (_, n) => { for (let k = 0; k < 8; k++) n = n & 1 ? 0xedb88320 ^ (n >>> 1) : n >>> 1; return n >>> 0 })
const crc = b => { let c = 0xffffffff; for (const x of b) c = crcTable[(c ^ x) & 255] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0 }
const chunk = (type, data) => { const b = Buffer.concat([Buffer.from(type), data]), o = Buffer.alloc(b.length + 8); o.writeUInt32BE(data.length); b.copy(o, 4); o.writeUInt32BE(crc(b), b.length + 4); return o }

class Art {
  constructor(w, h, fill) { this.w = w; this.h = h; this.px = new Uint8Array(w * h * 4); if (fill) this.bar(0, 0, w, h, fill) }
  dot(x, y, [r, g, b, a = 255]) { if (x >= 0 && y >= 0 && x < this.w && y < this.h && a) this.px.set([r, g, b, 255], (y * this.w + x) * 4) }
  bar(x0, y0, x1, y1, color) { const v = rgb(color); for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) this.dot(x, y, v) }
  png(scale = 1) {
    const w = this.w * scale, h = this.h * scale, raw = Buffer.alloc((w * 4 + 1) * h)
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
      const at = (Math.floor(y / scale) * this.w + Math.floor(x / scale)) * 4
      raw.set(this.px.subarray(at, at + 4), y * (w * 4 + 1) + 1 + x * 4)
    }
    const head = Buffer.alloc(13); head.writeUInt32BE(w); head.writeUInt32BE(h, 4); head.set([8, 6, 0, 0, 0], 8)
    return Buffer.concat([Buffer.from('\x89PNG\r\n\x1a\n', 'latin1'), chunk('IHDR', head), chunk('IDAT', deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))])
  }
}
const rgb = s => [1, 3, 5].map(i => parseInt(s.slice(i, i + 2), 16))
const TONES = ['#0f1230', '#151a3d', '#1b2149', '#2b2750', '#4b3154', '#7c4350', '#ab5c48', '#d98a50', '#f3b868']
const hash = (x, y) => { let h = Math.imul(x, 374761393) + Math.imul(y, 668265263); h = Math.imul(h ^ (h >>> 13), 1274126177); return ((h ^ (h >>> 16)) >>> 0) / 4294967296 }

function wall(art, lights = [], wrap = false) {
  const B = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5]
  for (let y = 0; y < art.h; y++) for (let x = 0; x < art.w; x++) {
    const course = Math.floor(y / 8), inY = y % 8, s = x + (course % 2 ? 8 : 0)
    const brick = wrap ? Math.floor(s / 16) % (art.w / 16) : Math.floor(s / 16), r = hash(brick, course), mortar = inY === 7 || s % 16 === 15
    let v = mortar ? 0.8 : r > 0.86 ? 2.5 : r < 0.2 ? 1.5 : 2
    if (!mortar && inY === 0 && r > 0.45) v += 0.5
    let light = 0
    for (const p of lights) {
      const dx = Math.max(p.x - x, 0, x - p.x - p.w), dy = Math.max(p.y - y, 0, y - p.y - p.h), d = Math.sqrt(dx * dx + dy * dy * 1.25)
      light += 5.4 / (1 + (d / 13) ** 2) + 1.1 * Math.exp(-d / 60)
    }
    if (light > 0.35) v += (light - 0.35) * (mortar ? 0.55 : 0.8 + 0.3 * r) + (B[(y & 3) * 4 + (x & 3)] / 16 - 0.5) * Math.min(1, light)
    art.dot(x, y, rgb(TONES[Math.max(0, Math.min(8, Math.round(v)))]))
  }
}

function pane(art, x0, y0, w, h) {
  art.bar(x0, y0, x0 + w, y0 + h, '#ffcf70')
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) if (((x + 0.5 - w / 2) / (w * 0.36)) ** 2 + ((y + 0.5) / (h * 0.52)) ** 2 < 1) art.dot(x0 + x, y0 + y, rgb('#ffdf97'))
  art.bar(x0, y0 + h - 10, x0 + w, y0 + h, '#c98246')
  for (let x = 6; x < w; x += 19) art.bar(x0 + x, y0 + h - 9, x0 + x + 1, y0 + h, '#a5633a')
}

function frame(art, x0, y0, w, h) {
  const x1 = x0 + w, y1 = y0 + h, [hi, mid, low, dark] = ['#fff0c9', '#d9b98a', '#8d6a5c', '#5a3b46']
  for (let x = x0 - 5; x < x1 + 5; x++) art.bar(x, y0 - 13, x + 1, y0 - 4, TONES[(x - x0 + 600) % 6 === 0 ? 3 : 6])
  art.bar(x0 - 4, y0 - 4, x1 + 4, y1 + 1, mid); art.bar(x0 - 4, y0 - 4, x1 + 4, y0 - 3, hi); art.bar(x0 - 4, y0 - 4, x0 - 3, y1 + 1, hi)
  art.bar(x0 - 1, y0 - 1, x1 + 1, y0, low); art.bar(x0 - 1, y0, x0, y1, low); art.bar(x1 + 3, y0 - 3, x1 + 4, y1 + 1, low)
  art.bar(x0 - 8, y1 + 1, x1 + 8, y1 + 3, hi); art.bar(x0 - 8, y1 + 3, x1 + 8, y1 + 6, mid); art.bar(x0 - 7, y1 + 6, x1 + 7, y1 + 8, dark)
}

/** The 40 by 16 room with a cat doing one of the signals. */
function room(art, x0, y0, cat, signal, steps) {
  say(cat); c.room_open(0, 40, 16); c.room_signal(0, signal)
  for (let i = 0; i < steps; i++) c.room_step(0, 1 / 30, 21)
  const at = c.room_draw(0, 21, 1)
  for (let y = 0; y < 64; y++) for (let x = 0; x < 80; x++) { const p = at + (y * 320 + x) * 4; art.dot(x0 + x, y0 + y, mem.subarray(p, p + 4)) }
}

function sitting(art, ox, oy, cat, pose, heading, scale) {
  say(cat); c.light(-0.45, -0.62, 1); c.portrait(pose, heading, 1, scale, 1)
  const at = c.pic_px()
  for (let y = 0; y < 128; y++) for (let x = 0; x < 160; x++) { const p = at + (y * 160 + x) * 4; art.dot(ox - 80 + x, oy - 116 + y, mem.subarray(p, p + 4)) }
}

const CAT = process.argv[2] ?? '19'
const save = (name, data) => { writeFileSync(new URL(name, here), data); console.log(name, data.length) }

const tile = new Art(64, 64); wall(tile, [], true); save('wall.png', tile.png())
const still = new Art(80, 64); pane(still, 0, 0, 80, 64); room(still, 0, 0, CAT, 4, 150); save('still.png', still.png())

const icon = new Art(45, 45, '#1b2149'); icon.bar(3, 3, 42, 42, '#d9b98a'); icon.bar(5, 5, 40, 40, '#ffcf70')
{ const face = new Art(80, 64); room(face, 0, 0, CAT, 4, 150)
  for (let y = 0; y < 35; y++) for (let x = 0; x < 35; x++) { const p = (Math.floor(y * 1.35 + 8) * 80 + Math.floor(x * 1.35 + 16)) * 4; if (face.px[p + 3]) icon.dot(5 + x, 5 + y, face.px.subarray(p, p + 4)) } }
save('apple-touch-icon.png', icon.png(4)); save('favicon.png', icon.png(1))

// The link preview is 1200 by 630 at five screen pixels each.
const og = new Art(240, 126), at = { x: 148, y: 26, w: 80, h: 64 }
wall(og, [at]); frame(og, at.x, at.y, at.w, at.h); pane(og, at.x, at.y, 80, 64); room(og, at.x, at.y, CAT, 4, 150)
save('../og-art.png', og.png(5))   // web/og.html puts the words on it

// Frames of the five movements for the README, when a folder is given:
//   node web/art.mjs 19 /tmp/frames && ffmpeg -framerate 15 -i /tmp/frames/%03d.png ... docs/signals.gif
if (process.argv[3]) {
  const cats = ['47', '19', '1', '14', '35'], frames = 75
  const strips = cats.map((cat, signal) => {
    say(cat); c.room_open(0, 40, 16); c.room_signal(0, signal)
    if (signal === 0) c.room_act(0, 3)
    for (let i = 0; i < 200; i++) c.room_step(0, 1 / 30, 21)
    return Array.from({ length: frames }, () => {
      const art = new Art(80, 64, '#16141c')
      for (let i = 0; i < 2; i++) c.room_step(0, 1 / 30, 21)
      const at = c.room_draw(0, 21, 1)
      for (let y = 0; y < 64; y++) for (let x = 0; x < 80; x++) { const p = at + (y * 320 + x) * 4; art.dot(x, y, mem.subarray(p, p + 4)) }
      return art
    })
  })
  for (let f = 0; f < frames; f++) {
    const sheet = new Art(5 * 84 + 4, 72, '#2b2750')
    strips.forEach((s, i) => { for (let y = 0; y < 64; y++) for (let x = 0; x < 80; x++) sheet.dot(4 + i * 84 + x, 4 + y, s[f].px.subarray((y * 80 + x) * 4, (y * 80 + x) * 4 + 4)) })
    writeFileSync(`${process.argv[3]}/${String(f).padStart(3, '0')}.png`, sheet.png(3))
  }
}

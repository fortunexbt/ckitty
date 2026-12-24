// Loads ckitty.wasm, which is the C in src/ and nothing else: no runtime, no
// imports. Text goes through one shared buffer.

const answer = await fetch('ckitty.wasm')
const { instance } = await WebAssembly.instantiate(await answer.arrayBuffer(), {
  env: {}, wasi_snapshot_preview1: { proc_exit() { throw new Error('ckitty stopped') } },
})
/** @type {any} */
export const c = instance.exports
c._initialize?.()
const memory = /** @type {WebAssembly.Memory} */ (c.memory)
export const bytes = new Uint8Array(memory.buffer)
export const floats = new Float32Array(memory.buffer)
export const ints = new Int32Array(memory.buffer)

const at = c.text_at()
const enc = new TextEncoder(), dec = new TextDecoder()
export const say = (/** @type {string} */ s) => { const b = enc.encode(s.slice(0, 200)); bytes.set(b, at); bytes[at + b.length] = 0 }
export const cstr = (/** @type {number} */ p) => { let e = p; while (bytes[e]) e++; return dec.decode(bytes.subarray(p, e)) }
export const heard = () => cstr(at)

export const SIGNALS = ['quiet', 'working', 'stuck', 'failing', 'waiting']
export const ACTS = { sleep: 0, loaf: 1, watch: 2, groom: 3, eat: 4, roam: 5, play: 6, zoom: 7, knead: 8, company: 9, knock: 10, gift: 11, stretch: 12 }
export const POSE = { stand: 0, sit: 1, loaf: 2, curl: 3, flop: 4, crouch: 5, stretch: 6, arch: 7, leap: 8, tuck: 9 }
export const PIC_W = 160, PIC_H = 128, ROOM_STRIDE = 320

export const ok = (/** @type {string} */ cat) => { say(cat.trim()); return cat.trim().length > 0 && c.cat_ok() === 1 }
export const about = (/** @type {string} */ cat) => {
  say(cat); c.cat_about()
  const [code, name, coat, ems, sex] = heard().split('\n')
  return { code, name, coat, ems, sex }
}

const pic = new ImageData(new Uint8ClampedArray(memory.buffer, c.pic_px(), PIC_W * PIC_H * 4), PIC_W, PIC_H)
/** Draws the last picture onto a context, with (ox, oy) as its top left. */
export const putPic = (/** @type {CanvasRenderingContext2D} */ ctx, ox = 0, oy = 0) => {
  const b = ints.subarray(c.pic_bounds() >> 2)
  scratchCtx.putImageData(pic, 0, 0)
  if (b[2] > b[0]) ctx.drawImage(scratch, b[0], b[1], b[2] - b[0], b[3] - b[1], ox + b[0], oy + b[1], b[2] - b[0], b[3] - b[1])
}
const scratch = document.createElement('canvas')
scratch.width = PIC_W; scratch.height = PIC_H
const scratchCtx = /** @type {CanvasRenderingContext2D} */ (scratch.getContext('2d', { willReadFrequently: true }))

const sheet = document.createElement('canvas')
const sheetCtx = /** @type {CanvasRenderingContext2D} */ (sheet.getContext('2d', { willReadFrequently: true }))
sheet.width = ROOM_STRIDE; sheet.height = 240
/** Copies a room's pixels over whatever is on the context already. */
export const putRoom = (/** @type {CanvasRenderingContext2D} */ ctx, /** @type {number} */ px, /** @type {number} */ w, /** @type {number} */ h) => {
  sheetCtx.putImageData(new ImageData(new Uint8ClampedArray(memory.buffer, px, ROOM_STRIDE * 240 * 4), ROOM_STRIDE, 240), 0, 0, 0, 0, w, h)
  ctx.drawImage(sheet, 0, 0, w, h, 0, 0, w, h)
}

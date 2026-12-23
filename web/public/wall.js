// Paints the brick wall behind each section at one canvas pixel per --px, lit
// by whichever window in that section is on. Nothing here is a picture file.

const TONES = ['#0f1230', '#151a3d', '#1b2149', '#2b2750', '#4b3154', '#7c4350', '#ab5c48', '#d98a50', '#f3b868']
const BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5]
const pack = (/** @type {string} */ hex) => 0xff000000 | (parseInt(hex.slice(5, 7), 16) << 16) | (parseInt(hex.slice(3, 5), 16) << 8) | parseInt(hex.slice(1, 3), 16)
const tones = TONES.map(pack)
const PAINT = { on: ['#fff0c9', '#d9b98a', '#8d6a5c', '#5a3b46'].map(pack), off: ['#8b8fc4', '#666aa3', '#454a80', '#2a2e5c'].map(pack) }

const hash = (/** @type {number} */ x, /** @type {number} */ y) => {
  let h = Math.imul(x, 374761393) + Math.imul(y, 668265263)
  h = Math.imul(h ^ (h >>> 13), 1274126177)
  return ((h ^ (h >>> 16)) >>> 0) / 4294967296
}

/** @param {HTMLCanvasElement} canvas @param {number} px @param {number} top page offset in canvas pixels, so courses line up between sections
 *  @param {{x:number,y:number,w:number,h:number}[]} panes @param {boolean} lit */
export function paintWall(canvas, px, top, panes, lit) {
  const box = /** @type {HTMLElement} */ (canvas.parentElement).getBoundingClientRect()
  const W = Math.ceil(box.width / px), H = Math.ceil(box.height / px)
  if (canvas.width !== W || canvas.height !== H) { canvas.width = W; canvas.height = H }
  canvas.style.width = `${W * px}px`
  canvas.style.height = `${H * px}px`
  const ctx = /** @type {CanvasRenderingContext2D} */ (canvas.getContext('2d'))
  const img = ctx.createImageData(W, H)
  const out = new Uint32Array(img.data.buffer)
  for (let y = 0; y < H; y++) {
    const wy = y + top, course = Math.floor(wy / 8), inY = wy - course * 8
    for (let x = 0; x < W; x++) {
      const shift = course % 2 ? 8 : 0
      const brick = Math.floor((x + shift) / 16), inX = x + shift - brick * 16
      const r = hash(brick, course)
      const mortar = inY === 7 || inX === 15
      // Moonlight comes from the upper left and catches some top edges.
      let v = mortar ? 0.8 : r > 0.86 ? 2.5 : r < 0.2 ? 1.5 : 2
      if (!mortar && inY === 0 && r > 0.45) v += 0.5
      if (lit) {
        let light = 0
        for (const p of panes) {
          const dx = Math.max(p.x - x, 0, x - p.x - p.w), dy = Math.max(p.y - y, 0, y - p.y - p.h)
          const d = Math.sqrt(dx * dx + dy * dy * 1.25)
          light += 5.4 / (1 + (d / 13) * (d / 13)) + 1.1 * Math.exp(-d / 60)
        }
        if (light > 0.35) v += (light - 0.35) * (mortar ? 0.55 : 0.8 + 0.3 * r) + (BAYER[(y & 3) * 4 + (x & 3)] / 16 - 0.5) * Math.min(1, light)
      }
      out[y * W + x] = tones[Math.max(0, Math.min(tones.length - 1, Math.round(v)))]
    }
  }
  const [hi, mid, low, dark] = lit ? PAINT.on : PAINT.off
  const bar = (/** @type {number} */ x0, /** @type {number} */ y0, /** @type {number} */ x1, /** @type {number} */ y1, /** @type {number} */ c) => {
    for (let y = Math.max(0, y0); y < Math.min(H, y1); y++) for (let x = Math.max(0, x0); x < Math.min(W, x1); x++) out[y * W + x] = c
  }
  for (const p of panes) {
    const x0 = p.x, y0 = p.y, x1 = p.x + p.w, y1 = p.y + p.h
    // Brick lintel on end, painted frame, stone sill and its shadow.
    for (let x = x0 - 5; x < x1 + 5; x++) {
      const c = tones[lit ? ((x - x0 + 600) % 6 === 0 ? 3 : 6) : ((x - x0 + 600) % 6 === 0 ? 0 : 3)]
      bar(x, y0 - 13, x + 1, y0 - 4, c)
    }
    bar(x0 - 4, y0 - 4, x1 + 4, y1 + 1, mid)
    bar(x0 - 4, y0 - 4, x1 + 4, y0 - 3, hi)
    bar(x0 - 4, y0 - 4, x0 - 3, y1 + 1, hi)
    bar(x0 - 1, y0 - 1, x1 + 1, y0, low)
    bar(x0 - 1, y0, x0, y1, low)
    bar(x1 + 3, y0 - 3, x1 + 4, y1 + 1, low)
    bar(x0 - 8, y1 + 1, x1 + 8, y1 + 3, hi)
    bar(x0 - 8, y1 + 3, x1 + 8, y1 + 6, mid)
    bar(x0 - 7, y1 + 6, x1 + 7, y1 + 8, dark)
  }
  ctx.putImageData(img, 0, 0)
}

export const SILL = 1   // canvas pixels below the pane where a cat can stand

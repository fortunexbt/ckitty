import { ACTS, PIC_H, PIC_W, POSE, SIGNALS, about, c, cstr, floats, bytes, heard, ints, ok, putPic, putRoom, say } from './engine.js'
import { paintWall } from './wall.js'

/** @returns {any} */
const $ = (/** @type {string} */ id) => document.getElementById(id)
const calm = matchMedia('(prefers-reduced-motion: reduce)')
const css = (/** @type {string} */ name) => getComputedStyle(document.documentElement).getPropertyValue(name).trim()
const ink = css('--ink')
const hour = () => { const d = new Date(); return d.getHours() + d.getMinutes() / 60 }
const pen = (/** @type {HTMLCanvasElement} */ canvas) => /** @type {CanvasRenderingContext2D} */ (canvas.getContext('2d'))

/* ---------- whose page this is ---------- */

const query = new URLSearchParams(location.search)
let cat = '19'
for (const wish of [query.get('cat'), query.get('seed')]) if (wish && ok(wish)) { cat = wish.trim().toLowerCase(); break }

/* ---------- the wall ---------- */

const sections = /** @type {HTMLElement[]} */ ([...document.querySelectorAll('section')])
const hero = sections[0]
const pixel = (/** @type {Element} */ el = document.documentElement) => Number.parseFloat(getComputedStyle(el).getPropertyValue('--px')) || 5
let px = pixel()
let current = hero

for (const s of sections) {
  const wall = document.createElement('canvas')
  wall.className = 'wall'
  wall.setAttribute('aria-hidden', 'true')
  s.prepend(wall)
}

function paint(/** @type {HTMLElement} */ s) {
  const box = s.getBoundingClientRect(), p = pixel(s)
  const panes = [...s.querySelectorAll('.pane')].map(el => {
    const r = el.getBoundingClientRect()
    return { x: Math.round((r.left - box.left) / p), y: Math.round((r.top - box.top) / p), w: Math.round(r.width / p), h: Math.round(r.height / p) }
  })
  paintWall(/** @type {HTMLCanvasElement} */ (s.querySelector('canvas.wall')), p, Math.round((box.top + scrollY) / p), panes, s === current && !dark)
}

/* ---------- headings are signs, one letter at a time ---------- */

for (const h of document.querySelectorAll('h1, section > h2')) {
  const text = h.textContent ?? ''
  h.setAttribute('aria-label', text)
  h.setAttribute('role', 'heading')
  h.setAttribute('aria-level', h.tagName[1])
  h.replaceChildren(...text.split(' ').flatMap((word, i) => {
    const w = document.createElement('span')
    w.style.whiteSpace = 'nowrap'
    w.setAttribute('aria-hidden', 'true')
    w.append(...[...word].map(ch => { const s = document.createElement('span'); s.className = 'ch'; s.textContent = ch; return s }))
    return i ? [' ', w] : [w]
  }))
}

/** Sign letters are brighter the closer they hang to the lit window. */
function lightLetters(/** @type {HTMLElement} */ s) {
  const lit = s === current && !dark
  const panes = [...s.querySelectorAll('.pane')].map(el => el.getBoundingClientRect())
  const steps = ['#ffeabb', '#ffe2a0', '#e9d3ae', '#cfc6c6', '#b6bbe0']
  const where = [...s.querySelectorAll('.ch')].map(el => [el, el.getBoundingClientRect()])
  for (const [el, r] of /** @type {[HTMLElement, DOMRect][]} */ (where)) {
    let d = 1e9
    for (const p of panes) d = Math.min(d, Math.hypot(Math.max(p.left - r.right, 0, r.left - p.right), Math.max(p.top - r.bottom, 0, r.top - p.bottom)))
    el.style.color = steps[lit ? Math.min(3, Math.floor(d / 210)) : 4]
  }
}

/* ---------- the first window ---------- */

const home = $('home').querySelector('canvas'), homePen = pen(home)
const meaning = [
  'Nothing needs you. The cat sleeps, or washes, or stares at the wall.',
  'A command is running. The cat runs from side to side.',
  'A command has gone on far longer than yours usually do. The cat chases its tail, right behind the glass.',
  'Two or more commands in a row have failed. The cat jumps on the spot.',
  "A long command has finished and you haven't come back, or an agent is asking you something. The cat comes up to the glass and pats it.",
]
let signal = 4, dark = false, chosen = false, changedAt = 0

/** The room behind the glass: lamplight in three steps, boards below. */
function interior(/** @type {CanvasRenderingContext2D} */ ctx, /** @type {number} */ w, /** @type {number} */ h, off = false) {
  if (off) { ctx.fillStyle = '#231b3d'; ctx.fillRect(0, 0, w, h); ctx.fillStyle = '#1a1530'; ctx.fillRect(0, h - 10, w, 10); return }
  ctx.fillStyle = '#ffcf70'; ctx.fillRect(0, 0, w, h)
  ctx.fillStyle = '#ffdf97'
  ctx.beginPath(); ctx.ellipse(w * 0.5, 0, w * 0.36, h * 0.52, 0, 0, 7); ctx.fill()
  ctx.fillStyle = '#c98246'; ctx.fillRect(0, h - 10, w, 10)
  ctx.fillStyle = '#a5633a'
  for (let x = 6; x < w; x += 19) ctx.fillRect(x, h - 9, 1, 9)
}

function drawHome() {
  const w = home.width, h = home.height
  interior(homePen, w, h, dark)
  if (dark) return
  putRoom(homePen, c.room_draw(0, hour(), out ? 0 : 1), w, h)
}

function show(/** @type {number} */ s) {
  signal = s
  changedAt = performance.now()
  c.room_signal(0, s)
  if (calm.matches) c.room_settle(0)
  for (const b of hero.querySelectorAll('[data-signal]')) b.setAttribute('aria-pressed', String(Number(/** @type {HTMLElement} */ (b).dataset.signal) === s))
  $('meaning').textContent = meaning[s]
}

hero.querySelector('.signals')?.addEventListener('click', e => {
  const b = /** @type {HTMLElement} */ (e.target).closest('button')
  if (b) { chosen = true; comeHome(); show(Number(b.dataset.signal)) }
})

/* ---------- the test ---------- */

const TRIALS = 10
/** @type {{order:number[], at:number, right:number, wrong:string[], timer:number, showing:boolean}} */
const test = { order: [], at: 0, right: 0, wrong: [], timer: 0, showing: false }

/** How far the window is from the star, in degrees, for somebody sitting at a
 *  usual distance: 60 cm from a monitor, 32 cm from a phone. */
function degreesAway() {
  const a = $('star').getBoundingClientRect(), b = $('home').getBoundingClientRect()
  const d = Math.hypot(a.left + a.width / 2 - b.left - b.width / 2, a.top + a.height / 2 - b.top - b.height / 2)
  const phone = matchMedia('(pointer: coarse)').matches && innerWidth < 600
  return Math.atan(phone ? d * 0.16 / 320 : d * 0.25 / 600) * 180 / Math.PI
}

/** What the simulated eye scored at this angle, read off the table. */
function modelAt(/** @type {number} */ degrees) {
  const at = [10, 20, 30, 45, 60], v = numbers.cat
  if (degrees <= at[0]) return v[0]
  let i = 0
  while (i < 3 && degrees > at[i + 1]) i++
  const t = Math.min(1, (degrees - at[i]) / (at[i + 1] - at[i]))
  return v[i] + (v[i + 1] - v[i]) * t
}

function lights(/** @type {boolean} */ on) { dark = !on; paint(hero); lightLetters(hero); drawHome() }

function startTest() {
  comeHome()
  hero.classList.add('testing')
  Object.assign(test, { order: [0, 1, 2, 3, 4, 0, 1, 2, 3, 4].map(v => [Math.random(), v]).sort((a, b) => a[0] - b[0]).map(v => v[1]), at: 0, right: 0, wrong: [], showing: false })
  $('test-title').textContent = 'Keep your eyes on the star.'
  $('ask').textContent = "The window will light up for two seconds. Don't look at it, then say what the cat was doing."
  $('answers').hidden = true
  $('go').hidden = false
  $('go').textContent = 'Light the window'
  $('stop').textContent = 'Stop'
  layout()
  lights(false)
  scrollTo({ top: 0 })
  $('go').focus({ preventScroll: true })
}

function stopTest() {
  clearTimeout(test.timer)
  test.showing = false
  hero.classList.remove('testing')
  $('star').classList.remove('on')
  layout()
  lights(true)
  show(4)
  $('try').focus({ preventScroll: true })
}

function glimpse() {
  if (test.showing) return
  if (test.at >= TRIALS) { startTest(); return }
  test.showing = true
  $('go').hidden = true
  $('answers').hidden = true
  $('star').classList.add('on')
  $('ask').textContent = 'Eyes on the star.'
  // Get the cat well into its movement before the light comes on.
  c.room_signal(0, test.order[test.at])
  c.room_act(0, [ACTS.sleep, ACTS.loaf, ACTS.groom, ACTS.watch][Math.floor(Math.random() * 4)])
  for (let i = 0; i < 240 + Math.random() * 90; i++) c.room_step(0, 1 / 30, hour())
  test.timer = setTimeout(() => {
    lights(true)
    test.timer = setTimeout(() => {
      lights(false)
      test.showing = false
      $('star').classList.remove('on')
      $('ask').textContent = 'What was the cat doing?'
      $('answers').hidden = false
    }, 2000)
  }, 700 + Math.random() * 900)
}

function answer(/** @type {number} */ a) {
  const was = test.order[test.at]
  const right = a === was
  if (right) test.right++
  else test.wrong.push(`${SIGNALS[was]} for ${SIGNALS[a]}`)
  test.at++
  $('answers').hidden = true
  $('go').hidden = false
  if (test.at < TRIALS) {
    $('ask').textContent = `${right ? 'Right' : `No, it was ${SIGNALS[was]}`}. ${test.right} out of ${test.at} so far.`
    $('go').textContent = 'Again'
  } else {
    const deg = degreesAway(), model = Math.round(modelAt(deg) * TRIALS)
    $('test-title').textContent = `You read ${test.right} out of ${TRIALS}.`
    $('ask').textContent = `The window is about ${Math.round(deg)} degrees off to the side from a usual distance, where the simulated eye gets ${model} out of ${TRIALS}.${test.wrong.length ? ` You took ${test.wrong.join(', ')}.` : ''}`
    $('go').textContent = 'Go again'
    $('stop').textContent = 'Done'
  }
  $('go').focus({ preventScroll: true })
}

$('try').addEventListener('click', startTest)
$('go').addEventListener('click', glimpse)
$('stop').addEventListener('click', stopTest)
$('answers').addEventListener('click', (/** @type {Event} */ e) => {
  const b = /** @type {HTMLElement} */ (e.target).closest('button')
  if (b) answer(Number(b.dataset.answer))
})
addEventListener('keydown', e => {
  if (!hero.classList.contains('testing')) return
  if (e.key === 'Escape') stopTest()
  const n = Number(e.key)
  if (!$('answers').hidden && n >= 1 && n <= 5) answer(n - 1)
})

/* ---------- the edge of your eye ---------- */

/** @type {{cat:number[], [k:string]:number[]}} */
let numbers = { cat: [0, 0, 0, 0, 0] }
const edge = $('edge-view').querySelector('canvas'), edgePen = pen(edge)
const small = document.createElement('canvas'), smallPen = pen(small)
let pools = /** @type {number[][]} */ ([])

function setDegrees() {
  const d = Number($('degrees').value)
  $('degrees-out').textContent = `${d} degrees${d < 12 ? ', about where the next window sits' : d > 45 ? ', nearly out of sight' : d > 24 ? ', the far side of a wide screen' : ', the edge of a laptop screen'}`
  c.eye_open(1, 0.09, d)
  pools = Array.from({ length: c.eye_pools() }, () => [0, 0, 0, 0, 0, 0, 0, 0])
}

let edgeSignal = 1, edgeSince = 0
function drawEdge(/** @type {number} */ now) {
  if (!calm.matches && now - edgeSince > 4200) { edgeSince = now; edgeSignal = 1 + edgeSignal % 4; c.room_signal(1, edgeSignal) }
  const W = 80, H = 64, step = c.eye_step()
  const p = c.room_draw(1, hour(), 1)
  const at = c.eye_frame(1, 255, 207, 112) >> 2
  // What acuity keeps: the picture shrunk to its smallest visible detail.
  const w = Math.ceil(W / step), h = Math.ceil(H / step)
  const full = drawEdge.full ??= Object.assign(document.createElement('canvas'), { width: W, height: H })
  const fullPen = pen(full)
  interior(fullPen, W, H)
  putRoom(fullPen, p, W, H)
  if (small.width !== w || small.height !== h) { small.width = w; small.height = h }
  smallPen.imageSmoothingEnabled = true
  smallPen.imageSmoothingQuality = 'high'
  smallPen.drawImage(full, 0, 0, W, H, 0, 0, W / step, H / step)
  const S = edge.width / W
  edgePen.imageSmoothingEnabled = false
  edgePen.drawImage(small, 0, 0, W / step, H / step, 0, 0, W * S, H * S)
  // What pooling keeps: one cross per patch.
  for (let i = 0; i < pools.length; i++) {
    const v = pools[i]
    for (let k = 0; k < 8; k++) { const n = floats[at + i * 8 + k]; v[k] = k < 3 ? n : v[k] + (n - v[k]) * 0.12 }
    const x = Math.round(v[0]) * S, y = Math.round(v[1]) * S
    const wide = Math.round(Math.min(15, 1 + v[6] * 320)), tall = Math.round(Math.min(13, 1 + v[7] * 320))
    for (const [color, fat] of /** @type {[string, number][]} */ ([[ink, 1], ['#fff0c9', 0]])) {
      edgePen.fillStyle = color
      edgePen.fillRect(x - (wide + fat) * S, y - (1 + fat) * S, (wide + fat) * S * 2, (1 + fat) * S * 2)
      edgePen.fillRect(x - (1 + fat) * S, y - (tall + fat) * S, (1 + fat) * S * 2, (tall + fat) * S * 2)
    }
  }
}
/** @type {HTMLCanvasElement | undefined} */
drawEdge.full = undefined

$('degrees').addEventListener('input', () => { setDegrees(); if (calm.matches) drawEdge(performance.now()) })

/* ---------- what stuck means ---------- */

const span = (/** @type {number} */ s) => {
  s = Math.round(s)
  if (s < 60) return `${s} second${s === 1 ? '' : 's'}`
  if (s >= 5400) { const h = Math.floor(s / 3600), m = Math.round((s % 3600) / 60); return `${h} hour${h > 1 ? 's' : ''}${m ? ` ${m} minutes` : ''}` }
  const m = Math.floor(s / 60), r = s % 60
  return `${m} minute${m > 1 ? 's' : ''}${r && m < 10 ? ` ${r} seconds` : ''}`
}

function drawStuck() {
  const usual = 10 * (3600 / 10) ** (Number($('usual').value) / 100)
  const nice = usual < 60 ? Math.round(usual / 5) * 5 : usual < 600 ? Math.round(usual / 10) * 10 : Math.round(usual / 60) * 60
  let seed = 7
  const rnd = () => { seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0; return seed / 4294967296 }
  const normal = () => Math.sqrt(-2 * Math.log(rnd() + 1e-9)) * Math.cos(6.2831853 * rnd())
  const took = Array.from({ length: 400 }, () => rnd() < 0.857 ? Math.exp(normal()) : nice * Math.exp(0.5 * normal()))
  c.took_clear()
  for (const t of took) c.took(t)
  const after = c.stuck_after()
  $('usual-out').textContent = span(nice)
  $('stuck-out').textContent = `With that history, a command that is still running after ${span(after)} counts as stuck.`
  const canvas = $('hist'), ctx = pen(canvas), W = canvas.width, H = canvas.height, base = H - 6
  const top = Math.log2(4 * 3600)
  const x = (/** @type {number} */ t) => Math.min(W - 2, Math.max(0, Math.log2(Math.max(1, t)) / top * (W - 2)))
  ctx.clearRect(0, 0, W, H)
  const bins = new Array(28).fill(0)
  for (const t of took) bins[Math.min(27, Math.floor(Math.log2(Math.max(1, t)) / top * 28))]++
  const most = Math.sqrt(Math.max(...bins))
  ctx.fillStyle = ink
  bins.forEach((n, i) => { const h = Math.ceil(Math.sqrt(n) / most * (base - 6)); ctx.fillRect(Math.round(i * (W - 2) / 28), base - h, Math.floor((W - 2) / 28) - 1, h) })
  ctx.fillStyle = '#c9843f'
  ctx.fillRect(0, base, W, 1)
  for (const t of [1, 10, 60, 600, 3600]) ctx.fillRect(Math.round(x(t)), base, 1, 4)
  ctx.fillStyle = '#a13d2b'
  ctx.fillRect(Math.round(x(after)), 0, 2, base)
}
$('usual').addEventListener('input', drawStuck)

/* ---------- a day ---------- */

const LANES = [
  { name: 'asleep', color: '#3a2c5e', acts: [ACTS.sleep] },
  { name: 'resting', color: '#8b5a7d', acts: [ACTS.loaf, ACTS.watch] },
  { name: 'washing and eating', color: '#b0702a', acts: [ACTS.groom, ACTS.eat, ACTS.stretch] },
  { name: 'up to something', color: '#a13d2b', acts: [ACTS.roam, ACTS.play, ACTS.zoom, ACTS.knock] },
  { name: 'with you', color: '#23555c', acts: [ACTS.knead, ACTS.company, ACTS.gift] },
]
const DOING = ['asleep', 'loafing', 'looking out', 'washing', 'eating', 'prowling', 'hunting a moth', 'tearing about', 'kneading beside you', 'sitting with you', 'pushing something off a shelf', 'bringing you something', 'stretching']
let dayNumber = 3, minute = -1
/** @type {Uint8Array} */
let acts = new Uint8Array(1440)

$('legend').append(...LANES.map(l => { const li = document.createElement('li'), i = document.createElement('i'); i.style.background = l.color; li.append(i, l.name); return li }))

function runDay() {
  const on = (/** @type {string} */ k) => document.querySelector(`[data-event="${k}"]`)?.getAttribute('aria-pressed') === 'true'
  let n = 0
  if (on('fail')) for (let i = 0; i < 5; i++) c.day_event(n++, 660 + i * 4, 0, 1, 40)
  if (on('build')) c.day_event(n++, 915, 0, 0, 1500)
  if (on('commit')) c.day_event(n++, 1020, 1, 0, 0)
  say(cat)
  c.day_run(dayNumber, n)
  acts = bytes.slice(c.day_acts(), c.day_acts() + 1440)
  drawDay()
}

function drawDay() {
  const canvas = $('day-canvas'), ctx = pen(canvas), W = canvas.width, H = canvas.height
  ctx.clearRect(0, 0, W, H)
  const per = 1440 / W, lane = Math.floor((H - 6) / LANES.length)
  LANES.forEach((l, k) => {
    ctx.fillStyle = '#eab75c'
    ctx.fillRect(0, k * lane + lane - 1, W, 1)
    ctx.fillStyle = l.color
    for (let x = 0; x < W; x++) {
      let n = 0
      for (let m = Math.floor(x * per); m < (x + 1) * per; m++) if (l.acts.includes(acts[m])) n++
      const h = Math.ceil(n / per * (lane - 2))
      if (h) ctx.fillRect(x, k * lane + lane - 1 - h, 1, h)
    }
  })
  ctx.fillStyle = '#c9843f'
  for (let h = 0; h <= 24; h += 3) ctx.fillRect(Math.min(W - 1, Math.round(h * 60 / per)), H - 6, 1, h % 6 ? 2 : 4)
  if (minute >= 0) {
    ctx.fillStyle = ink
    ctx.fillRect(Math.floor(minute / per), 0, 1, H - 6)
    const hh = String(Math.floor(minute / 60)).padStart(2, '0'), mm = String(minute % 60).padStart(2, '0')
    $('day-out').textContent = `${hh}:${mm}, ${about(cat).name} is ${DOING[acts[minute]]}.`
  }
}

const dayCanvas = $('day-canvas')
const pointDay = (/** @type {PointerEvent} */ e) => {
  const r = dayCanvas.getBoundingClientRect()
  minute = Math.max(0, Math.min(1439, Math.floor((e.clientX - r.left) / r.width * 1440)))
  drawDay()
}
dayCanvas.addEventListener('pointerdown', pointDay)
dayCanvas.addEventListener('pointermove', pointDay)
for (const b of document.querySelectorAll('[data-event]')) b.addEventListener('click', () => { b.setAttribute('aria-pressed', String(b.getAttribute('aria-pressed') !== 'true')); runDay() })
$('another-day').addEventListener('click', () => { dayNumber++; runDay() })

/* ---------- genes ---------- */

const LOCI = [
  ['O', 'orange, on the X'], ['B', 'black, chocolate or cinnamon'], ['D', 'two d thin the colour'], ['A', 'two a hide the tabby, except on orange'],
  ['T', 'two mc swirl the stripes'], ['Ti', 'one Ti hides the pattern'], ['Sp', 'breaks stripes into spots'], ['I', 'one I bleaches the undercoat'],
  ['W', 'one ws adds white, two add a lot, W paints it all'], ['C', 'cs only colours cool skin'], ['L', 'two l grow a long coat'],
]
let turn = 0.62, turning = false

function drawPortrait(t = 0) {
  const canvas = $('portrait'), ctx = pen(canvas)
  interior(ctx, canvas.width, canvas.height)
  say(cat)
  c.light(-0.45, -0.62, 1)
  c.portrait(POSE.stand, turn, 1, 1.45, t)
  putPic(ctx, canvas.width / 2 - PIC_W / 2, canvas.height - 8 - (PIC_H - 12))
}

function buildGenes() {
  const tom = about(cat).sex !== 'queen'
  const sex = document.createElement('li')
  sex.innerHTML = '<button type="button" data-locus="-1" data-copy="0"></button><span></span><span class="note"></span>'
  const flip = /** @type {HTMLButtonElement} */ (sex.firstElementChild)
  flip.textContent = tom ? 'XY' : 'XX'
  flip.setAttribute('aria-label', tom ? 'tom, press for a queen' : 'queen, press for a tom')
  const sexNote = /** @type {HTMLElement} */ (sex.lastElementChild)
  sexNote.textContent = tom ? 'a tom' : 'a queen'
  const rows = LOCI.map(([name, note], l) => {
    const li = document.createElement('li')
    for (let copy = 0; copy < 2; copy++) {
      const b = document.createElement('button')
      b.type = 'button'
      b.dataset.locus = String(l)
      b.dataset.copy = String(copy)
      say(cat)
      const a = cstr(c.allele(l, c.gene(l, copy)))
      const none = l === 0 && copy === 1 && tom
      b.textContent = none ? 'Y' : a
      b.disabled = none
      b.setAttribute('aria-label', none ? 'no second copy, toms have one X' : `${name}, copy ${copy + 1}, ${a}`)
      li.append(b)
    }
    const s = document.createElement('span')
    s.className = 'note'
    s.textContent = note
    li.append(s)
    return li
  })
  const focus = /** @type {HTMLElement | null} */ (document.activeElement)
  const key = focus?.dataset?.locus !== undefined ? `[data-locus="${focus.dataset.locus}"][data-copy="${focus.dataset.copy}"]` : ''
  $('genes').replaceChildren(sex, ...rows)
  if (key) $('genes').querySelector(key)?.focus({ preventScroll: true })
}

$('genes').addEventListener('click', (/** @type {Event} */ e) => {
  const b = /** @type {HTMLElement} */ (e.target).closest('button')
  if (!b) return
  const l = Number(b.dataset.locus), copy = Number(b.dataset.copy)
  say(cat)
  c.gene_set(l, copy, l < 0 ? 0 : (c.gene(l, copy) + 1) % c.alleles(l))
  adopt(heard())
})

const portrait = $('portrait')
portrait.addEventListener('pointerdown', (/** @type {PointerEvent} */ e) => {
  turning = true
  portrait.setPointerCapture(e.pointerId)
  let last = e.clientX
  const move = (/** @type {PointerEvent} */ m) => { turn -= (m.clientX - last) * 0.011; last = m.clientX; drawPortrait(performance.now() / 1000) }
  const done = () => { turning = false; portrait.removeEventListener('pointermove', move) }
  portrait.addEventListener('pointermove', move)
  portrait.addEventListener('pointerup', done, { once: true })
  portrait.addEventListener('pointercancel', done, { once: true })
})

/** Puts another cat on the page, everywhere at once. */
function adopt(/** @type {string} */ next, quietly = false) {
  cat = next
  const a = about(cat)
  $('cat-name').textContent = a.name
  $('cat-coat').textContent = `${a.coat} ${a.sex === 'xxy' ? 'tom with two X chromosomes' : a.sex}, ${a.ems} on a pedigree`
  $('cat-code').textContent = a.code
  $('adopt').textContent = `ckitty --adopt ${cat}`
  buildGenes()
  drawPortrait()
  for (const i of [0, 1]) { say(cat); c.room_open(i, 40, 16) }
  c.room_signal(0, signal)
  c.room_signal(1, edgeSignal)
  if (calm.matches) { c.room_settle(0); c.room_settle(1) } else for (let i = 0; i < 90; i++) { c.room_step(0, 1 / 30, hour()); c.room_step(1, 1 / 30, hour()) }
  say(cat)
  c.loose_coat()
  drawHome()
  runDay()
  stateFile()
  if (!quietly) {
    $('seed').value = cat
    const u = new URL(location.href)
    u.search = ''
    u.searchParams.set(/^\d+$/.test(cat) ? 'seed' : 'cat', cat)
    history.replaceState(null, '', u)
  }
}

$('find').addEventListener('submit', (/** @type {Event} */ e) => {
  e.preventDefault()
  const want = $('seed').value
  const fine = ok(want)
  $('seed').setAttribute('aria-invalid', String(!fine))
  if (fine) adopt(want.trim().toLowerCase())
  $('said').textContent = fine ? '' : 'A cat is a number from 0 to 4294967295, or a 13 character code.'
})

async function copy(/** @type {string} */ text, /** @type {HTMLElement} */ where, /** @type {string} */ done) {
  try { await navigator.clipboard.writeText(text); where.textContent = done } catch { where.textContent = text }
}
const link = (/** @type {Record<string,string>} */ q) => `${location.origin}${location.pathname}?${new URLSearchParams(q)}`
$('share').addEventListener('click', () => copy(link(/^\d+$/.test(cat) ? { seed: cat } : { cat }), $('said'), `Copied. The link opens ${about(cat).name}.`))
for (const b of document.querySelectorAll('[data-copy]:not([data-locus])')) {
  b.addEventListener('click', () => {
    const el = /** @type {HTMLElement} */ (b)
    copy(b.previousElementSibling?.textContent ?? '', el, 'Copied')
    setTimeout(() => { el.textContent = 'Copy' }, 1600)
  })
}

/* ---------- kittens ---------- */

const family = { queen: '1', tom: '19', number: 3 }
{
  const dam = query.get('dam'), sire = query.get('sire'), n = Number(query.get('litter'))
  if (dam && sire && ok(dam) && ok(sire)) { family.queen = dam.trim().toLowerCase(); family.tom = sire.trim().toLowerCase() }
  if (Number.isInteger(n) && n > 0 && n < 4294967296) family.number = n
}

function drawCat(/** @type {HTMLCanvasElement} */ canvas, /** @type {string} */ who, /** @type {number} */ pose, /** @type {number} */ age, /** @type {number} */ scale, /** @type {number} */ heading) {
  const ctx = pen(canvas)
  ctx.clearRect(0, 0, canvas.width, canvas.height)
  ctx.fillStyle = '#c98246'
  ctx.fillRect(0, canvas.height - 7, canvas.width, 1)
  say(who)
  c.light(-0.45, -0.62, 1)
  c.portrait(pose, heading, age, scale, 1)
  putPic(ctx, canvas.width / 2 - PIC_W / 2, canvas.height - 6 - (PIC_H - 12))
}

function drawFamily() {
  $('queen-in').value = family.queen
  $('tom-in').value = family.tom
  say(`${family.queen} ${family.tom}`)
  const n = c.litter(family.number)
  $('queen-in').setAttribute('aria-invalid', String(n === -1))
  $('tom-in').setAttribute('aria-invalid', String(n === -2))
  if (n < 0) {
    const which = n === -1 ? 'queen' : 'tom', who = family[which]
    const hint = /^\d+$/.test(who) ? ` The next ${which} is ${c.next_seed(Number(who), n === -1 ? 0 : 1) >>> 0}.` : ''
    $('litter-said').textContent = `${who} cannot be the ${which}: ${n === -1 ? 'she would have to be female' : 'he would have to be a fertile male'}.${hint}`
    return
  }
  const codes = heard().trim().split('\n')
  drawCat($('queen'), family.queen, POSE.sit, 1, 1.25, 0.9)
  drawCat($('tom'), family.tom, POSE.sit, 1, 1.25, 2.25)
  $('litter').replaceChildren(...codes.map((code, i) => {
    const a = about(code)
    const li = document.createElement('li'), b = document.createElement('button'), canvas = document.createElement('canvas'), s = document.createElement('span')
    b.type = 'button'
    b.className = 'kitten'
    canvas.width = 50; canvas.height = 48
    drawCat(canvas, code, [POSE.sit, POSE.stand, POSE.loaf][i % 3], 0.25, 1.3, i % 2 ? 2.4 : 0.7)
    s.textContent = `${a.coat}, ${a.sex === 'queen' ? 'girl' : 'boy'}`
    b.append(canvas, a.name, s)
    b.addEventListener('click', () => { adopt(code); $('litter-said').textContent = `${a.name} lives here now.` })
    li.append(b)
    return li
  }))
  say(`${family.queen} ${family.tom}`)
  c.odds(1000)
  $('odds').replaceChildren(...heard().trim().split('\n').map(line => {
    const li = document.createElement('li'), k = line.indexOf(' ')
    const count = document.createElement('b'), what = document.createElement('span')
    count.textContent = line.slice(0, k)
    what.textContent = line.slice(k + 1)
    li.append(count, what)
    return li
  }))
  $('litter-said').textContent = `Litter ${family.number}, ${codes.length} kittens.`
}

for (const f of /** @type {NodeListOf<HTMLFormElement>} */ (document.querySelectorAll('form[data-parent]'))) {
  const which = /** @type {'queen'|'tom'} */ (f.dataset.parent), input = /** @type {HTMLInputElement} */ (f.querySelector('input'))
  const take = () => {
    if (input.value.trim() === family[which]) return
    const fine = ok(input.value)
    input.setAttribute('aria-invalid', String(!fine))
    if (!fine) { $('litter-said').textContent = 'A cat is a number from 0 to 4294967295, or a 13 character code.'; return }
    family[which] = input.value.trim().toLowerCase()
    family.number = 1
    drawFamily()
  }
  f.addEventListener('submit', e => { e.preventDefault(); take() })
  input.addEventListener('change', take)
}
$('next-litter').addEventListener('click', () => { family.number++; drawFamily() })
$('share-litter').addEventListener('click', () => copy(`${link({ dam: family.queen, sire: family.tom, litter: String(family.number) })}#kittens`, $('litter-said'), 'Copied. The link opens this litter.'))

/* ---------- the state file ---------- */

function stateFile() {
  const a = about(cat)
  $('file').textContent = `ckitty 2
cat ${a.code}
name ${a.name}
born 1795881600
seen 1798065128
act 9
energy 612
hunger 188
boredom 240
lonely 97
itch 310
trust 48250
nerves 41
strain 380
relief 0
day 20810
ok 61
failed 4
commits 3
pets 2
streak 2
longest 214
shell 50412 0 1798065121 9 2 0
shell 50977 1798064893 1798064880 4 0 0
took 31 12 6 3 2 0 1 0 0 1 2 5 1 0 0 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0`
}

/* ---------- the cat on the wall ---------- */

const looseCanvas = $('loose'), loosePen = pen(looseCanvas), mothCanvas = $('moth'), mothPen = pen(mothCanvas), petButton = $('pet')
const scale = () => innerWidth < 861 ? 0.56 : 0.72
/** True when the cat has left the first window and is out on the wall. */
let out = false
let lead = { x: 0, y: 0, on: false }
/** @type {HTMLElement[]} */
let loseable = []
let fallen = new Set()
let entering = 0

/** Everything in the current section a cat could stand on. */
function ledges() {
  const s = current === hero ? null : current
  c.page_clear()
  loseable = []
  if (!s) return
  const h = /** @type {HTMLElement} */ (s.querySelector('h2'))
  const size = Number.parseFloat(getComputedStyle(h).fontSize)
  /** @type {{top:number, x0:number, x1:number, last:HTMLElement}[]} */
  const lines = []
  for (const ch of /** @type {NodeListOf<HTMLElement>} */ (h.querySelectorAll('.ch'))) {
    if (fallen.has(ch)) continue
    const r = ch.getBoundingClientRect(), top = r.top + scrollY, line = lines.at(-1)
    if (line && Math.abs(line.top - top) < size * 0.3) { line.x1 = r.right; line.last = ch } else lines.push({ top, x0: r.left, x1: r.right, last: ch })
  }
  const box = s.getBoundingClientRect()
  c.page_view(0, (box.top + scrollY) / px, innerWidth / px, (box.bottom + scrollY) / px)
  for (const l of lines) {
    // Feet go on the x height; taller letters stand behind the cat.
    const y = (l.top + size * 0.326) / px
    const i = c.page_ledge(l.x0 / px + 4, l.x1 / px - 2, y, 2 | 16 | 1)
    if (l === lines.at(-1)) { c.page_thing(l.x1 / px - 5, y, i, 1); loseable.push(l.last) }
  }
  for (const p of s.querySelectorAll('.pane')) {
    const r = p.getBoundingClientRect()
    c.page_ledge(r.left / px - 2, r.right / px + 2, (r.top + scrollY) / px - 4, 8 | 4)
  }
}

function goOut() {
  if (out || dark) return
  out = true
  looseCanvas.hidden = petButton.hidden = false
  say(cat)
  c.loose_open(0, 0, 0.4)
  enter()
}

/** Jumps down into the section you have scrolled to. */
function enter() {
  ledges()
  const h = /** @type {HTMLElement} */ (current.querySelector('h2')).getBoundingClientRect()
  if (calm.matches) { c.loose_place(0, (h.left + 90) / px); c.loose_settle(); return }
  const above = c.page_ledge(-60, innerWidth / px, (h.top + scrollY) / px - 62, 0)
  c.loose_place(above, Math.min(innerWidth - 60, h.left + Math.min(h.width, 700) * 0.7) / px)
  c.loose_go(0, (h.left + Math.min(h.width, 700) * [0.4, 0.75, 0.55, 0.3, 0.66, 0.2][sections.indexOf(current) % 6]) / px, 60)
  entering = performance.now() + 1600
}

function comeHome() {
  if (!out) return
  out = false
  looseCanvas.hidden = petButton.hidden = mothCanvas.hidden = true
  if (!chosen) show(4)
}

/** A letter goes over the edge, bounces once, and is put back later. */
function drop(/** @type {HTMLElement} */ ch) {
  if (!ch || fallen.has(ch)) return
  fallen.add(ch)
  const start = performance.now(), size = Number.parseFloat(getComputedStyle(ch).fontSize)
  const fall = (/** @type {number} */ now) => {
    const t = (now - start) / 1000
    const y = Math.min(size * 3.4, 900 * t * t), rest = y >= size * 3.4
    ch.style.transform = `translate(${Math.min(t, 0.6) * 70}px, ${y}px) rotate(${rest ? 96 : Math.min(96, t * 160)}deg)`
    if (!rest) requestAnimationFrame(fall)
    else setTimeout(() => { ch.style.transform = ''; fallen.delete(ch); if (out) { ledges(); c.loose_find_feet() } }, 9000)
  }
  requestAnimationFrame(fall)
}

function stepLoose(/** @type {number} */ dt, /** @type {number} */ now) {
  if (entering && now > entering) { entering = 0; ledges(); c.loose_find_feet() }
  const h = /** @type {HTMLElement} */ (current.querySelector('h2')).getBoundingClientRect()
  c.moth_lead(lead.x / px, (lead.y + scrollY) / px, lead.on ? 1 : 0)
  const w = c.loose_step(dt, hour(), (h.left + 320) / px, (h.top + scrollY) / px - 16, 1) >> 2
  const x = floats[w], y = floats[w + 1]
  if (floats[w + 6] === 1) { drop(loseable[floats[w + 7]]); ledges() }
  c.light(-0.45, -0.62, 0.55)
  c.loose_draw(scale())
  loosePen.clearRect(0, 0, PIC_W, PIC_H)
  putPic(loosePen)
  const left = Math.round(x) * px - PIC_W / 2 * px, top = Math.round(y) * px - (PIC_H - 12) * px
  looseCanvas.style.transform = `translate(${left}px, ${top}px)`
  const b = ints.subarray(c.pic_bounds() >> 2)
  petButton.style.transform = `translate(${left + (b[0] + b[2]) / 2 * px - 60}px, ${top + b[3] * px - 110}px)`
  mothCanvas.hidden = floats[w + 11] > 0
  mothCanvas.style.transform = `translate(${Math.round(floats[w + 8] - 3) * px}px, ${Math.round(floats[w + 9] - 2) * px}px)`
  mothPen.clearRect(0, 0, 7, 5)
  mothPen.fillStyle = '#fff0c9'
  if (floats[w + 10] > 0) { mothPen.fillRect(1, 0, 2, 3); mothPen.fillRect(4, 0, 2, 3); mothPen.fillRect(0, 0, 1, 1); mothPen.fillRect(6, 0, 1, 1) }
  else { mothPen.fillRect(0, 2, 3, 2); mothPen.fillRect(4, 2, 3, 2) }
  mothPen.fillStyle = '#b07a48'
  mothPen.fillRect(3, 1, 1, 4)
}

petButton.addEventListener('click', () => c.loose_pet())
addEventListener('pointermove', e => { lead = { x: e.clientX, y: e.clientY, on: e.pointerType === 'mouse' } }, { passive: true })
document.addEventListener('pointerleave', () => { lead.on = false })

/* ---------- which window is lit ---------- */

function choose() {
  const mid = innerHeight * 0.45
  let next = current
  for (const s of sections) { const r = s.getBoundingClientRect(); if (r.top <= mid && r.bottom > mid) next = s }
  if (next === current) return
  if (hero.classList.contains('testing')) stopTest()
  const was = current
  current = next
  for (const s of [was, next]) { s.classList.toggle('lit', s === current); paint(s); lightLetters(s) }
  if (current === hero) comeHome()
  else if (!out) goOut()
  else enter()
}

let width = 0
function layout() {
  px = pixel()
  width = innerWidth
  edge.width = 80 * 8; edge.height = 64 * 8
  for (const s of sections) { paint(s); lightLetters(s) }
  if (out) { ledges(); c.loose_find_feet() }
}

/* ---------- once per frame ---------- */

const seen = new Set([hero])
const watch = new IntersectionObserver(list => { for (const e of list) e.isIntersecting ? seen.add(/** @type {HTMLElement} */ (e.target)) : seen.delete(/** @type {HTMLElement} */ (e.target)) })
for (const s of sections) watch.observe(s)

/** Main thread milliseconds per frame, newest last, for the tests. */
const work = /** @type {number[]} */ ([])
let last = performance.now()
function frame(/** @type {number} */ now) {
  requestAnimationFrame(frame)
  const dt = Math.min(0.05, (now - last) / 1000)
  last = now
  if (calm.matches || document.hidden) return
  const t0 = performance.now()
  if (seen.has(hero)) {
    if (!dark && !chosen && !hero.classList.contains('testing') && now - changedAt > 5200) show((signal + 1) % 5)
    if (!dark) { c.room_step(0, dt, hour()); drawHome() }
  }
  if (seen.has($('edge')) && current === $('edge')) { c.room_step(1, dt, hour()); drawEdge(now) }
  if (current === $('coat') && !turning) drawPortrait(now / 1000)
  if (out) stepLoose(dt, now)
  work.push(performance.now() - t0)
  if (work.length > 600) work.shift()
}

/* ---------- start ---------- */

const rows = $('numbers').querySelectorAll('tbody tr')
for (const r of rows) numbers[r.dataset.row] = [...r.querySelectorAll('td')].map(td => Number.parseFloat(td.textContent) / 100)

home.width = 80; home.height = 64
c.loose_watched(1)
adopt(cat, true)
$('seed').value = cat
show(4)
changedAt = performance.now()
setDegrees()
drawEdge(performance.now())
drawStuck()
drawFamily()
layout()
document.documentElement.classList.add('ready')
addEventListener('scroll', choose, { passive: true })
addEventListener('resize', () => { if (innerWidth !== width) layout() })
document.fonts.ready.then(layout)
calm.addEventListener('change', () => { if (calm.matches) { c.room_settle(0); drawHome() } })
if (calm.matches) { drawHome(); c.room_signal(1, 3); c.room_settle(1); drawEdge(0) }
choose()
requestAnimationFrame(frame)
Object.assign(window, { ckitty: { work, get cat() { return cat }, get out() { return out }, get signal() { return signal }, test, glimpse } })

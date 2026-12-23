// Drives the page in a real browser and reports what broke. Needs Playwright.
//   node web/drive.mjs URL [chromium|webkit] [desktop|phone] [folder for screenshots]
import assert from 'node:assert/strict'
import { mkdirSync } from 'node:fs'
import * as playwright from 'playwright'
const [, , url, engine = 'chromium', size = 'desktop', dir = ''] = process.argv
if (dir) mkdirSync(dir, { recursive: true })
const browser = await playwright[engine].launch()
const context = await browser.newContext(size === 'phone'
  ? { viewport: { width: 390, height: 844 }, deviceScaleFactor: 2, isMobile: true, hasTouch: true }
  : { viewport: { width: 1440, height: 900 } })
const page = await context.newPage()
/** @type {string[]} */
const errors = []
page.on('pageerror', e => errors.push(e.message))
page.on('console', m => { if (m.type() === 'error') errors.push(m.text()) })
await page.goto(url)
const phone = size === 'phone'
const shot = async name => { if (dir) await page.screenshot({ path: `${dir}/${engine}-${size}-${name}.png` }) }
const said = id => page.locator(`#${id}`).textContent()
const report = {}

try {
  await page.waitForSelector('html.ready')
  await page.waitForTimeout(1500)
  await shot('1-first')
  // Only the cat, its moth and the last column of bricks may cross the edge of the page.
  assert.deepEqual(await page.evaluate(() => [...document.querySelectorAll('body *')].filter(e => {
    const r = e.getBoundingClientRect()
    return r.width > 0 && (r.right > innerWidth + 1 || r.left < -1) && !e.closest('#pet, #moth, .wall, .skip')
  }).map(e => `${e.tagName} ${e.id || e.className} ${Math.round(e.getBoundingClientRect().right)} of ${innerWidth}`)), [], 'past the edge')
  assert.equal(await page.evaluate(() => { scrollTo(200, 0); const x = scrollX; scrollTo(0, 0); return x }), 0, 'sideways scroll')

  // Each signal, by hand.
  for (const [i, name] of ['quiet', 'working', 'stuck', 'failing', 'waiting'].entries()) {
    await page.click(`[data-signal="${i}"]`)
    await page.waitForTimeout(1500)
    assert.equal(await page.evaluate(() => window.ckitty.signal), i)
    await shot(`2-${name}`)
  }

  // The test, answered perfectly and then twice wrongly.
  await page.click('#try')
  await page.waitForTimeout(300)
  await shot('3-test')
  for (let t = 0; t < 10; t++) {
    await page.click('#go')
    await page.waitForSelector('#answers:not([hidden])', { timeout: 8000 })
    if (t === 0) await shot('3-test-asks')
    const was = await page.evaluate(() => window.ckitty.test.order[window.ckitty.test.at])
    await page.click(`[data-answer="${t < 8 ? was : (was + 1) % 5}"]`)
  }
  assert.match(await said('test-title'), /8 out of 10/)
  report.test = await said('ask')
  await shot('3-test-result')
  await page.click('#stop')

  // Down the wall. The cat comes too.
  for (const id of ['edge', 'knows', 'day', 'coat', 'kittens', 'install']) {
    await page.evaluate(i => document.getElementById(i).scrollIntoView(), id)
    await page.waitForTimeout(2600)
    assert.ok(await page.evaluate(() => window.ckitty.out), `no cat at ${id}`)
    const at = await page.evaluate(() => { const r = document.getElementById('pet').getBoundingClientRect(); return { x: r.x + r.width / 2, y: r.y + r.height / 2, w: innerWidth, h: innerHeight } })
    assert.ok(at.x > -80 && at.x < at.w + 80 && at.y > -160 && at.y < at.h + 60, `cat is off screen at ${id}: ${JSON.stringify(at)}`)
    await shot(`4-${id}`)
  }

  const slide = (id, v) => page.locator(`#${id}`).evaluate((el, v) => { el.value = v; el.dispatchEvent(new Event('input', { bubbles: true })) }, String(v))
  await slide('usual', 80)
  report.stuck = await said('stuck-out')
  await slide('degrees', 60)
  await page.click('[data-event="fail"]')
  await page.click('#day-canvas', { position: { x: 40, y: 30 } })
  assert.match(await said('day-out'), /^\d\d:\d\d, .+ is .+\.$/)

  // Change a gene, call a cat, refuse nonsense, take a kitten home.
  const before = await said('cat-code')
  await page.click('[data-locus="2"][data-copy="0"]')
  assert.notEqual(await said('cat-code'), before)
  assert.match(page.url(), /\?cat=[0-9a-z]{13}$/)
  await page.fill('#seed', '123'); await page.click('#find button[type=submit]')
  assert.match(page.url(), /\?seed=123$/)
  await page.fill('#seed', 'dog'); await page.click('#find button[type=submit]')
  assert.match(await said('said'), /A cat is a number/)
  await page.click('#next-litter')
  await page.click('.kitten >> nth=0')
  assert.match(await said('litter-said'), /lives here now/)
  await page.fill('#queen-in', '19'); await page.locator('#queen-in').press('Enter')
  assert.match(await said('litter-said'), /cannot be the queen/)

  // Fingers need room.
  if (phone) {
    const small = await page.evaluate(() => [...document.querySelectorAll('button:not(#pet), input')].filter(b => b.offsetParent && (b.getBoundingClientRect().height < 43.5 || b.getBoundingClientRect().width < 43.5)).map(b => b.id || b.textContent))
    assert.deepEqual(small, [], 'targets under 44 px')
  }

  // The cost of a frame, on the first screen and out on the wall.
  for (const id of ['top', 'coat', 'install']) {
    await page.evaluate(i => document.getElementById(i).scrollIntoView(), id)
    await page.waitForTimeout(400)
    await page.evaluate(() => { window.ckitty.work.length = 0 })
    await page.waitForTimeout(2500)
    report[`ms at ${id}`] = await page.evaluate(() => { const w = [...window.ckitty.work].sort((a, b) => a - b); return { frames: w.length, median: +w[w.length >> 1].toFixed(2), p95: +w[Math.floor(w.length * 0.95)].toFixed(2) } })
  }
  await page.goto(`${url}?seed=123#install`)
  await page.waitForSelector('html.ready')
  assert.equal(await page.evaluate(() => window.ckitty.cat), '123')

  // With reduced motion asked for, the page still works.
  await page.emulateMedia({ reducedMotion: 'reduce' })
  await page.goto(url)
  await page.waitForSelector('html.ready')
  await page.click('[data-signal="2"]')
  await page.waitForTimeout(1500)
  await shot('5-reduced-motion')
  assert.deepEqual(errors, [])
  console.log(engine, size, 'ok', JSON.stringify(report))
} catch (e) {
  await shot('broken')
  console.log(engine, size, 'BROKEN', e.message, JSON.stringify(errors))
  process.exitCode = 1
}

// The link preview is a page too. Copy it over web/public/og.png if the words or the cat change.
if (dir && engine === 'chromium' && size === 'desktop') {
  await page.setViewportSize({ width: 1200, height: 630 })
  await page.goto(new URL('og.html', import.meta.url).href)
  await page.evaluate(() => document.fonts.ready)
  await page.screenshot({ path: `${dir}/og.png` })
}
await browser.close()

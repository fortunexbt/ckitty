// The page has to run the same cat as the terminal, and quote the same numbers.
// Needs node and a built ./ckitty. Run: node tests/test_web.mjs
import assert from 'node:assert/strict'
import { execFileSync } from 'node:child_process'
import { existsSync, readdirSync, readFileSync, statSync } from 'node:fs'
import { test } from 'node:test'

const root = new URL('../', import.meta.url)
const read = f => readFileSync(new URL(f, root), 'utf8')
const wasm = readFileSync(new URL('web/public/ckitty.wasm', root))
const { instance, module } = await WebAssembly.instantiate(wasm, { env: {}, wasi_snapshot_preview1: { proc_exit() {} } })
const c = instance.exports
c._initialize?.()
const mem = new Uint8Array(c.memory.buffer)
const say = s => { const b = Buffer.from(s); mem.set(b, c.text_at()); mem[c.text_at() + b.length] = 0 }
const heard = () => { let e = c.text_at(); while (mem[e]) e++; return Buffer.from(mem.subarray(c.text_at(), e)).toString() }
const native = (...a) => execFileSync(new URL('ckitty', root).pathname, a, { encoding: 'utf8' })

test('small, and cannot reach anything', () => {
  assert.ok(wasm.length < 120_000, `${wasm.length} bytes`)
  assert.deepEqual(WebAssembly.Module.imports(module).filter(i => !(i.module === 'wasi_snapshot_preview1' && i.name === 'proc_exit')), [])
})

test('the page and the terminal agree about cats', () => {
  for (const seed of ['0', '1', '19', '123', '31337', '4294967295']) {
    say(seed); c.cat_about()
    const [code, name, coat, ems] = heard().split('\n')
    const card = native('--card', seed, '--ascii')
    for (const part of [code, name, coat, ems]) assert.ok(card.includes(part), `${seed}: ${part}`)
  }
})

test('and about litters', () => {
  say('1 19')
  const n = c.litter(3), codes = heard().trim().split('\n')
  const lines = native('--litter', '1', '19', '3').split('\n').filter(l => /^(girl|boy)/.test(l))
  assert.equal(lines.length, n)
  lines.forEach((l, i) => assert.ok(l.includes(codes[i])))
})

test('old links still open a cat', () => {
  for (const [text, fine] of [['1', 1], ['123', 1], ['4294967295', 1], ['4294967296', 0], ['', 0], ['<b>', 0]]) { say(text); assert.equal(c.cat_ok(), fine, text) }
})

test('every element the script asks for is on the page', () => {
  const html = read('web/public/index.html'), js = read('web/public/app.js')
  for (const [, id] of js.matchAll(/\$\('([\w-]+)'\)/g)) assert.ok(html.includes(`id="${id}"`), id)
  for (const [, file] of html.matchAll(/(?:src|href)="\/([\w./-]+)"/g)) assert.ok(existsSync(new URL(`web/public/${file}`, root)) && statSync(new URL(`web/public/${file}`, root)).size > 0, file)
})

test('the page quotes the measured numbers', () => {
  const numbers = JSON.parse(read('docs/readability.json')), html = read('web/public/index.html')
  for (const row of ['cat', 'word', 'dot', 'dot_no_red_green', 'pane', 'pane_no_red_green']) {
    const cells = html.match(new RegExp(`<tr[^>]*data-row="${row}"[^>]*>(.*?)</tr>`, 's'))?.[1].match(/<td>(\d+)%/g)?.map(t => Number(t.match(/\d+/)[0]))
    assert.deepEqual(cells, numbers[row].map(v => Math.round(v * 100)), row)
  }
})

test('zero dependencies: only the C library, and a page that imports only its own files', () => {
  const libc = 'errno fcntl math poll signal stddef stdint stdio stdlib string sys/file sys/ioctl sys/stat termios time unistd'.split(' ')
  for (const file of readdirSync(new URL('src/', root))) for (const [, open, name] of read(`src/${file}`).matchAll(/^\s*#\s*include\s*(["<]?)([^">\s]*)/gm)) {
    assert.ok(open === '"' ? name === 'ck.h' : open === '<' && libc.includes(name.replace(/\.h$/, '')), `src/${file} includes ${name}`)
  }
  for (const [, lib] of read('Makefile').matchAll(/\s-l(\w+)/g)) assert.equal(lib, 'm', `the Makefile links ${lib}`)
  for (const file of readdirSync(new URL('web/public/', root)).filter(f => f.endsWith('.js'))) {
    for (const [, name] of read(`web/public/${file}`).matchAll(/\b(?:from|import)\s*\(?\s*['"]([^'"]+)/g)) assert.match(name, /^\.\//, `${file} imports ${name}`)
  }
  assert.doesNotMatch(read('web/public/index.html'), /<script[^>]+src="(?!\/)|<script[^>]+src="\/\//, 'a script from another site')
  assert.ok(!existsSync(new URL('package.json', root)), 'package.json')
})

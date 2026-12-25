import { test } from 'node:test'
import assert from 'node:assert/strict'
import sharp from 'sharp'
import { browserWalk } from '../browser.mjs'

test('offline walk, menus, sharing, rain and stair views', async (t) => {
  const { page, open, close, errors } = await browserWalk()
  t.after(close)
  await page.setViewportSize({ width: 480, height: 270 })
  await page.addInitScript(() => {
    Object.defineProperty(navigator, 'clipboard', {
      value: { writeText: async (url) => (window.copied = url) },
    })
  })
  page.on('request', (request) => {
    if (/^https?:/.test(request.url())) errors.push('Unexpected request ' + request.url())
  })
  await open({})
  const header = page.locator('header button')
  assert.deepEqual(await header.allTextContents(), ['Share'])
  await page.click('#share')
  const initial = new URL(await page.evaluate(() => window.copied))
  await page.click('#edit')
  const seed = await page.inputValue('#seed')
  assert.match(seed, /^[1-9]\d{3}$/)
  assert.equal(initial.hash, `#s${seed}r1`)
  await page.fill('#seed', '42')
  await page.fill('#room', '33')
  await page.press('#room', 'Enter')
  await page.waitForSelector('canvas[data-room="33"]')
  await page.click('#enter')
  await page.waitForSelector('main', { state: 'hidden' })
  await page.keyboard.down('w')
  await page.mouse.move(160, 160)
  await page.evaluate(
    () => new Promise((resolve) => requestAnimationFrame(() => requestAnimationFrame(resolve)))
  )
  await page.keyboard.up('w')
  await page.keyboard.press('Escape')
  await page.waitForSelector('main')
  assert.equal(await page.textContent('#enter span'), 'Resume')
  assert.deepEqual(await header.allTextContents(), ['Share'])
  await page.click('#share')
  const link = new URL(await page.evaluate(() => window.copied))
  assert.equal(link.search, '')
  assert.equal(link.hash, '#s42r33')
  assert.equal(await page.textContent('#share span'), 'Copied')
  await open({ seed: 42, room: 4, via: '2.1' })
  await page.click('#share')
  const detour = await page.evaluate(() => window.copied)
  assert.equal(new URL(detour).hash, '#s42r4v2.1')
  await page.goto(link.href)
  await page.waitForSelector('canvas[data-room="33"]')
  // Only the fragment changes when following another link in the same tab.
  await page.goto(detour)
  await page.waitForSelector('canvas[data-room="4"]')
  await page.click('#share')
  assert.equal(await page.evaluate(() => window.copied), detour)
  await page.evaluate(() => {
    navigator.clipboard.writeText = async () => {
      throw Error('Clipboard blocked')
    }
  })
  await page.click('#share')
  assert.equal(await page.inputValue('#room-link'), detour)
  await page.keyboard.press('Escape')
  await page.waitForSelector('#share-dialog', { state: 'hidden' })
  await open({ seed: 42, room: 10, view: 5 })
  assert.equal(await page.locator('canvas').getAttribute('data-views'), '6')
  await open({ seed: 42, room: 7, view: 1 })
  // Rain on a raised gallery needs a second reflection above the main floor.
  await open({ seed: 42, room: 6, via: '2.1.1.1', view: 1 })
  // View 4 looks into the stair from just beyond the jamb. Sample the
  // same wall near the opening and deeper in, clear of the landing lamp.
  // In Unreal the first stays about even (36 to 33) and the second fades
  // (26 to 9). A slow machine's coarse light needs some slack.
  for (const [room, via, fade] of [[6, '2.1.1.1', 0.9], [5, '2.1.1', 1.4]]) {
    await open({ seed: 42, room, via, view: 4 })
    const shot = await page.screenshot()
    const brightness = async (left) => {
      const [value] = await sharp(shot)
        .extract({ left, top: 105, width: 35, height: 60 })
        .resize(1, 1, { fit: 'fill' })
        .greyscale()
        .raw()
        .toBuffer()
      return value
    }
    const near = await brightness(20)
    const far = await brightness(175)
    assert.ok(near > far * fade, `Room ${room} stair wall goes from ${near} to ${far}`)
  }
  await open({ seed: 42, room: 3, via: 2, view: 1 })
  assert.equal(await page.locator('canvas').getAttribute('data-room'), '3')
  assert.deepEqual(errors, [])
})

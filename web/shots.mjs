import { mkdir } from 'node:fs/promises'
import { fileURLToPath } from 'node:url'
import { browserWalk } from './browser.mjs'

const [seed = '42', rooms = '1', settle = '10'] = process.argv.slice(2)
if (
  !/^\d+$/.test(seed) ||
  BigInt(seed) >= 1n << 64n ||
  !rooms.split(',').every((n) => /^\d+$/.test(n) && Number(n) >= 1 && Number(n) <= 1000)
) {
  throw Error('Expected a 64-bit unsigned seed and a comma-separated list of rooms (1–1000)')
}
const folder = fileURLToPath(new URL('../build/shots/', import.meta.url))
await mkdir(folder, { recursive: true })
const { page, open, close } = await browserWalk()
try {
  await page.setViewportSize({ width: 1600, height: 900 })
  for (const room of rooms.split(',')) {
    for (let view = 1; view <= 6; view++) {
      await open({ seed, room, view, settle })
      const path = folder + 'room-' + room.padStart(2, '0') + '-' + view + '.png'
      await page.screenshot({ path })
      console.log(path)
      if (view === Number(await page.locator('canvas').getAttribute('data-views'))) break
    }
  }
} finally {
  await close()
}

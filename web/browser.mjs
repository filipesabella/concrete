import { chromium } from 'playwright'

export async function browserWalk() {
  const browser = await chromium.launch({
    executablePath: process.env.CHROME,
    args: ['--enable-unsafe-swiftshader'],
  })
  const page = await browser.newPage()
  const errors = []
  page.on('pageerror', (e) => errors.push(e.message))
  page.on('console', (m) => {
    if (m.type() === 'error' || m.text().includes('INVALID_')) errors.push(m.text())
  })
  async function open(query) {
    const url = new URL('../build/concrete.html', import.meta.url)
    url.search = new URLSearchParams(query)
    await page.goto(url.href)
    await page.waitForSelector('view' in query ? 'canvas[data-views]' : '#enter:enabled')
    if (errors.length) throw Error(errors.join('\n'))
  }
  return { page, open, errors, close: () => browser.close() }
}

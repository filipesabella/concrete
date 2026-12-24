import { readFile } from 'node:fs/promises'
import { test } from 'node:test'
import assert from 'node:assert/strict'
import { generator } from '../world.ts'
import { walker, obstacles, direction, move, guide, body, tick } from '../walker.ts'

const wasm = await readFile('../build/dream.wasm')
test('a jump through the second exit reaches the same room as walking through it', async () => {
  const engine = await generator(wasm)
  engine.begin(42n, 2)
  const gallery = engine.cross([7800, 3195, -990])
  assert.equal(gallery?.room, 3)
  assert.deepEqual(gallery.via, [2])
  assert.deepEqual(engine.begin(42n, 3, 2), gallery)
  assert.notDeepEqual(engine.begin(42n, 3), gallery)
  assert.deepEqual(engine.begin(42n, 3, 99), engine.begin(42n, 3))
})

test('a shared detour survives further crossings and backtracking', async () => {
  const engine = await generator(wasm)
  const gallery = engine.begin(42n, 3, 2)
  const route = engine.route(false)
  const next = engine.cross(route.at(-1))
  assert.deepEqual(next.via, [2, 1])
  assert.deepEqual(engine.begin(42n, next.room, next.via), next)
  assert.deepEqual(engine.cross(route.at(-2)), gallery)
  // Cross the midpoint of the incoming stair towards room 2.
  assert.deepEqual(engine.cross([7500, 3195, -990]), engine.begin(42n, 2))
})

test('walking reaches 1.5 m/s and running reaches 4 m/s and stops at a wall', async () => {
  const engine = await generator(wasm)
  const scene = engine.begin(42n, 1)
  const p = walker(scene)
  Object.assign(p, { x: 0, y: 0, z: 0, yaw: 0 })
  for (let i = 0; i < 120; i++) direction(p, 1, 0, 'walk')
  assert.equal(p.vy, 150)
  for (let i = 0; i < 120; i++) direction(p, 1, 0, 'run')
  assert.equal(p.vy, 400)
  const solid = [
    { min: [-200, -200, -10], max: [200, 200, 0] },
    { min: [-200, 100, 0], max: [200, 110, 270] },
  ]
  for (let i = 0; i < 30; i++) move(p, scene, solid)
  assert.ok(p.y >= 68 && p.y <= 72)
  assert.equal(p.vy, 0)
})

test('super speed caps diagonal movement at 20 m/s and stops on release', async () => {
  const engine = await generator(wasm)
  const p = walker(engine.begin(42n, 1))
  direction(p, 1, 1, 'super')
  assert.ok(Math.abs(Math.hypot(p.vx, p.vy) - 2000) < 1e-6)
  direction(p, 0, 0, 'super')
  assert.equal(Math.hypot(p.vx, p.vy), 0)
})

test('seed 42 reaches and climbs through 24 consecutive rooms', async () => {
  const engine = await generator(wasm)
  let scene = engine.begin(42n, 1)
  const p = walker(scene)
  for (let i = 1; i <= 24; ++i) {
    const route = engine.route(true),
      solid = obstacles(scene)
    let stuck = 0
    while (scene.room === i) {
      const { x, y } = p
      guide(p, route)
      move(p, scene, solid)
      stuck = Math.hypot(x - p.x, y - p.y) < 0.1 ? stuck + tick : 0
      assert.ok(stuck < 1, 'Stuck in ' + i + ' at ' + body(p) + ' going to ' + route[0])
      scene = engine.cross(body(p)) ?? scene
    }
    assert.equal(scene.room, i + 1)
  }
})

test('the same stair leads back to the same room', async () => {
  const engine = await generator(wasm)
  const start = engine.begin(18446744073709551615n, 6)
  const p = walker(start)
  const route = engine.route(false).slice(2)
  const solid = obstacles(start)
  const history = []
  for (let i = 0; i < 50000; ++i) {
    history.push(body(p))
    guide(p, route)
    move(p, start, solid)
    const next = engine.cross(body(p))
    if (next) {
      assert.equal(next.room, 7)
      assert.ok(engine.depth(body(p)) > 0)
      for (const point of history.reverse()) {
        const previous = engine.cross(point)
        if (previous) {
          assert.deepEqual(previous, start)
          return
        }
      }
      assert.fail('No crossing on return')
    }
  }
  assert.fail('No outward crossing')
})

test('browser plans match the native preview', async () => {
  const { execFileSync } = await import('node:child_process')
  const { mkdtemp, rm } = await import('node:fs/promises')
  const { tmpdir } = await import('node:os')
  const { join } = await import('node:path')
  const folder = await mkdtemp(join(tmpdir(), 'concrete-'))
  try {
    const path = join(folder, 'preview.html')
    const engine = await generator(wasm)
    for (const seed of [0n, 42n, 18446744073709551615n]) {
      execFileSync('../build/preview-dream', [String(seed), '12', path])
      assert.equal(engine.plans(seed, 12), await readFile(path, 'utf8'))
    }
  } finally {
    await rm(folder, { recursive: true })
  }
})

test('a wall blocks forward motion and allows sliding along it', async () => {
  const engine = await generator(wasm)
  const scene = engine.begin(1n, 1)
  const p = walker(scene)
  const solid = [
    { min: [-200, -200, -10], max: [200, 200, 0] },
    { min: [-200, 100, 0], max: [200, 200, 270] },
  ]
  Object.assign(p, { x: 0, y: 0, z: 0 })
  for (let i = 0; i < 120; ++i) {
    p.vx = 100
    p.vy = 300
    move(p, scene, solid)
  }
  assert.ok(p.y >= 69 && p.y <= 72)
  assert.ok(Math.abs(p.x - 100) < 0.01)
  assert.equal(p.z, 0)
})

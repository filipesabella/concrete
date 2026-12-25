import { generator, type Scene } from './world.ts'
import { views } from './views.ts'
import { textures } from './materials.ts'
import { renderer } from './render.ts'
import { body, direction, guide, look, move, obstacles, tick, walker } from './walker.ts'

const canvas = document.querySelector('canvas')!
const menu = document.querySelector('main')!
const enter = document.querySelector<HTMLButtonElement>('#enter')!
const title = enter.querySelector('span')!
const controls = document.querySelector('#controls')!
const edit = document.querySelector<HTMLButtonElement>('#edit')!
const dialog = document.querySelector('dialog')!
const seedInput = document.querySelector<HTMLInputElement>('#seed')!
const roomInput = document.querySelector<HTMLInputElement>('#room')!
const share = document.querySelector<HTMLButtonElement>('#share')!
const shareLabel = share.querySelector('span')!
const shareDialog = document.querySelector<HTMLDialogElement>('#share-dialog')!
const roomLink = document.querySelector<HTMLInputElement>('#room-link')!
const pauseButton = document.querySelector<HTMLButtonElement>('#pause')!
const touch = matchMedia('(pointer:coarse)').matches
const maxSeed = (1n << 64n) - 1n
const query = new URLSearchParams(location.search)
// Desktop file launchers can discard the query before the browser sees it.
// Keep offline room links in the fragment, including the full exit sequence.
const roomFragment = /^#s(\d+)r(\d+)(?:v(\d+(?:\.\d+)*))?$/i
const linked = roomFragment.exec(location.hash)
if (linked) {
  query.set('seed', linked[1])
  query.set('room', linked[2])
  query.set('via', linked[3] ?? '')
}
// Opening another room in this tab can be a same-document navigation.
window.addEventListener('hashchange', () => {
  if (linked || roomFragment.test(location.hash)) location.reload()
})

function numeric(name: string, fallback: number, max: number) {
  const value = Number(query.get(name))
  return Number.isInteger(value) && value >= 1 && value <= max ? value : fallback
}

async function start() {
  const [engine, scans] = await Promise.all([
    generator(Uint8Array.from(atob(GENERATOR), (c) => c.charCodeAt(0))),
    textures(),
  ])
  const view = renderer(canvas, scans)
  const raw = query.get('seed') ?? ''
  let seed =
    /^\d{1,20}$/.test(raw) && BigInt(raw) <= maxSeed
      ? BigInt(raw)
      : BigInt(1000 + Math.floor(Math.random() * 9000))
  const exits = query.get('via') ?? ''
  const via = /^\d{1,3}(?:\.\d{1,3})*$/.test(exits) ? exits.split('.').map(Number) : []
  // A shared walk can extend past the last room available for a direct jump.
  let scene = engine.begin(seed, numeric('room', 1, 1000 + via.length), via)
  let player = walker(scene)
  let solid: ReturnType<typeof obstacles>
  let auto = numeric('autopilot', 0, 1000)
  const climb = query.has('climb')
  // A direct jump starts at the entrance, past the incoming landing and door.
  let route = auto ? engine.route(climb).slice(scene.room > 1 ? 2 : 0) : []
  let elapsed = 0,
    last = performance.now(),
    remainder = 0,
    stuck = 0
  const keys = new Set<string>()
  let superSpeed = false
  const pointers = new Map<number, { x: number; y: number; steer: boolean }>()
  let forward = 0,
    right = 0

  let dirty = true
  window.addEventListener('resize', () => {
    dirty = true
  })
  function load(world: Scene) {
    dirty = true
    scene = world
    solid = obstacles(scene)
    view.load(scene)
    const labels = edit.querySelectorAll('span')
    labels[0].textContent = 'Seed ' + seed
    labels[1].textContent = 'Room ' + scene.room
    shareLabel.textContent = 'Share'
    canvas.dataset.room = String(scene.room)
  }
  load(scene)
  if (query.has('view')) {
    const shots = views(scene, engine.route(false))
    const shot = shots[numeric('view', 1, 6) - 1]
    menu.hidden = true
    const renderShot = () => {
      const pose = shot ?? shots[0]
      view.draw(pose, numeric('settle', 10, 3600), 10, engine.depth(body(pose)))
    }
    renderShot()
    window.addEventListener('resize', renderShot)
    canvas.dataset.views = String(shots.length)
    return
  }
  function pause() {
    auto = 0
    keys.clear()
    pointers.clear()
    forward = right = player.vx = player.vy = 0
    if (document.pointerLockElement) document.exitPointerLock()
    menu.hidden = false
    pauseButton.hidden = true
    title.textContent = 'Resume'
  }
  function dragMode() {
    pauseButton.hidden = !menu.hidden
    if (!touch)
      controls.textContent = 'WASD to walk  ·  Drag to look  ·  Shift to hurry  ·  Esc to pause'
  }
  function play() {
    menu.hidden = true
    canvas.focus()
    if (touch || !canvas.requestPointerLock) dragMode()
    else canvas.requestPointerLock()?.catch(dragMode)
  }
  pauseButton.onclick = pause
  enter.onclick = play
  title.textContent = 'Enter dream'
  controls.textContent = touch
    ? 'Drag left to walk  ·  Drag right to look'
    : 'WASD to walk  ·  Mouse to look  ·  Shift to hurry  ·  Esc to pause'
  enter.disabled = edit.disabled = share.disabled = false
  let resetShare: number | undefined
  share.onclick = async () => {
    const url = new URL(location.href)
    url.search = url.hash = ''
    const via = scene.via.join('.')
    if (url.protocol === 'file:') {
      url.hash = 's' + seed + 'r' + scene.room + (via ? 'v' + via : '')
    } else {
      url.searchParams.set('seed', String(seed))
      url.searchParams.set('room', String(scene.room))
      if (via) url.searchParams.set('via', via)
    }
    clearTimeout(resetShare)
    try {
      await navigator.clipboard.writeText(url.href)
      shareLabel.textContent = 'Copied'
      resetShare = window.setTimeout(() => (shareLabel.textContent = 'Share'), 2000)
    } catch {
      shareLabel.textContent = 'Share'
      roomLink.value = url.href
      shareDialog.showModal()
      roomLink.select()
    }
  }
  edit.onclick = () => {
    seedInput.setCustomValidity('')
    seedInput.value = String(seed)
    roomInput.value = String(scene.room)
    dialog.showModal()
  }
  seedInput.oninput = () => {
    seedInput.setCustomValidity(
      /^\d{1,20}$/.test(seedInput.value) && BigInt(seedInput.value) > maxSeed
        ? 'Enter a seed up to ' + maxSeed
        : ''
    )
  }
  document.querySelector<HTMLButtonElement>('#cancel')!.onclick = () => dialog.close()
  dialog.querySelector('form')!.onsubmit = (e) => {
    e.preventDefault()
    seed = BigInt(seedInput.value)
    load(engine.begin(seed, roomInput.valueAsNumber))
    player = walker(scene)
    dialog.close()
    title.textContent = 'Enter dream'
  }
  document.onpointerlockerror = dragMode
  document.onpointerlockchange = () => {
    if (!document.pointerLockElement) pause()
    else pauseButton.hidden = true
  }
  window.onblur = () => {
    if (menu.hidden) pause()
  }
  window.onkeydown = (e) => {
    if (dialog.open || shareDialog.open) return
    if (e.code === 'Escape') {
      if (menu.hidden) pause()
    } else if (menu.hidden && e.code === 'KeyG') {
      if (e.repeat || e.ctrlKey || e.metaKey || e.altKey) return
      superSpeed = !superSpeed
      if (!superSpeed) player.vx = player.vy = 0
    } else if (menu.hidden) {
      keys.add(e.code)
      if (e.code.startsWith('Arrow')) e.preventDefault()
    }
  }
  window.onkeyup = (e) => keys.delete(e.code)
  canvas.onpointerdown = (e) => {
    if (!menu.hidden || document.pointerLockElement) return
    canvas.setPointerCapture(e.pointerId)
    pointers.set(e.pointerId, {
      x: e.clientX,
      y: e.clientY,
      steer: e.pointerType === 'touch' && e.clientX < innerWidth / 2,
    })
  }
  canvas.onpointerup = canvas.onpointercancel = (e) => {
    if (pointers.get(e.pointerId)?.steer) forward = right = 0
    pointers.delete(e.pointerId)
  }
  document.onmousemove = (e) => {
    if (document.pointerLockElement && menu.hidden) look(player, e.movementX, e.movementY)
  }
  canvas.onpointermove = (e) => {
    const origin = pointers.get(e.pointerId)
    if (!origin) return
    const dx = e.clientX - origin.x,
      dy = e.clientY - origin.y
    if (origin.steer) {
      right = dx / 48
      forward = -dy / 48
    } else {
      look(player, dx * 2.5, dy * 2.5)
      origin.x = e.clientX
      origin.y = e.clientY
    }
  }
  const pressed = (a: string, b: string) => Number(keys.has(a) || keys.has(b))
  function step() {
    const { x, y } = player
    if (auto) guide(player, route)
    else {
      const hurry =
        Math.hypot(forward, right) > 1.65 || keys.has('ShiftLeft') || keys.has('ShiftRight')
      direction(
        player,
        forward + pressed('KeyW', 'ArrowUp') - pressed('KeyS', 'ArrowDown'),
        right + pressed('KeyD', 'ArrowRight') - pressed('KeyA', 'ArrowLeft'),
        superSpeed ? 'super' : hurry ? 'run' : 'walk'
      )
    }
    move(player, scene, solid)
    stuck = auto && Math.hypot(player.x - x, player.y - y) < 0.1 ? stuck + tick : 0
    if (stuck > 5) throw Error('Autopilot stuck in room ' + scene.room)
    const next = engine.cross(body(player))
    if (next) {
      load(next)
      if (auto && --auto === 0) pause()
      else if (auto) route = engine.route(climb)
    }
  }
  function draw(now: number) {
    const dt = Math.min(0.1, (now - last) / 1000)
    last = now
    if (menu.hidden || dirty) {
      elapsed += dt
      remainder += dt
      while (remainder >= tick) {
        if (menu.hidden) step()
        remainder -= tick
      }
      dirty = false
      view.draw(player, elapsed, dt, engine.depth(body(player)))
    }
    requestAnimationFrame(draw)
  }
  if (auto) menu.hidden = true
  draw(performance.now())
}

start().catch((error) => {
  title.textContent = 'Unable to enter'
  controls.textContent = 'This walk needs WebGL 2 and WebAssembly. ' + error.message
  console.error(error)
})

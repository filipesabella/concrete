export type Point = [number, number, number]
export type Box = { min: Point; max: Point }
export const finish = { concrete: 0, furniture: 1, water: 2, fallingWater: 3, object: 4, canvas: 5 }
export type Block = Box & { finish: number; chamfer: number }
export type Glow = Box & { towards: Point; kelvin: number; strength: number }
export type Ball = { centre: Point; radius: number; dripping?: { from: number; water: number } }
export type Rain = Box & { shelter: Box; walls: number[] }
export type Sky = { dawn: boolean; sun: Point; strength: number; rain?: Rain }
export type Blocks = {
  solid: Block[]
  barriers: Box[]
  glows: Glow[]
  floor: number
  form: number
  damp: number
  sky?: Sky
  ball?: Ball
}
export type Scene = {
  room: number
  via: number[]
  entrance: Point
  heading: number
  bounds: Box
  feature?: Box
  space: Blocks
  doorways: Box[]
  stairs: Blocks[]
}

type Generator = {
  memory: WebAssembly.Memory
  _initialize(): void
  begin(seed: bigint, room: number): void
  takeExit(number: number): void
  scene(): number
  crossStair(...position: Point): number
  stairDepth(...position: Point): number
  waypoints(climb: boolean): number
  plans(seed: bigint, count: number): number
}

export async function generator(bytes: BufferSource) {
  // libc's diagnostics reference these three WASI calls. No file descriptors are open.
  const badFile = () => 8
  const { instance } = await WebAssembly.instantiate(bytes, {
    wasi_snapshot_preview1: { fd_close: badFile, fd_seek: badFile, fd_write: badFile },
  })
  const api = instance.exports as unknown as Generator
  api._initialize()
  const decoder = new TextDecoder()
  function read(address: number) {
    const data = new Uint8Array(api.memory.buffer, address)
    return decoder.decode(data.subarray(0, data.indexOf(0)))
  }
  const scene = (): Scene => JSON.parse(read(api.scene()))
  return {
    begin(seed: bigint, room: number, via: number | number[] = []) {
      const exits = typeof via === 'number' ? [via] : via
      const route = exits.length < room ? exits : []
      api.begin(seed, room - route.length)
      for (const exit of route) api.takeExit(exit)
      return scene()
    },
    cross(body: Point): Scene | undefined {
      if (api.crossStair(...body)) return scene()
    },
    depth: (body: Point) => api.stairDepth(...body),
    route: (climb: boolean): Point[] => JSON.parse(read(api.waypoints(climb))),
    plans: (seed: bigint, count: number) => read(api.plans(seed, count)),
  }
}

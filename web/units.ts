import * as T from 'three'
import type { Box, Glow, Point, Scene } from './world.ts'

export const vec = (p: Point) => new T.Vector3(...p)
export const size = (b: Box) => vec(b.max).sub(vec(b.min))
export const middle = (b: Box) => vec(b.min).lerp(vec(b.max), 0.5)
export const skyDirection = (sun: Point) => vec(sun).add(new T.Vector3(0.25, 0.25, 0.16)).normalize()

// Light levels from unreal/Source/Concrete/Raise.cpp, in nits, candelas and
// lux at strength 100.
const panelNits = 1000
// Unreal's rectangular lights shine twice as brightly as their panels look.
const panelBoost = 2
const lampCandelas = 1000
const lampNits = 3000
const sunLux = 90
const panelOffset = 2

// FLinearColor::MakeFromColorTemperature
export function kelvin(t: number) {
  const u =
    (0.860117757 + 1.54118254e-4 * t + 1.28641212e-7 * t * t) /
    (1 + 8.42420235e-4 * t + 7.08145163e-7 * t * t)
  const v =
    (0.317398726 + 4.22806245e-5 * t + 4.20481691e-8 * t * t) /
    (1 - 2.89741816e-5 * t + 1.61456053e-7 * t * t)
  const x = (3 * u) / (2 * u - 8 * v + 4),
    y = (2 * v) / (2 * u - 8 * v + 4)
  const X = x / y,
    Z = (1 - x - y) / y
  return new T.Vector3(
    3.2404542 * X - 1.5371385 - 0.4985314 * Z,
    -0.969266 * X + 1.8760108 + 0.041556 * Z,
    0.0556434 * X - 0.2040259 + 1.0572252 * Z
  ).max(new T.Vector3())
}

const isPanel = (g: Glow) => vec(g.towards).lengthSq() > 0

// The renderer stores luminance multiplied by one factor per room. It keeps
// the image within the range of 8-bit buffers where floats are unavailable.
export function sceneScale({ space, bounds }: Scene) {
  if (space.sky) return 0.6 / skyNits(space.sky)
  const { x, y, z } = size(bounds)
  const flux = space.glows.reduce((sum, g) => {
    const d = size(g)
    const area = Math.max(d.x * d.y, d.x * d.z, d.y * d.z) / 1e4
    return (
      sum +
      (g.strength / 100) *
        (isPanel(g) ? panelNits * panelBoost * Math.PI * area : lampCandelas * 4 * Math.PI)
    )
  }, 0)
  const lux = flux / (1.56 * ((x * y + x * z + y * z) / 1e4))
  return 0.18 / T.MathUtils.clamp((0.2 * lux) / Math.PI, 0.18, 12)
}

type Weather = NonNullable<Scene['space']['sky']>
const skyNits = (sky: Weather) =>
  ((sky.dawn ? 14 : sky.rain ? 32 : 40) * sky.strength) / 100
export const sunlight = (sky: Weather, scale: number) =>
  kelvin(4000).multiplyScalar(((sunLux * sky.strength) / 100) * scale)

// Uniforms shared by every material that sees the sky or its fog.
export function atmosphere({ space }: Scene, scale: number) {
  const { sky } = space
  return {
    air: {
      value: sky
        ? new T.Vector4(
            skyNits(sky) * scale,
            sky.dawn ? 1 : 0,
            sky.rain ? 2e-5 : 1.2e-5,
            middle(space.solid[0]).z
          )
        : new T.Vector4(),
    },
    airSun: { value: sky ? skyDirection(sky.sun) : new T.Vector3(1, 0, 0) },
  }
}
export type Atmosphere = ReturnType<typeof atmosphere>

export const glowColor = (g: Glow, scale: number) =>
  kelvin(g.kelvin).multiplyScalar(
    ((isPanel(g) ? panelNits : lampNits) * g.strength * scale) / 100
  )

// An area light spans u and v around its centre and shines against u × v.
// A lamp has no u and v. Its colour is in candelas at one centimetre.
export type Emitter = {
  centre: T.Vector3
  u: T.Vector3
  v: T.Vector3
  color: T.Vector3
  radius: number
  // The light of the glowing surface itself, relative to the light it casts.
  glow: number
}
export function emitter(g: Glow, scale: number): Emitter {
  const d = size(g)
  const towards = vec(g.towards)
  const color = kelvin(g.kelvin)
  if (!isPanel(g))
    return {
      centre: middle(g),
      u: new T.Vector3(),
      v: new T.Vector3(),
      color: color.multiplyScalar(((lampCandelas * 1e4 * g.strength) / 100) * scale),
      radius: d.x / 2,
      // A cube shows a quarter of its surface on average.
      glow: (lampNits * 1.5 * (d.x / 100) ** 2) / lampCandelas,
    }
  const k = [0, 1, 2].find((i) => g.towards[i] !== 0)!
  const half = (i: number) =>
    new T.Vector3().setComponent(i % 3, d.getComponent(i % 3) / 2)
  const [u, v] = g.towards[k] > 0 ? [half(k + 2), half(k + 1)] : [half(k + 1), half(k + 2)]
  return {
    centre: middle(g).addScaledVector(towards, panelOffset),
    u,
    v,
    color: color.multiplyScalar(((panelNits * panelBoost * g.strength) / 100) * scale),
    radius: 0,
    glow: 1 / panelBoost,
  }
}

declare const GENERATOR: string
declare const SCANS: Record<string, string>
declare module '*.glsl' {
  const source: string
  export default source
}

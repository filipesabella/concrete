import { build } from 'esbuild'
import { readFile, writeFile } from 'node:fs/promises'
import sharp from 'sharp'

// Everything, including the scans, travels with the HTML. No file:// fetches.
const scans = {}
for (const name of ['Boards', 'UprightBoards', 'Panels', 'Floor']) {
  for (const channel of ['Color', 'Surface', 'Normal']) {
    const key = name + '_' + channel
    const jpeg = await sharp('../unreal/Art/scans/' + key + '.jpg')
      .resize({ width: 2048, withoutEnlargement: true })
      .jpeg({ quality: 90, chromaSubsampling: '4:4:4' })
      .toBuffer()
    scans[key] = 'data:image/jpeg;base64,' + jpeg.toString('base64')
  }
}
const wasm = await readFile('../build/dream.wasm', 'base64')
const bundle = await build({
  entryPoints: ['main.ts'],
  write: false,
  bundle: true,
  minify: true,
  target: 'es2022',
  loader: { '.glsl': 'text' },
  define: { SCANS: JSON.stringify(scans), GENERATOR: JSON.stringify(wasm) },
})
const html = await readFile('index.html', 'utf8')
const license = await readFile('node_modules/three/LICENSE', 'utf8')
const script =
  '/*!' + license + '*/\n' + bundle.outputFiles[0].text.replaceAll(/<\/script/gi, '<\\/script')
await writeFile(
  '../build/concrete.html',
  html.replace('<!-- bundle -->', () => '<script>' + script + '</script>')
)

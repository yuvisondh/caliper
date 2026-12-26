import { create } from 'zustand'
import { compile, type Diagnostic, exportStl, type Parameter } from '@/compiler/client'
import bracket from '../../examples/bracket.cal?raw'
import cup from '../../examples/cup.cal?raw'
import gear from '../../examples/gear.cal?raw'
import vase from '../../examples/vase.cal?raw'

export const examples = [
  { name: 'Gear', source: gear },
  { name: 'Vase', source: vase },
  { name: 'Bracket', source: bracket },
  { name: 'Cup', source: cup },
]

const COMPILE_DELAY_MS = 150

interface PlaygroundState {
  source: string
  diagnostics: Diagnostic[]
  parameters: Parameter[]
  /** Slider positions by parameter name, kept across edits. */
  values: Record<string, number>
  /** The last shader that compiled. It stays on screen while the source has errors. */
  shader: string | null
  compiling: boolean
  exporting: boolean

  setSource: (source: string) => void
  setValue: (name: string, value: number) => void
  /** Downloads the shape, at its current slider positions, for 3D printing. */
  downloadStl: () => Promise<void>
}

export const usePlayground = create<PlaygroundState>((set, get) => {
  let timer: ReturnType<typeof setTimeout> | undefined
  let latest = 0

  const valueOf = (parameter: Parameter) => currentValue(parameter, get().values)

  async function recompile() {
    const request = ++latest
    const source = get().source
    set({ compiling: true })

    // The first pass finds the parameters. A second pass is needed only when a slider
    // has moved, because a structural parameter changes what the program builds.
    let result = await compile(source)
    if (result.parameters.some((parameter) => valueOf(parameter) !== parameter.defaultValue)) {
      result = await compile(source, result.parameters.map(valueOf))
    }
    if (request !== latest) return // a newer edit has superseded this one

    set((state) => ({
      diagnostics: result.diagnostics,
      parameters: result.shader ? result.parameters : state.parameters,
      shader: result.shader ?? state.shader,
      compiling: false,
    }))
  }

  queueMicrotask(recompile) // compile the opening example

  return {
    source: examples[0].source,
    diagnostics: [],
    parameters: [],
    values: {},
    shader: null,
    compiling: false,
    exporting: false,

    setSource(source) {
      set({ source })
      clearTimeout(timer)
      timer = setTimeout(recompile, COMPILE_DELAY_MS)
    },

    setValue(name, value) {
      set((state) => ({ values: { ...state.values, [name]: value } }))
      // Other parameters are read by the shader directly and need no compile.
      if (get().parameters.find((parameter) => parameter.name === name)?.structural) {
        void recompile()
      }
    },

    async downloadStl() {
      const { source, parameters } = get()
      set({ exporting: true })
      const stl = await exportStl(source, parameters.map(valueOf))
      set({ exporting: false })
      if (!stl) return

      const url = URL.createObjectURL(new Blob([stl], { type: 'model/stl' }))
      const link = document.createElement('a')
      link.href = url
      link.download = 'caliper.stl'
      link.click()
      URL.revokeObjectURL(url)
    },
  }
})

/** A parameter's slider position, kept inside its range. */
export function currentValue(parameter: Parameter, values: Record<string, number>): number {
  const value = values[parameter.name] ?? parameter.defaultValue
  return Math.min(parameter.high, Math.max(parameter.low, value))
}

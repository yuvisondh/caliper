export interface Position {
  offset: number
  line: number
  column: number
}

export interface Diagnostic {
  code: string
  message: string
  help: string
  start: Position
  end: Position
}

export interface Parameter {
  name: string
  /** What the value measures. Lengths are in millimetres and angles in radians. */
  kind: 'length' | 'angle' | 'number'
  defaultValue: number
  low: number
  high: number
  /** Changing a structural parameter requires compiling again. */
  structural: boolean
}

export interface CompileResult {
  diagnostics: Diagnostic[]
  parameters: Parameter[]
  /** WGSL source defining `caliper_sdf`, or null if the program has errors. */
  shader: string | null
}

export interface Compiler {
  version(): string
  compile(source: string, parameterValues: number[]): CompileResult
  /** The shape as a binary STL file, or null if there is no shape to export. */
  exportStl(source: string, parameterValues: number[]): Uint8Array<ArrayBuffer> | null
}

export default function createCompiler(): Promise<Compiler>

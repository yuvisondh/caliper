import createCompiler, { type CompileResult } from '@caliper/compiler-wasm'

export interface CompileRequest {
  id: number
  task: 'compile' | 'exportStl'
  source: string
  parameterValues: number[]
}

export interface CompileResponse {
  id: number
  result: CompileResult | Uint8Array<ArrayBuffer> | null
}

const compiler = createCompiler()

self.onmessage = async (event: MessageEvent<CompileRequest>) => {
  const { id, task, source, parameterValues } = event.data
  const result = (await compiler)[task](source, parameterValues)
  self.postMessage({ id, result } satisfies CompileResponse)
}

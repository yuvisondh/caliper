import createCompiler, { type CompileResult } from '@caliper/compiler-wasm'

export interface CompileRequest {
  id: number
  source: string
  parameterValues: number[]
}

export interface CompileResponse {
  id: number
  result: CompileResult
}

const compiler = createCompiler()

self.onmessage = async (event: MessageEvent<CompileRequest>) => {
  const { id, source, parameterValues } = event.data
  const result = (await compiler).compile(source, parameterValues)
  self.postMessage({ id, result } satisfies CompileResponse)
}

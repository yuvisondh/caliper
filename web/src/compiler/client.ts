import type { CompileResult } from '@caliper/compiler-wasm'
import type { CompileRequest, CompileResponse } from './worker'

export type { CompileResult, Diagnostic, Parameter } from '@caliper/compiler-wasm'

// The compiler runs in a worker so that a slow compile never freezes the editor.
const worker = new Worker(new URL('./worker.ts', import.meta.url), { type: 'module' })
const pending = new Map<number, (result: CompileResponse['result']) => void>()
let nextId = 0

worker.onmessage = (event: MessageEvent<CompileResponse>) => {
  pending.get(event.data.id)?.(event.data.result)
  pending.delete(event.data.id)
}

function send(request: Omit<CompileRequest, 'id'>): Promise<CompileResponse['result']> {
  const id = nextId++
  return new Promise((resolve) => {
    pending.set(id, resolve)
    worker.postMessage({ id, ...request } satisfies CompileRequest)
  })
}

/** Compiles a program. `parameterValues` overrides defaults in declaration order. */
export async function compile(source: string, parameterValues: number[] = []) {
  return (await send({ task: 'compile', source, parameterValues })) as CompileResult
}

/** The program's shape as an STL file, or null if it has errors or is empty. */
export async function exportStl(source: string, parameterValues: number[]) {
  return (await send({ task: 'exportStl', source, parameterValues })) as Uint8Array<ArrayBuffer> | null
}

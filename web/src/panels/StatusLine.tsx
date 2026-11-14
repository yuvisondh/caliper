import { usePlayground } from '@/store'

export function StatusLine() {
  const errors = usePlayground((state) => state.diagnostics.length)
  const compiling = usePlayground((state) => state.compiling)
  const state = compiling ? '..' : errors === 0 ? 'ok' : '!!'

  return (
    <footer className="flex gap-3 border-t px-4 py-2 font-mono text-xs text-muted-foreground">
      <span className={errors > 0 && !compiling ? 'text-destructive' : undefined}>[{state}]</span>
      <span>
        {errors} {errors === 1 ? 'error' : 'errors'}
      </span>
      <span className="ml-auto">drag to orbit · scroll to zoom</span>
    </footer>
  )
}

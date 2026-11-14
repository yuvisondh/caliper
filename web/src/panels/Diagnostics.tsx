import { usePlayground } from '@/store'

/** Compiler errors, laid out with box-drawing characters the way the command line prints them. */
export function Diagnostics() {
  const diagnostics = usePlayground((state) => state.diagnostics)
  if (diagnostics.length === 0) return null

  return (
    <ul role="alert" className="max-h-48 overflow-y-auto border-t font-mono text-xs leading-relaxed">
      {diagnostics.map((diagnostic) => (
        <li key={`${diagnostic.start.offset}:${diagnostic.code}`} className="border-b px-4 py-3 last:border-b-0">
          <p>
            <span className="text-destructive">error[{diagnostic.code}]</span>
            <span className="text-muted-foreground">
              {' '}
              line {diagnostic.start.line}, column {diagnostic.start.column}
            </span>
          </p>
          <p>
            <span aria-hidden="true" className="text-muted-foreground">
              {diagnostic.help ? '├─ ' : '└─ '}
            </span>
            {diagnostic.message}
          </p>
          {diagnostic.help && (
            <p className="text-muted-foreground">
              <span aria-hidden="true">└─ </span>
              help: {diagnostic.help}
            </p>
          )}
        </li>
      ))}
    </ul>
  )
}

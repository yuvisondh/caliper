import { usePlayground } from '@/store'

export function Diagnostics() {
  const diagnostics = usePlayground((state) => state.diagnostics)
  if (diagnostics.length === 0) return null

  return (
    <ul role="alert" className="max-h-48 overflow-y-auto border-t font-mono text-xs leading-relaxed">
      {diagnostics.map((diagnostic) => (
        <li key={`${diagnostic.start.offset}:${diagnostic.code}`} className="border-b px-4 py-3 last:border-b-0">
          <p>
            <span className="text-destructive">error</span>
            <span className="text-muted-foreground">
              {' '}
              {diagnostic.start.line}:{diagnostic.start.column}{' '}
            </span>
            {diagnostic.message}
          </p>
          {diagnostic.help && <p className="text-muted-foreground">help: {diagnostic.help}</p>}
        </li>
      ))}
    </ul>
  )
}

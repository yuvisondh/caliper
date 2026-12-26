import { Download, LoaderCircle, Moon, Sun } from 'lucide-react'
import { Button } from '@/components/ui/button'
import { examples, usePlayground } from '@/store'

interface ToolbarProps {
  dark: boolean
  onToggleDark: () => void
}

export function Toolbar({ dark, onToggleDark }: ToolbarProps) {
  const setSource = usePlayground((state) => state.setSource)
  const downloadStl = usePlayground((state) => state.downloadStl)
  const exporting = usePlayground((state) => state.exporting)
  const hasErrors = usePlayground((state) => state.diagnostics.length > 0)

  return (
    <nav aria-label="Examples and settings" className="glass flex items-center gap-1 rounded-full p-1.5">
      <span className="hidden px-3 font-mono text-xs text-muted-foreground sm:inline">// examples</span>
      {examples.map((example) => (
        <Button
          key={example.name}
          variant="ghost"
          size="sm"
          className="rounded-full"
          onClick={() => setSource(example.source)}
        >
          {example.name}
        </Button>
      ))}
      <Button
        variant="ghost"
        size="sm"
        className="rounded-full"
        disabled={exporting || hasErrors}
        onClick={() => void downloadStl()}
      >
        {exporting ? <LoaderCircle className="animate-spin" /> : <Download />}
        STL
      </Button>
      <Button
        variant="ghost"
        size="icon-sm"
        className="rounded-full"
        aria-label={dark ? 'Switch to light theme' : 'Switch to dark theme'}
        onClick={onToggleDark}
      >
        {dark ? <Sun /> : <Moon />}
      </Button>
    </nav>
  )
}

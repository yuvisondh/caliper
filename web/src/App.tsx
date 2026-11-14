import { useEffect, useState } from 'react'
import { ResizableHandle, ResizablePanel, ResizablePanelGroup } from '@/components/ui/resizable'
import { Editor } from '@/editor/Editor'
import { useMediaQuery } from '@/lib/use-media-query'
import { Diagnostics } from '@/panels/Diagnostics'
import { ParameterTray } from '@/panels/ParameterTray'
import { StatusLine } from '@/panels/StatusLine'
import { Toolbar } from '@/panels/Toolbar'
import { Viewport } from '@/viewport/Viewport'

function EditorPanel() {
  return (
    <section aria-label="Editor" className="flex h-full flex-col bg-card">
      <header className="flex items-baseline gap-2 border-b px-4 py-3">
        {/* The jaws of a caliper, drawn in box characters. */}
        <span aria-hidden="true" className="font-mono text-sm text-muted-foreground">
          ├─┤
        </span>
        <h1 className="font-semibold tracking-tight">caliper</h1>
        <span className="font-mono text-xs text-muted-foreground">playground</span>
      </header>
      <div className="min-h-0 flex-1">
        <Editor />
      </div>
      <Diagnostics />
      <StatusLine />
    </section>
  )
}

function ViewportPanel({ dark, onToggleDark }: { dark: boolean; onToggleDark: () => void }) {
  return (
    <main className="viewport-backdrop relative h-full">
      <Viewport dark={dark} />
      <div className="pointer-events-none absolute inset-x-0 top-4 flex justify-center">
        <div className="pointer-events-auto">
          <Toolbar dark={dark} onToggleDark={onToggleDark} />
        </div>
      </div>
      <p className="pointer-events-none absolute bottom-4 left-4 font-mono text-xs text-muted-foreground">
        + = 10 mm
      </p>
      <div className="absolute right-4 bottom-4">
        <ParameterTray />
      </div>
    </main>
  )
}

function App() {
  const [dark, setDark] = useState(() => window.matchMedia('(prefers-color-scheme: dark)').matches)
  const wide = useMediaQuery('(min-width: 768px)')

  useEffect(() => {
    document.documentElement.classList.toggle('dark', dark)
  }, [dark])

  const editor = (
    <ResizablePanel key="editor" defaultSize="40%" minSize="20%">
      <EditorPanel />
    </ResizablePanel>
  )
  const viewport = (
    <ResizablePanel key="viewport" defaultSize="60%" minSize="30%">
      <ViewportPanel dark={dark} onToggleDark={() => setDark((value) => !value)} />
    </ResizablePanel>
  )

  // Side by side on a wide screen; on a narrow one the shape goes on top.
  return (
    <div className="h-dvh">
      <ResizablePanelGroup key={wide ? 'wide' : 'narrow'} orientation={wide ? 'horizontal' : 'vertical'}>
        {wide ? editor : viewport}
        <ResizableHandle />
        {wide ? viewport : editor}
      </ResizablePanelGroup>
    </div>
  )
}

export default App

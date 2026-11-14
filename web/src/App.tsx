import { useEffect, useState } from 'react'
import { Editor } from '@/editor/Editor'
import { Diagnostics } from '@/panels/Diagnostics'
import { ParameterTray } from '@/panels/ParameterTray'
import { StatusLine } from '@/panels/StatusLine'
import { Toolbar } from '@/panels/Toolbar'
import { Viewport } from '@/viewport/Viewport'

function App() {
  const [dark, setDark] = useState(() => window.matchMedia('(prefers-color-scheme: dark)').matches)

  useEffect(() => {
    document.documentElement.classList.toggle('dark', dark)
  }, [dark])

  return (
    <div className="grid h-dvh grid-rows-[1fr_1fr] md:grid-cols-[minmax(22rem,2fr)_3fr] md:grid-rows-1">
      <section aria-label="Editor" className="flex min-h-0 flex-col border-r bg-card max-md:order-2">
        <div className="min-h-0 flex-1">
          <Editor />
        </div>
        <Diagnostics />
        <StatusLine />
      </section>

      <main className="relative min-h-0">
        <Viewport dark={dark} />
        <div className="pointer-events-none absolute inset-x-0 top-4 flex justify-center">
          <div className="pointer-events-auto">
            <Toolbar dark={dark} onToggleDark={() => setDark((value) => !value)} />
          </div>
        </div>
        <div className="absolute right-4 bottom-4 max-md:hidden">
          <ParameterTray />
        </div>
      </main>
    </div>
  )
}

export default App

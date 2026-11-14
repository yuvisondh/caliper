import { useEffect, useRef, useState } from 'react'
import { currentValue, usePlayground } from '@/store'
import { type Camera, Renderer } from './renderer'

const INITIAL_CAMERA: Camera = { target: [0, 0, 25], yaw: -0.9, pitch: 0.45, distance: 190 }
const MAX_PIXEL_RATIO = 1.5 // every pixel runs the whole shape, so cap very dense screens

function clamp(value: number, low: number, high: number) {
  return Math.min(high, Math.max(low, value))
}

export function Viewport({ dark }: { dark: boolean }) {
  const canvasRef = useRef<HTMLCanvasElement>(null)
  const rendererRef = useRef<Renderer | null>(null)
  const cameraRef = useRef<Camera>({ ...INITIAL_CAMERA })
  const [status, setStatus] = useState<'starting' | 'ready' | 'unsupported'>('starting')
  const [drawError, setDrawError] = useState<string | null>(null)

  const shader = usePlayground((state) => state.shader)
  const parameters = usePlayground((state) => state.parameters)
  const values = usePlayground((state) => state.values)

  useEffect(() => {
    const canvas = canvasRef.current
    if (!canvas) return
    let disposed = false
    let renderer: Renderer | null = null
    const pixelRatio = () => Math.min(window.devicePixelRatio, MAX_PIXEL_RATIO)

    const observer = new ResizeObserver(() => renderer?.resize(pixelRatio()))
    void Renderer.create(canvas).then((created) => {
      if (disposed) return created?.destroy()
      if (!created) return setStatus('unsupported')
      renderer = rendererRef.current = created
      created.resize(pixelRatio())
      created.setCamera(cameraRef.current)
      observer.observe(canvas)
      setStatus('ready')
    })

    return () => {
      disposed = true
      observer.disconnect()
      renderer?.destroy()
      rendererRef.current = null
    }
  }, [])

  useEffect(() => {
    if (status !== 'ready' || !shader) return
    void rendererRef.current?.setShape(shader).then(setDrawError)
  }, [status, shader])

  useEffect(() => {
    if (status !== 'ready') return
    rendererRef.current?.setParameters(parameters.map((parameter) => currentValue(parameter, values)))
  }, [status, parameters, values])

  useEffect(() => {
    if (status === 'ready') rendererRef.current?.setDark(dark)
  }, [status, dark])

  function orbit(event: React.PointerEvent) {
    if (!(event.buttons & 1)) return
    const camera = cameraRef.current
    camera.yaw -= event.movementX * 0.008
    camera.pitch = clamp(camera.pitch + event.movementY * 0.008, -1.5, 1.5)
    rendererRef.current?.setCamera(camera)
  }

  function zoom(event: React.WheelEvent) {
    const camera = cameraRef.current
    camera.distance = clamp(camera.distance * Math.exp(event.deltaY * 0.0015), 5, 3000)
    rendererRef.current?.setCamera(camera)
  }

  return (
    <div className="relative size-full">
      <canvas
        ref={canvasRef}
        className="size-full cursor-grab touch-none active:cursor-grabbing"
        aria-label="3D preview of the shape. Drag to orbit, scroll to zoom."
        onPointerDown={(event) => event.currentTarget.setPointerCapture(event.pointerId)}
        onPointerMove={orbit}
        onWheel={zoom}
      />
      {status === 'unsupported' && (
        <p className="absolute inset-0 grid place-content-center p-8 text-center text-muted-foreground">
          This browser cannot show the 3D preview because it does not support WebGPU.
          <br />
          Try a recent version of Chrome, Edge or Safari.
        </p>
      )}
      {drawError && (
        <p role="alert" className="absolute inset-x-4 bottom-4 font-mono text-xs text-destructive">
          {drawError}
        </p>
      )}
    </div>
  )
}

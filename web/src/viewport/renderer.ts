import { MAX_PARAMETERS, UNIFORM_FLOATS, viewportShader } from './shader'

/** An orbiting camera: it looks at `target` from `distance` away. Angles are in radians. */
export interface Camera {
  target: [number, number, number]
  yaw: number
  pitch: number
  distance: number
}

const FOCAL_LENGTH = 2.2

/**
 * Draws a compiled shape with WebGPU.
 *
 * Nothing is drawn on a timer: every change calls `invalidate`, and at most one frame
 * is drawn per display refresh. A still scene uses no GPU time.
 */
export class Renderer {
  private pipeline: GPURenderPipeline | null = null
  private bindGroup: GPUBindGroup | null = null
  private readonly uniformBuffer: GPUBuffer
  private readonly uniforms = new Float32Array(UNIFORM_FLOATS)
  private frame = 0
  private shaderRequest = 0

  private readonly canvas: HTMLCanvasElement
  private readonly device: GPUDevice
  private readonly context: GPUCanvasContext
  private readonly format: GPUTextureFormat

  private constructor(canvas: HTMLCanvasElement, device: GPUDevice, context: GPUCanvasContext) {
    this.canvas = canvas
    this.device = device
    this.context = context
    this.format = navigator.gpu.getPreferredCanvasFormat()
    context.configure({ device, format: this.format, alphaMode: 'opaque' })
    this.uniformBuffer = device.createBuffer({
      size: this.uniforms.byteLength,
      usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST,
    })
  }

  /** Returns null if this browser or device cannot run WebGPU. */
  static async create(canvas: HTMLCanvasElement): Promise<Renderer | null> {
    const adapter = await navigator.gpu?.requestAdapter()
    const device = await adapter?.requestDevice()
    const context = canvas.getContext('webgpu')
    if (!device || !context) return null
    return new Renderer(canvas, device, context)
  }

  /**
   * Switches to a new shape. The current one stays on screen until the new shader is
   * ready, and for good if the new one fails. Returns an error message on failure.
   */
  async setShape(sdf: string): Promise<string | null> {
    const request = ++this.shaderRequest
    this.device.pushErrorScope('validation')
    const module = this.device.createShaderModule({ code: viewportShader(sdf) })
    const pipeline = await this.device
      .createRenderPipelineAsync({
        layout: 'auto',
        vertex: { module, entryPoint: 'vertex' },
        fragment: { module, entryPoint: 'fragment', targets: [{ format: this.format }] },
      })
      .catch(() => null)
    const error = await this.device.popErrorScope()

    if (!pipeline || error) return error?.message ?? 'The shape could not be drawn.'
    if (request !== this.shaderRequest) return null // a newer shape is on its way

    this.pipeline = pipeline
    this.bindGroup = this.device.createBindGroup({
      layout: pipeline.getBindGroupLayout(0),
      entries: [{ binding: 0, resource: { buffer: this.uniformBuffer } }],
    })
    this.invalidate()
    return null
  }

  setParameters(values: number[]) {
    for (let i = 0; i < Math.min(values.length, MAX_PARAMETERS); i++) {
      this.uniforms[20 + i * 4] = values[i]
    }
    this.invalidate()
  }

  setDark(dark: boolean) {
    this.uniforms[2] = dark ? 1 : 0
    this.invalidate()
  }

  setCamera(camera: Camera) {
    const cosPitch = Math.cos(camera.pitch)
    // Unit vector from the target towards the eye. z is up.
    const back = [
      cosPitch * Math.cos(camera.yaw),
      cosPitch * Math.sin(camera.yaw),
      Math.sin(camera.pitch),
    ]
    const forward = back.map((component) => -component)
    const right = [-Math.sin(camera.yaw), Math.cos(camera.yaw), 0]
    const up = [
      right[1] * forward[2] - right[2] * forward[1],
      right[2] * forward[0] - right[0] * forward[2],
      right[0] * forward[1] - right[1] * forward[0],
    ]

    this.uniforms.set(back.map((component, i) => camera.target[i] + component * camera.distance), 4)
    this.uniforms[7] = FOCAL_LENGTH
    this.uniforms.set(right, 8)
    this.uniforms.set(up, 12)
    this.uniforms.set(forward, 16)
    this.invalidate()
  }

  /** Matches the drawing surface to the canvas's size on screen. */
  resize(pixelRatio: number) {
    const width = Math.max(1, Math.round(this.canvas.clientWidth * pixelRatio))
    const height = Math.max(1, Math.round(this.canvas.clientHeight * pixelRatio))
    if (this.canvas.width === width && this.canvas.height === height) return
    this.canvas.width = width
    this.canvas.height = height
    this.invalidate()
  }

  destroy() {
    cancelAnimationFrame(this.frame)
    this.uniformBuffer.destroy()
    this.device.destroy()
  }

  private invalidate() {
    if (this.frame) return
    this.frame = requestAnimationFrame(() => {
      this.frame = 0
      this.draw()
    })
  }

  private draw() {
    if (!this.pipeline || !this.bindGroup) return
    this.uniforms[0] = this.canvas.width
    this.uniforms[1] = this.canvas.height
    this.device.queue.writeBuffer(this.uniformBuffer, 0, this.uniforms)

    const encoder = this.device.createCommandEncoder()
    const pass = encoder.beginRenderPass({
      colorAttachments: [
        { view: this.context.getCurrentTexture().createView(), loadOp: 'clear', storeOp: 'store' },
      ],
    })
    pass.setPipeline(this.pipeline)
    pass.setBindGroup(0, this.bindGroup)
    pass.draw(3)
    pass.end()
    this.device.queue.submit([encoder.finish()])
  }
}

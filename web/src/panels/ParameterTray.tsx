import { Slider } from '@/components/ui/slider'
import type { Parameter } from '@/compiler/client'
import { currentValue, usePlayground } from '@/store'

const DEGREES_PER_RADIAN = 180 / Math.PI

/** How a parameter is shown: angles are stored in radians but read better in degrees. */
function display(parameter: Parameter) {
  switch (parameter.kind) {
    case 'length':
      return { scale: 1, unit: 'mm', step: 0.1 }
    case 'angle':
      return { scale: DEGREES_PER_RADIAN, unit: '°', step: 1 }
    case 'number':
      return { scale: 1, unit: '', step: Number.isInteger(parameter.defaultValue) ? 1 : 0.01 }
  }
}

function ParameterSlider({ parameter }: { parameter: Parameter }) {
  const value = usePlayground((state) => currentValue(parameter, state.values))
  const setValue = usePlayground((state) => state.setValue)
  const { scale, unit, step } = display(parameter)
  const shown = value * scale

  return (
    <label className="grid gap-2">
      <span className="flex items-baseline justify-between gap-4 text-sm">
        <span className="font-medium">{parameter.name}</span>
        <span className="font-mono text-xs text-muted-foreground tabular-nums">
          {Number(shown.toFixed(2))}
          {unit}
        </span>
      </span>
      <Slider
        aria-label={parameter.name}
        min={parameter.low * scale}
        max={parameter.high * scale}
        step={step}
        value={[shown]}
        onValueChange={(next) => {
          const [first] = Array.isArray(next) ? next : [next]
          setValue(parameter.name, first / scale)
        }}
      />
    </label>
  )
}

export function ParameterTray() {
  const parameters = usePlayground((state) => state.parameters)
  if (parameters.length === 0) return null

  return (
    <section aria-label="Parameters" className="glass grid w-44 gap-3 rounded-3xl p-4 sm:w-60 sm:gap-4 sm:p-5">
      <h2 className="font-mono text-xs text-muted-foreground">// parameters</h2>
      {parameters.map((parameter) => (
        <ParameterSlider key={parameter.name} parameter={parameter} />
      ))}
    </section>
  )
}

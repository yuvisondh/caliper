/** How many `param` values the shader has room for. */
export const MAX_PARAMETERS = 16

/** Size of the uniform block below, in 32-bit floats. */
export const UNIFORM_FLOATS = 20 + MAX_PARAMETERS * 4

/**
 * Wraps a compiled `caliper_sdf` function in a complete ray-marching shader.
 *
 * Lengths are in millimetres. The camera vectors are computed on the CPU so the
 * shader only has to build one ray per pixel.
 */
export function viewportShader(sdf: string): string {
  return /* wgsl */ `
struct Uniforms {
  resolution: vec2f,
  dark: f32,
  padding: f32,
  eye: vec3f,
  focal: f32,
  right: vec3f,
  up: vec3f,
  forward: vec3f,
  params: array<vec4f, ${MAX_PARAMETERS}>,
}

@group(0) @binding(0) var<uniform> u: Uniforms;

fn caliper_param(index: u32) -> f32 {
  return u.params[index].x;
}

${sdf}

const MAX_STEPS = 192;
const FAR = 4000.0;

// Surface direction from four extra samples arranged as a tetrahedron.
fn surface_normal(p: vec3f, epsilon: f32) -> vec3f {
  let k = vec2f(1.0, -1.0);
  return normalize(
    k.xyy * caliper_sdf(p + k.xyy * epsilon) +
    k.yyx * caliper_sdf(p + k.yyx * epsilon) +
    k.yxy * caliper_sdf(p + k.yxy * epsilon) +
    k.xxx * caliper_sdf(p + k.xxx * epsilon));
}

// How enclosed a point is by nearby surface: 1 in the open, lower in creases.
fn occlusion(p: vec3f, n: vec3f) -> f32 {
  var shade = 0.0;
  var weight = 1.0;
  for (var i = 1; i <= 5; i++) {
    let reach = f32(i) * 1.6;
    shade += weight * (reach - caliper_sdf(p + n * reach));
    weight *= 0.55;
  }
  return clamp(1.0 - shade * 0.12, 0.0, 1.0);
}

fn backdrop(direction: vec3f) -> vec3f {
  let height = direction.z * 0.5 + 0.5;
  let light = mix(vec3f(0.957, 0.961, 0.969), vec3f(0.80, 0.87, 0.97), height);
  let night = mix(vec3f(0.055, 0.063, 0.082), vec3f(0.11, 0.13, 0.19), height);
  return mix(light, night, u.dark);
}

@vertex
fn vertex(@builtin(vertex_index) index: u32) -> @builtin(position) vec4f {
  // One triangle that covers the whole screen.
  let corners = array(vec2f(-1.0, -1.0), vec2f(3.0, -1.0), vec2f(-1.0, 3.0));
  return vec4f(corners[index], 0.0, 1.0);
}

@fragment
fn fragment(@builtin(position) position: vec4f) -> @location(0) vec4f {
  let centred = (position.xy * 2.0 - u.resolution) / u.resolution.y;
  let direction = normalize(u.forward * u.focal + u.right * centred.x - u.up * centred.y);

  var distance = 0.0;
  var hit = false;
  for (var i = 0; i < MAX_STEPS; i++) {
    let gap = caliper_sdf(u.eye + direction * distance);
    // The tolerance grows with distance, matching the size of a pixel out there.
    if (gap < 0.0006 * distance) {
      hit = true;
      break;
    }
    distance += gap * 0.9;
    if (distance > FAR) { break; }
  }

  if (!hit) {
    return vec4f(backdrop(direction), 1.0);
  }

  {
    let p = u.eye + direction * distance;
    let n = surface_normal(p, max(0.02, 0.0008 * distance));

    let key = normalize(vec3f(0.5, -0.6, 0.9));
    let fill = normalize(vec3f(-0.7, 0.3, 0.4));
    let lit = max(dot(n, key), 0.0) * 0.75 + max(dot(n, fill), 0.0) * 0.2;
    let sky = 0.32 + 0.18 * n.z;
    let rim = pow(1.0 - max(dot(n, -direction), 0.0), 3.0) * 0.25;
    let highlight = pow(max(dot(n, normalize(key - direction)), 0.0), 48.0) * 0.25;

    let clay = mix(vec3f(0.74, 0.78, 0.86), vec3f(0.40, 0.45, 0.55), u.dark);
    let colour = clay * (lit + sky) * occlusion(p, n) + rim + highlight;

    // Lighting is computed in linear light; encode it for display (approximate sRGB).
    return vec4f(pow(clamp(colour, vec3f(0.0), vec3f(1.0)), vec3f(1.0 / 2.2)), 1.0);
  }
}
`
}

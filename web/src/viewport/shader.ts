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
const KEY_LIGHT = vec3f(0.4196, -0.5035, 0.7553);
const FILL_LIGHT = vec3f(-0.8137, 0.3487, 0.4650);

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

// How much of the key light reaches a point: 1 in full light, 0 in full shadow. The
// closer a ray passes to the shape relative to how far it has travelled, the darker
// the result, which gives shadows a soft edge.
fn key_light_reaching(p: vec3f) -> f32 {
  var light = 1.0;
  var travelled = 0.5;
  for (var i = 0; i < 40; i++) {
    let gap = caliper_sdf(p + KEY_LIGHT * travelled);
    light = min(light, 10.0 * gap / travelled);
    if (light <= 0.0 || travelled > 400.0) { break; }
    travelled += clamp(gap, 0.5, 20.0);
  }
  return clamp(light, 0.0, 1.0);
}

fn backdrop(direction: vec3f) -> vec3f {
  let height = direction.z * 0.5 + 0.5;
  let light = mix(vec3f(0.957, 0.961, 0.969), vec3f(0.80, 0.87, 0.97), height);
  let night = mix(vec3f(0.055, 0.063, 0.082), vec3f(0.11, 0.13, 0.19), height);
  return mix(light, night, u.dark);
}

// Small plus signs every 10 mm across the floor, like the marks on a cutting mat. They
// give a sense of scale. Returns how strongly a floor point is covered by a mark.
fn floor_marks(p: vec2f, floor_distance: f32) -> f32 {
  let spacing = 10.0;
  let arm = 1.1;
  // The size of one pixel on the floor here. Marks are never drawn thinner than that,
  // and fade out once they would be too small to read.
  let pixel = floor_distance * 2.0 / (u.resolution.y * u.focal);
  let thickness = max(0.1, pixel * 0.75);

  let offset = abs(fract(p / spacing + 0.5) - 0.5) * spacing;
  let across = step(offset.x, arm) * (1.0 - smoothstep(thickness, thickness * 2.0, offset.y));
  let along = step(offset.y, arm) * (1.0 - smoothstep(thickness, thickness * 2.0, offset.x));
  // Keep the marks to a mat around the origin so they frame the part, not the horizon.
  let on_mat = 1.0 - smoothstep(70.0, 190.0, length(p));
  return max(across, along) * on_mat * (1.0 - smoothstep(0.3, 0.9, pixel));
}

// The backdrop, darkened where the shape would cast a shadow on the plane z = 0. The
// plane itself is never drawn, so it reads as a studio floor without hiding anything.
fn surroundings(direction: vec3f) -> vec3f {
  let base = backdrop(direction);
  if (u.eye.z <= 0.0 || direction.z >= -0.0001) { return base; }

  let floor_distance = -u.eye.z / direction.z;
  if (floor_distance > FAR) { return base; }

  let p = u.eye + direction * floor_distance;
  let contact = clamp(caliper_sdf(p) / 12.0, 0.0, 1.0);
  let shaded = base * mix(0.74, 1.0, key_light_reaching(p)) * mix(0.82, 1.0, contact);

  let ink = mix(vec3f(0.30, 0.34, 0.42), vec3f(0.80, 0.85, 0.95), u.dark);
  return mix(shaded, ink, floor_marks(p.xy, floor_distance) * 0.22);
}

// The colour of the shape's surface at p, encoded for display.
fn surface(p: vec3f, direction: vec3f, pixel: f32) -> vec3f {
  let n = surface_normal(p, max(0.02, pixel));

  let lit = max(dot(n, KEY_LIGHT), 0.0) * 0.85 + max(dot(n, FILL_LIGHT), 0.0) * 0.15;
  let sky = 0.24 + 0.14 * n.z;
  let rim = pow(1.0 - max(dot(n, -direction), 0.0), 3.0) * 0.2;
  let highlight = pow(max(dot(n, normalize(KEY_LIGHT - direction)), 0.0), 48.0) * 0.2;

  let clay = mix(vec3f(0.80, 0.83, 0.90), vec3f(0.45, 0.50, 0.60), u.dark);
  let colour = clay * (lit + sky) * occlusion(p, n) + rim + highlight;

  // Lighting is computed in linear light; encode it for display (approximate sRGB).
  return pow(clamp(colour, vec3f(0.0), vec3f(1.0)), vec3f(1.0 / 2.2));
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
  // The width of one pixel at distance 1 along the ray.
  let pixel_angle = 2.0 / (u.resolution.y * u.focal);

  var distance = 0.0;
  var hit = false;
  // The closest the ray came to the surface, in pixel widths, and where. A ray that
  // misses by less than a pixel is on the shape's outline.
  var closest = 1.0;
  var closest_distance = 0.0;

  for (var i = 0; i < MAX_STEPS; i++) {
    let gap = caliper_sdf(u.eye + direction * distance);
    let pixel = pixel_angle * distance;
    if (gap < 0.5 * pixel) {
      hit = true;
      break;
    }
    if (gap < closest * pixel) {
      closest = gap / pixel;
      closest_distance = distance;
    }
    distance += gap * 0.9;
    if (distance > FAR) { break; }
  }

  var colour: vec3f;
  if (hit) {
    colour = surface(u.eye + direction * distance, direction, pixel_angle * distance);
  } else {
    colour = surroundings(direction);
    if (closest < 1.0) {
      // Blend the outline into what is behind it instead of leaving a hard stair-step.
      let edge = surface(u.eye + direction * closest_distance, direction,
                         pixel_angle * closest_distance);
      colour = mix(edge, colour, smoothstep(0.5, 1.0, closest));
    }
  }

  // A little noise hides the bands an 8-bit display would show in the soft gradients.
  let noise = fract(sin(dot(position.xy, vec2f(12.9898, 78.233))) * 43758.5453) - 0.5;
  return vec4f(colour + noise / 255.0, 1.0);
}
`
}

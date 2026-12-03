# GreenBlox Native Engine

The first native rendering prototype for GreenBLOX. It uses a renderer and
camera written for this project and calls the Windows Direct3D 11 API directly;
it does not use a third-party game engine.

## Build and run

On Windows, install Visual Studio Build Tools with the **Desktop development
with C++** workload and a Windows 10/11 SDK, then run `build.cmd`.

The executable appears in `build\GreenBloxNativeEngine.exe`. Use WASD to move,
Q/E to move vertically, hold the right mouse button to look around, and hold
Shift to move faster in free-camera mode. Press P to toggle between the free
camera and player modes. Press F3 to toggle collision diagnostics for dynamic
bodies and imported-model compound colliders: green wireframes show collision
shapes, red spheres show dynamic contact points, blue bars show contact normals,
and yellow spheres mark centers of mass.
In player mode, use WASD or the arrow keys to move,
Space to jump, Shift to sprint, hold the right mouse button to look around the
follow camera, and use the mouse wheel to zoom from third-person to first-person
view. Press R to respawn at the current checkpoint. Ground movement, air
steering, jump buffering, coyote time, sprinting, ice friction, and first-person
facing follow the web gameplay controller. Terrain collision follows the
rendered heightfield triangles, corrects transformed height-axis offsets,
validates world-to-heightfield samples, adapts horizontal movement samples to
terrain cell spacing to avoid skipping narrow ridges, and blocks slopes steeper
than a 3.5:1 grade. Falling below `environment.voidLevel` (default -30)
respawns at the current checkpoint. The
`GREENBLOX_NATIVE_PHYSICS_DIAGNOSTICS=1` environment variable adds the player
position, grounded state, and sampled Terrain height to the window title while
in player mode. In Studio, enable **Seat** on an anchored cube's Mesh properties
to make it sit players automatically when they land on top; press Space to stand
and jump off. Seat surfaces must be collidable and upright, and may be rotated
around the vertical axis.
Direct launches and Launcher game windows render the HUD inside the Native
Engine with Direct2D in the same frame as the Direct3D scene. The desktop
Launcher embeds the game in a borderless window aligned to its client area;
the HUD is not a separate Electron overlay. The built-in HUD provides the
pause menu, player list, chat, respawn, and native graphics settings. Some
menu pages depend on features not yet available in the native runtime and show
an explanatory message. Native graphics settings persist per Windows user in
`%LOCALAPPDATA%\GreenBlox\NativeEngineSettings.cfg`, not in the Studio project.
The pause menu can reset gameplay progress and collected coins to the initial
spawn. In multiplayer, press `/` to open chat and Escape to toggle the menu. Setting
`GREENBLOX_NATIVE_HUD_OVERLAY=1` opts into the legacy Electron HUD instead.
Player names use the web-style outlined labels and are hidden behind visible opaque
world geometry, including non-collidable parts. Up to three recent chat messages appear
as stacked light-gray rounded bubbles without tails; your own bubble is shown
immediately while the message is sent.
The camera frames imported scenes to the viewport, smoothly follows the player,
maintains clearance around world geometry, and retracts immediately when
obstructed before easing back out. Water-material
parts do not block the player; immersion damps
horizontal movement, slows falling, and holding Space applies the web game's
swim impulse. The global water level is also passed from game settings. Gameplay simulation
and rendering continue while the native window is inactive, so the world keeps
running when focus moves to another app. Minimized windows still wait for
messages, avoiding unnecessary CPU and GPU work until restored. Trigger volumes
use their transformed world bounds, so scaled and parented coins activate in
line with their visible placement. Avatar idle and jump pose transitions use
time-based blending to remain consistent across render frame rates.
Opaque built-in shape batches and repeated GLB instances cull conservative
instance bounds outside the camera frustum. Imported custom geometry and
Terrain are grouped into 256-unit spatial chunks and culled by geometry bounds
against the camera and shadow frusta; transparent Terrain is also camera-culled.
Dynamic and animated built-in instances and other transparent parts retain
their existing render paths. The window title reports the visible and total
cullable static instance counts.
The player uses the web game's blocky R6 proportions with
head, torso, shirt, face, colored limbs, and walk/idle/jump poses. The six body
colors and shirt color are copied from the active player's appearance when
launched from the desktop Launcher. Press Ctrl+O to open a Studio project JSON
file containing
`sceneData.rootEntities`; the FPS, loaded part and light counts, nested entity
count, number of shape batches, Terrain collision count, and current control
mode and gameplay statistics are shown in the window title. The renderer is built with MSVC
optimizations, and parts are grouped into instanced shape batches to avoid
issuing one draw call per part. You can also pass a project file as the first
command-line argument. GLB models repeated at least four times share cached GPU
geometry and are rendered with per-instance transforms and material values.
The R6 avatar is split into a declarative definition (body proportions, color
slots, collision dimensions, and attachment points), an avatar controller
(walk/idle/jump pose layered on the existing physics controller), and a
render-instance builder (transforms, normals, and appearance colors). The
physics movement and collision implementation remains in `game_physics.h`.
When launched from the desktop Launcher, the engine also accepts
`environment.playerEquipment` version 1 (`{ version: 1, items: [{ id, type, data }] }`).
It applies clothing colors, draws procedural catalog items, and loads
self-contained GLB/glTF accessories (including multiple embedded base-color
material textures) on the configured head, torso, arm, or leg attachment.
Individual malformed or unsupported items are skipped with a diagnostic;
external glTF resources remain unsupported, and equipment does not modify
avatar collision. Embedded model data is limited to 64 MiB total per launch.
The window title reports CPU EMA timings and asynchronous GPU timestamp EMA
timings for shadow, scene, MSAA/depth resolve, half-resolution bloom, and
full-resolution composite passes, plus the active dimensions for each output
resolution. GPU query results are read from a small delayed ring to avoid
stalling the render thread; samples from a previous window resolution are
discarded after resize. The CPU `Present` timing remains separate and can
include VSync waiting.

`examples\sample-studio-project.json` is a small importable example.
Run `test.cmd` to build the renderer and run the JSON parser, player/dynamic
physics, avatar definition/controller/rendering and capsule floor/wall/step
collisions, render culling, imported-model collision, GLB parser and color,
Luau runtime, and Studio-import smoke tests.
Test executables and their intermediate object files are created in a unique
temporary directory and removed after the run.
Set `GREENBLOX_NATIVE_SMOKE_VISUAL_HOLD_SECONDS` (1-120) to keep the imported
smoke scene open after its checks for manual visual inspection.

The desktop Launcher opens Studio projects directly in this engine. Native
sessions join the existing multiplayer room and the overlay shares the session
roster, chat, and voice signaling with the web client. The packaged Launcher
includes the native executable and passes the configured Studio API address so
remote model and texture assets can be downloaded. Remote avatars buffer recent
network snapshots and adapt their playback delay to arrival jitter, smoothly
interpolate position and facing, blend into a walk cycle from observed
movement, and snap large teleports instead of sliding across the scene.
Dynamic rigid bodies share one simulation owner per session: the owner sends
validated body snapshots, and another player takes over when they intentionally
push a body. Other clients render and collide against the replicated state
without running a competing simulation. Up to 256 dynamic bodies are synced per
world, and ownership moves to a remaining player if its owner disconnects.

Desktop Studio provides a `Native Editor` ribbon button. It hosts the Direct3D
child window in the viewport, follows viewport bounds and visibility, and
reloads debounced ECS scene changes without resetting the editor camera or
running project scripts. Mouse and keyboard input from the native child is
forwarded to Studio's editor controls, and Studio camera changes are sent back
to the native renderer. The native process is stopped when Studio closes. This
is separate from the Launcher `Native Engine` action, which positions a
player-mode borderless owned window over the Launcher client area and overlays
the React HUD. Browser Studio continues to use WebGL.

The embedded launch mode is intended for the Electron host:
`--embedded-parent=<HWND>` supplies the host window. Game mode also passes
`--embedded-overlay`, which creates a borderless owned window; Studio Editor
omits that flag and keeps a child window in its viewport. Newline-terminated
`B x y width height visible` commands use screen-pixel coordinates for the
game overlay and host-client coordinates for Studio. `--studio-edit` enables
editor behavior. Newline-terminated
`L sequence path`, `C x y z yaw pitch`, `S hex-entity-id`, `G tool`, and `Q`
commands on stdin resize, reload the scene, synchronize the camera and
selection/tool, or close the native window. In game mode the same input pipe
also carries HUD commands; the reader routes viewport-bound updates separately
and sends game actions to the native HUD command handler. `GB_INPUT` and `GB_KEY`
stdout records forward native-window input to the Studio editor;
`GB_LOAD_OK` / `GB_LOAD_ERROR` report scene reload results. The native viewport
draws a selection outline and screen-scaled move, rotate, and scale gizmos;
gizmo interaction is handled by Studio's synchronized ECS editor controls.

Studio project entities can opt into native obby events with a
`GameplayTrigger` component whose `kind` is `coin`, `kill`, `checkpoint`, or
`win`; checkpoints may also specify a non-negative integer `stage`. Add a
`RigidBody` with `isTrigger: true` (or `collisionLayer: "Trigger"`) for the
trigger volume. Coins rotate and bob like the web game, are collected once, and
are hidden; their dynamic instance buffers update independently of the static
world batches. Hazards respawn the player at the latest checkpoint,
checkpoints advance the stage, and finish triggers record a win. The sample
project includes each event type.

Enabled `RigidBody` components with `mass > 0` activate first-stage native
simulation for opaque, unrotated, root-level parts. Imported models use a
world-aligned box proxy for dynamic simulation. Static GLB models with authored
`COL_` or `UCX_` nodes retain their compound collision boxes. Other static OBJ
and GLB models use their transformed render triangles for dynamic-body
collisions, accelerated by the mesh BVH; the player controller retains the
voxelized compound-box proxy. Bodies
respond to gravity, friction, restitution (`bounciness`), initial `velocity`
and `angularVelocity`, using the native C rigid-body solver with adaptive
substeps. It integrates orientation, detects oriented-box contacts with SAT,
and resolves contact manifolds with iterative normal and friction impulses.
Dynamic Sphere parts use true ball colliders with spherical inertia and
radius-based player-contact bounds rather than box proxies; non-uniform sphere
scales use the largest half-extent as the collision radius.
The shared collision broadphase uses a spatial grid for ordinary colliders and
an AABB hierarchy for oversized colliders, avoiding per-query scans of distant
large objects.
Static Terrain uses a dedicated heightfield collider; its contact query covers
the body's swept bounds, with angular-motion padding, before testing terrain
triangles. Static triangle meshes build a per-mesh BVH; rigid-body contact
queries and raycasts traverse overlapping nodes instead of scanning every
triangle. Static Wedges and generated capsule, cylinder, and cone colliders use
static triangle meshes. Dynamic Wedges use a convex triangular-prism collider
with center-of-mass-aware transforms and SAT contacts against boxes, wedges,
balls, Terrain, and static triangle meshes. F3 displays their actual wedge
colliders and marks the center of mass separately from the geometric origin.
Positional correction improves contact stability. Off-center
contacts create angular motion, and bodies tip when their center of mass moves
beyond a support edge. There is no hard angular-speed cap; spin receives light
air damping and surface friction damps contact motion.
Gameplay trigger bounds follow their
dynamic body. Dynamic bodies exchange linear and angular impulses on contact,
and the kinematic player can push them horizontally, stand on them, and inherit
their frame displacement when carried (including velocity when jumping).
fast motion increases solver substeps and refreshes contacts between them, up to
a fixed safety limit. The dynamic-body wrapper also segments steps at swept
time-of-impact events for spheres and axis-aligned boxes against static boxes
and Terrain heightfields, for dynamic-body pairs, and for dynamic spheres
against static spheres. Terrain
contacts receive a final penetration correction for thin bodies. Rotated boxes,
Wedges, meshes, and other unsupported collider combinations continue through
the adaptive substep solver; CCD is not yet a general solution for arbitrary
shapes or rotation. Player interaction remains kinematic and one-way, not
two-way rigid-body coupling.
Transparent parts and `RigidBody` components explicitly marked as triggers are
not simulated.

Studio `Script` and `LocalScript` entries are compiled and run once when a
project loads, then share a persistent Luau VM for
`game:GetService("RunService").Heartbeat:Connect(function(dt) ... end)`.
Heartbeat callbacks receive the fixed 1/60-second simulation step; catch-up is
limited to four steps per rendered frame. Each callback has bounded instruction
and execution-time budgets, and an error disconnects only that callback.
The embedded Luau VM provides `print`, `warn`, `Vector3.new` and arithmetic,
magnitude, unit, dot, cross, and lerp operations, `Color3.new`/`Color3.fromRGB`,
`game:GetService("Workspace")`,
`workspace:FindFirstChild(name)`, and `Instance.new("Part")`. Parts assigned to
`workspace` are added to the rendered scene and collision world; their position,
size, `RotationY` (degrees), color, and parent changes are synchronized during
Heartbeat.
`Instance:Destroy()` recursively destroys parented created Parts, clears their
Parent, removes them from the scene, and rejects later property assignments.
The player is carried by translated and Y-rotating Luau-driven collidable parts;
jumping inherits the support's linear and tangential velocity.
For example, a Heartbeat script can animate a platform with:

```lua
local platform = Instance.new("Part")
platform.Size = Vector3.new(10, 1, 10)
platform.Position = Vector3.new(0, 5, 0)
platform.Parent = workspace

local elapsed = 0
game:GetService("RunService").Heartbeat:Connect(function(dt)
    elapsed += dt
    platform.Position = Vector3.new(math.sin(elapsed) * 4, 5, 0)
    platform.RotationY = elapsed * 45
end)
```

`RemoteEvent:FireAllClients` is a logging-only stub. Startup scripts have a
500 ms execution limit each, and the project VM has a 32 MiB memory limit and
no `os`, `debug`, or filesystem access. `ModuleScript` entries are not run
automatically; `require(moduleScript)` runs them on demand, caches their single
return value, and reports cyclic dependencies. Each script receives a `script`
instance with its parent and sibling scripts; `luaScripts` entries may specify
a slash-separated `path` such as `ReplicatedStorage/Shared` to define that
hierarchy. Service folders in the hierarchy are available through
`game:GetService`. Heartbeat is capped at 64 callbacks by default, each with a
50,000-instruction and 5 ms budget.
Disconnected slots are reused, and stale connection handles cannot disconnect
a newer callback. Run, error, skipped, Heartbeat, and Lua-created part counts
appear in the window title, and script output/errors go to the debugger output.
Existing Studio Instances are not editable from Luau, and multiplayer runtime
is unavailable.
The embedded Luau sources are from the user-provided Luau distribution and
retain their MIT and underlying Lua license texts in
`third_party\luau\LICENSE.txt` and `third_party\luau\lua_LICENSE.txt`.

## Current scope

This is an early renderer prototype: it opens a native Direct3D 11 device,
draws lit blocks, spheres, capsules, cylinders, cones, wedges, and planes, and
renders Studio terrain heightfields with per-sample colors. Opaque terrain
tiles are combined into draw batches; translucent terrain and parts use alpha
blending, far-to-near sorting, and depth testing without writing transparent
pixels into the depth buffer. Terrain resolution is limited to 257 × 257
samples per tile and 2,000,000 vertices per world. It handles window resizing
and uses 4x MSAA where supported (falling back to 2x or no multisampling) to
smooth geometry edges. Terrain vertex positions and height samples use the same
unit scale as the web renderer and its part transform. A configured global
water level renders a translucent animated water surface, with its level and
color imported from the game settings. Studio environment settings for sky,
ambient color, sun color, sun direction, time of day, latitude, light
intensities, exposure, ACES tone mapping, and distance fog are imported into
the renderer, including an
equirectangular image from
`environment.skyboxUrl`. Hex colors and downloaded color maps are
converted between sRGB and linear space to avoid clipped, over-bright output.
Ambient lighting blends between the configured sky and ground colors according
to the surface normal.
Studio material presets and per-part roughness, metalness, and emissive values
affect the native shader. Direct sun and Workspace lights use a GGX microfacet
BRDF, with energy-conserving diffuse/specular separation; this remains a
lightweight approximation, not full Three.js PBR. A roughness-aware hemispheric
environment-specular term adds view-dependent highlights to smooth materials
while keeping rough surfaces diffuse.
The scene is rendered in a linear HDR target and composited to the window with
exposure, optional ACES tone mapping, depth-aware screen-space occlusion, and
a soft-knee thresholded bloom pass. `environment.enableBloom` and
`environment.enableSSAO` enable their respective effects;
`environment.bloomThreshold`, `environment.bloomIntensity`, and
`environment.ssaoIntensity` tune them. Emissive materials and maps can
contribute up to eight local point lights, in addition to the eight Workspace
lights; emissive values above display white remain HDR and feed bloom.
For multisampled scenes, AO depth resolves to the nearest covered sample rather
than averaging foreground and background depth at silhouettes, avoiding false
occlusion fringes along geometry edges.
Water-material parts use the web game's animated world-space shimmer, physical
roughness, and 0.84 base opacity (multiplied by the part's saved transparency).
Workspace point, spot, and directional lights are imported from Studio Light
components (up to eight enabled lights per world). Their color and intensity
affect diffuse and specular lighting; point and spot lights also use range, and
spot lights follow the entity's rotation with a smooth cone transition. The sun can cast a 1024 × 1024
depth-map shadow over a camera-following
120 × 120 unit region. A weighted 3 × 3 comparison-sampler filter softens its
edges; the map is texel-snapped and refreshed when the camera moves or the
world changes. The player also casts a shadow in player mode. Up to the first
two enabled Workspace point/spot lights cast local shadows: spot lights use one
512 × 512 perspective map, while point lights use six 512 × 512 cube faces.
Additional local lights and emissive-material lights remain unshadowed;
translucent parts do not cast shadows.
Optional `environment.volumetricLighting: true` adds six jittered samples of
shadowed sun and local point/spot-light scattering along camera rays to visible
surfaces and the sky when distance fog is enabled. It also works over a flat
sky-color background without a skybox texture.
`environment.volumetricIntensity` controls its energy and
`environment.volumetricAnisotropy` adjusts forward/back scattering. It is
disabled by default and adds GPU cost.
Enabled Studio `ParticleEmitter` components are imported as billboard particles.
The native renderer supports box, sphere, and cone emitters, start/end colors,
start/end size, spread angle, speed, lifetime variation, rate, gravity, drag,
deterministic `seed`, alpha/additive blending, emissive intensity, and active
state. Emitters follow their attached part while existing particles continue
along their world-space trajectories. `maxParticles` can lower the per-emitter
budget; native scenes are limited to 32 emitters and 300 live particles per
emitter.
Terrain vertex normals are accumulated from the same indexed triangles as the
web mesh, so smooth lighting follows the rendered facets rather than a separate
height-gradient approximation. Coincident tile-edge normals are averaged in
world space, including across material batches, to avoid lighting seams. The
automatic Terrain spawn prefers an interior sample with a walkable surface
normal and falls back to the tile center when no safe interior exists.
Custom Studio models in OBJ, STL, PLY, standalone glTF 2.0, and GLB 2.0 formats are
downloaded from the local model API and normalized to their imported bounds.
OBJ faces are triangulated and use generated flat normals. Binary and ASCII STL
triangles use generated flat normals; STL does not carry UVs or imported
material textures. ASCII and binary little-endian PLY imports triangulate polygon
faces and preserve supported vertex normals, UVs, and colors, generating smooth
normals when absent. PLY texture maps and other encodings are unsupported. GLB
and standalone glTF imports traverse the active scene (or
scene 0), apply hierarchical node transforms, and preserve triangle indices,
normals, and UVs. Geometry is downloaded and parsed once per asset URL per
project load. GLB nodes named with the `COL_` or `UCX_` prefix are excluded
from rendering and converted to compound collision boxes; child nodes inherit
the collision-only designation. When no authored collision nodes exist, the
visible OBJ/GLB/STL/PLY triangle surface is voxelized into merged collision boxes, like
the web engine's model collider. The decomposition preserves open passages and
exterior-connected hollows within its resolution and box budget, and fills
enclosed solid volumes; if geometry exceeds safety limits, the model's
normalized bounds remain the fallback. Imported model
render transforms use the same normalized local bounds as their collision
boxes. Repeated GLB models (four or more
instances) share cached GPU geometry and are rendered with per-instance
transforms and material values.
Set `GREENBLOX_NATIVE_MODEL_TEST_GLB` to a local GLB path before running
`test.cmd` to report collider count, sampled mesh-surface coverage, and
collision-volume occupancy for that asset. The test fails if any sampled point
on an automatically decomposed mesh surface is not covered by its colliders.
Model import failures include the owning Studio entity name/ID and asset URL;
GLB parser errors also identify the failing node and mesh when available.
Models use the Studio tint/material values. Non-instanced imported models with
matching roughness, metalness, and emissive settings share a combined GPU
geometry buffer and draw call. The importer is limited to 64 MiB per file, 500,000
output vertices, and 4,096 compound collision boxes. Standalone glTF supports a
single buffer embedded as a base64 data URI; external `.bin` buffers, sparse
accessors, and non-triangle primitives are not supported. GLB
`baseColorFactor` and `COLOR_0` vertex colors are preserved. Embedded PNG/JPEG
base-color images stored in GLB bufferViews or glTF data URIs are uploaded and
bound per primitive, including models with multiple base-color textures.
Models with multiple base-color bindings are limited to 16,384 material sections.
External image URIs and external `.bin` buffers are not supported. OBJ material
libraries are unsupported. Studio
base-color `textureUrl` entries download PNG/JPEG/WebP
images through `/api/textures/{id}` and apply imported OBJ/GLB UVs or generated
primitive UVs to solid parts and Terrain; Terrain retains its saved per-vertex
tint.
Supported texture formats generate hardware mipmaps and use 8x anisotropic
filtering to reduce distant texture shimmer; unsupported formats retain a
single-level texture fallback. The loaded equirectangular skybox also supplies
roughness-filtered reflections for smooth surfaces.
Images larger than 8192 pixels on either axis or 16 megapixels are downscaled
before GPU upload. Missing or invalid image assets are skipped with a diagnostic
instead of aborting the world load.
`textureTiling`, `textureOffset`, and `textureTint` are carried from the game
world into native material instances. Texture transforms apply consistently to
color, normal, roughness, metalness, and emissive maps; a color map is tinted by
the explicit texture tint when provided, otherwise by the part color.
The window title reports EMA CPU milliseconds for camera/player update, Luau,
dynamic-body update, render submission, and `Present`; `Present` includes the
VSync wait and is not a GPU execution-time measurement.
`normalMapUrl` is imported for solid and transparent parts, Terrain, and
OBJ/glTF/GLB models. Normal, roughness, and metalness maps are sampled on
transparent surfaces as well as opaque ones; base-color texture alpha and part
transparency are blended together. The renderer generates tangent frames from
each mesh's UVs and samples normal maps as linear data before applying the
tangent-space normals in its lighting shader; mirrored transforms preserve the
tangent-frame handedness. Singular
part transforms are rejected rather than producing undefined normals and
lighting artifacts. `roughnessMapUrl` and `metalnessMapUrl` (green channel) are sampled as
linear data, while `emissiveMapUrl` is sampled as sRGB and modulates the
material's emissive color and intensity.
Terrain without an image map uses subtle procedural surface variation.
FBX imports remain unavailable in the native renderer. Model URLs must use
`/api/models/{id}.obj`, `/api/models/{id}.stl`, `/api/models/{id}.ply`,
`/api/models/{id}.gltf`, or
`/api/models/{id}.glb`; Studio listens on port 3001 by default, configurable
via the `GREENBLOX_STUDIO_PORT` environment variable.
Parented Workspace transforms are composed recursively, including position,
rotation, and scale; cyclic hierarchies and missing parent references are
reported as import errors.
The player controller uses the web renderer's camera-relative forward and
screen-right directions, movement response, and ice surface behavior, plus
gravity, jumping, sprinting, buffered jumps, coyote time, and collision against
static and dynamic parts and transformed Terrain heightfields. Terrain contact
follows the heightfield triangles, including tilted height axes and cell-aware
horizontal movement sampling; wedge
colliders follow their sloped top, and grounded players can step onto low
platforms or recover from embedded spawns.
Sphere and capsule parts use rounded player-capsule collision tests. Rotated
blocks use oriented-box collision when their world transform is orthogonal;
sheared transforms and wedge collisions still use approximate bounds.
Angular rigid-body dynamics, the web avatar's full animation rig, multiplayer,
and scripted gameplay mutations beyond the documented Luau Part API are not
implemented.
The native material pipeline remains an approximation rather than full Three.js
PBR. The native engine does not replace the Launcher.

/*
 * rbxphys — rigid-body physics in the spirit of Roblox. Pure C99, no dependencies.
 *
 *  - units: studs, seconds, radians.  Gravity 196.2 studs/s^2.
 *  - fixed internal step (240 Hz by default) driven by an accumulator.
 *  - shapes: oriented box, ball, and convex triangular-prism wedge.
 *    Anchored (static) and dynamic parts.
 *  - mass = density * volume (default density 0.7), friction 0.3, elasticity 0.5,
 *    friction/elasticity of a touching pair are combined with weights (like Roblox).
 *  - soft-step solver (substeps + relax, as in Box2D v3) with warm starting, speculative contacts,
 *    SAT + face clipping for box-box manifolds, island sleeping, raycasts.
 *
 * Matrices handed to the renderer are row-major, row-vector convention
 * (DirectXMath / XMFLOAT4X4, HLSL mul(v, M)).
 */
#ifndef RBXPHYS_H
#define RBXPHYS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { float x, y, z; } rp_vec3;
typedef struct { float x, y, z, w; } rp_quat;

typedef struct rp_world rp_world;
typedef int rp_body_id;               /* index handle, RP_INVALID_BODY = none */
#define RP_INVALID_BODY (-1)

typedef enum {
    RP_BOX = 0,
    RP_BALL = 1,
    RP_HEIGHTFIELD = 2,
    RP_TRIANGLE_MESH = 3,
    RP_WEDGE = 4
} rp_shape;

/* ---------------------------------------------------------------- world */
typedef struct {
    rp_vec3 gravity;            /* default (0, -196.2, 0) */
    float   step_hz;            /* internal fixed rate, default 240 */
    int     substeps;           /* solver substeps per step (1 iteration each), default 4 */
    int     max_steps_per_update;/* anti spiral-of-death, default 12 */
    int     allow_sleep;        /* default 1 */
} rp_world_desc;

rp_world_desc rp_world_desc_default(void);
rp_world*     rp_world_create(const rp_world_desc* desc); /* desc may be NULL */
void          rp_world_destroy(rp_world* w);

/* Advance by a frame time; runs 0..N fixed steps. Forces added with
 * rp_body_add_force/torque live until the end of this call. */
void rp_world_step_fixed(rp_world* w, float dt);
void rp_world_update(rp_world* w, float frame_dt);
/* Run exactly one step of length dt (for tests / manual control). */
void rp_world_step(rp_world* w, float dt);

void  rp_world_set_gravity(rp_world* w, rp_vec3 g);
rp_vec3 rp_world_get_gravity(const rp_world* w);
int   rp_world_body_count(const rp_world* w);
int   rp_world_contact_count(const rp_world* w);   /* contacts of the last step */
float rp_world_alpha(const rp_world* w);           /* interpolation factor 0..1 */

typedef struct {
    rp_body_id body_a;
    rp_body_id body_b;
    rp_vec3 point;
    rp_vec3 normal;             /* from body_a to body_b */
    float separation;
} rp_contact_info;

/* Read a contact from the last step. Returns 0 for an invalid index or output. */
int rp_world_get_contact(const rp_world* w, int index, rp_contact_info* out);

/* ---------------------------------------------------------------- bodies */
typedef struct {
    rp_shape shape;
    rp_vec3  size;              /* box: full size (x,y,z); ball: diameter in x */
    rp_vec3  position;           /* geometric origin; wedges store COM internally */
    rp_quat  rotation;          /* identity by default */
    int      anchored;          /* static, never moves */
    int      can_collide;       /* default 1 */
    float    density;           /* default 0.7 */
    float    friction;          /* default 0.3 */
    float    elasticity;        /* default 0.5 */
    float   gravity_scale;      /* default 1; zero disables world gravity */
    float    friction_weight;   /* default 1 */
    float    elasticity_weight; /* default 1 */
    uint32_t group;             /* collision group 0..31, default 0 */
    uint32_t mask;              /* groups this body collides with, default all */
    uint32_t heightfield_resolution;
    const float* heightfield_heights;
    rp_vec3 heightfield_origin;
    rp_vec3 heightfield_axis_u;
    rp_vec3 heightfield_axis_v;
    rp_vec3 heightfield_axis_height;
    uint32_t mesh_vertex_count;
    const rp_vec3* mesh_vertices;
    uint32_t mesh_index_count;
    const uint32_t* mesh_indices;
    void*    user;
} rp_body_desc;

rp_body_desc rp_body_desc_default(void);   /* 4x1x2 plastic-like box at origin */
rp_body_id   rp_create_box (rp_world* w, rp_vec3 size, rp_vec3 position, int anchored);
rp_body_id   rp_create_ball(rp_world* w, float diameter, rp_vec3 position, int anchored);
/* Height values are scaled along axis_height; u/v span [0,1]. */
rp_body_id   rp_create_heightfield(
    rp_world* w, uint32_t resolution, const float* heights,
    rp_vec3 origin, rp_vec3 axis_u, rp_vec3 axis_v, rp_vec3 axis_height);
/* Static triangle meshes copy the supplied local vertices and triangle indices. */
rp_body_id   rp_create_triangle_mesh(
    rp_world* w, uint32_t vertex_count, const rp_vec3* vertices,
    uint32_t index_count, const uint32_t* indices,
    rp_vec3 position, rp_quat rotation);
/* Anchored wedges use the static mesh path; dynamic wedges use a convex shape. */
rp_body_id   rp_create_wedge(rp_world* w, rp_vec3 size, rp_vec3 position, int anchored);
rp_body_id   rp_body_create(rp_world* w, const rp_body_desc* desc);
void         rp_body_destroy(rp_world* w, rp_body_id id);
int          rp_body_alive(const rp_world* w, rp_body_id id);

/* getters */
rp_shape rp_body_get_shape(const rp_world* w, rp_body_id id);
rp_vec3  rp_body_get_position(const rp_world* w, rp_body_id id);
rp_quat  rp_body_get_rotation(const rp_world* w, rp_body_id id);
rp_vec3  rp_body_get_velocity(const rp_world* w, rp_body_id id);
rp_vec3  rp_body_get_angular_velocity(const rp_world* w, rp_body_id id);
rp_vec3  rp_body_get_size(const rp_world* w, rp_body_id id);
float    rp_body_get_mass(const rp_world* w, rp_body_id id);   /* 0 for anchored */
int      rp_body_get_anchored(const rp_world* w, rp_body_id id);
int      rp_body_get_can_collide(const rp_world* w, rp_body_id id);
int      rp_body_get_grounded(const rp_world* w, rp_body_id id);
float    rp_body_get_density(const rp_world* w, rp_body_id id);
float    rp_body_get_friction(const rp_world* w, rp_body_id id);
float    rp_body_get_elasticity(const rp_world* w, rp_body_id id);
float    rp_body_get_friction_weight(const rp_world* w, rp_body_id id);
float    rp_body_get_elasticity_weight(const rp_world* w, rp_body_id id);
uint32_t rp_body_get_group(const rp_world* w, rp_body_id id);
uint32_t rp_body_get_mask(const rp_world* w, rp_body_id id);
int      rp_body_is_sleeping(const rp_world* w, rp_body_id id);
void*    rp_body_get_user(const rp_world* w, rp_body_id id);

/* setters (all of them wake the body) */
void rp_body_set_position(rp_world* w, rp_body_id id, rp_vec3 p);
void rp_body_set_rotation(rp_world* w, rp_body_id id, rp_quat q);
void rp_body_set_velocity(rp_world* w, rp_body_id id, rp_vec3 v);
void rp_body_set_angular_velocity(rp_world* w, rp_body_id id, rp_vec3 v);
void rp_body_set_size(rp_world* w, rp_body_id id, rp_vec3 size);
void rp_body_set_anchored(rp_world* w, rp_body_id id, int anchored);
void rp_body_set_can_collide(rp_world* w, rp_body_id id, int can_collide);
void rp_body_set_density(rp_world* w, rp_body_id id, float density);
void rp_body_set_friction(rp_world* w, rp_body_id id, float friction);
void rp_body_set_elasticity(rp_world* w, rp_body_id id, float elasticity);
void rp_body_set_gravity_scale(rp_world* w, rp_body_id id, float gravity_scale);
void rp_body_set_friction_weight(rp_world* w, rp_body_id id, float weight);
void rp_body_set_elasticity_weight(rp_world* w, rp_body_id id, float weight);
void rp_body_set_group(rp_world* w, rp_body_id id, uint32_t group);
void rp_body_set_mask(rp_world* w, rp_body_id id, uint32_t mask);
void rp_body_set_user(rp_world* w, rp_body_id id, void* user);
void rp_body_wake(rp_world* w, rp_body_id id);

/* forces / impulses (world space) */
void rp_body_apply_impulse(rp_world* w, rp_body_id id, rp_vec3 impulse);
void rp_body_apply_impulse_at(rp_world* w, rp_body_id id, rp_vec3 impulse, rp_vec3 world_point);
void rp_body_apply_angular_impulse(rp_world* w, rp_body_id id, rp_vec3 impulse);
void rp_body_add_force(rp_world* w, rp_body_id id, rp_vec3 force);   /* until end of update */
void rp_body_add_torque(rp_world* w, rp_body_id id, rp_vec3 torque);

/* render matrix: row-major 4x4, row-vector convention, includes scale (size).
 * interpolate != 0 blends the last two physics states using rp_world_alpha(). */
void rp_body_get_matrix(const rp_world* w, rp_body_id id, float out[16], int interpolate);

/* ---------------------------------------------------------------- queries */
typedef struct {
    rp_body_id body;
    rp_vec3    point;
    rp_vec3    normal;
    float      distance;
} rp_ray_hit;

/* direction need not be normalized. Returns 1 on hit. Ignores bodies whose
 * group bit is not in `mask` (pass 0xFFFFFFFF for all) and `ignore`. */
int rp_raycast(const rp_world* w, rp_vec3 origin, rp_vec3 direction, float max_distance,
               uint32_t mask, rp_body_id ignore, rp_ray_hit* out);

/* ---------------------------------------------------------------- math helpers */
rp_quat rp_quat_identity(void);
rp_quat rp_quat_from_axis_angle(rp_vec3 axis, float radians);
rp_quat rp_quat_from_euler(float rx, float ry, float rz);   /* Roblox order: Y * X * Z */
void    rp_quat_to_euler(rp_quat q, float* rx, float* ry, float* rz);
rp_quat rp_quat_mul(rp_quat a, rp_quat b);
rp_vec3 rp_quat_rotate(rp_quat q, rp_vec3 v);

#ifdef __cplusplus
}
#endif
#endif /* RBXPHYS_H */

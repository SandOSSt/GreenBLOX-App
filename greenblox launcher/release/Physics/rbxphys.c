/* rbxphys — see rbxphys.h for an overview. */
#include "rbxphys.h"

#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ tuning */
#define RP_MARGIN            0.02f   /* contact / speculative margin (studs)      */
#define RP_BAUMGARTE         0.2f    /* penetration recovery factor               */
#define RP_SLOP              0.002f  /* allowed penetration                       */
#define RP_MAX_PUSH          15.0f   /* max separation velocity from push-out     */
#define RP_BOUNCE_THRESHOLD  5.0f    /* studs/s: slower impacts do not bounce     */
#define RP_MAX_SPEED         2000.0f
#define RP_MAX_ANGULAR       120.0f
#define RP_AIR_ANG_DAMP      0.05f
#define RP_CONTACT_ANG_DAMP  0.6f    /* 1/s, rolling resistance for touching bodies */
#define RP_SLEEP_LIN         0.4f
#define RP_SLEEP_ANG         0.4f
#define RP_SLEEP_TIME        0.5f
#define RP_MAX_SPEC_MARGIN   3.0f
#define RP_MAX_CCD_SUBSTEPS   256
#define RP_MAX_TRI_CONTACTS   6
#define RP_PI                3.14159265358979f
#define RP_MESH_BVH_LEAF_TRIANGLES 8
#define RP_MESH_BVH_STACK_CAPACITY 64

/* ------------------------------------------------------------------ vec math */
static inline rp_vec3 v3(float x, float y, float z) { rp_vec3 r = { x, y, z }; return r; }
static inline int finite_vec3(rp_vec3 v) {
    return isfinite(v.x) && isfinite(v.y) && isfinite(v.z);
}
static inline int finite_quat(rp_quat q) {
    return isfinite(q.x) && isfinite(q.y) && isfinite(q.z) && isfinite(q.w);
}
static inline rp_vec3 vadd(rp_vec3 a, rp_vec3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline rp_vec3 vsub(rp_vec3 a, rp_vec3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline rp_vec3 vmul(rp_vec3 a, float s)   { return v3(a.x * s, a.y * s, a.z * s); }
static inline rp_vec3 vneg(rp_vec3 a)            { return v3(-a.x, -a.y, -a.z); }
static inline float   vdot(rp_vec3 a, rp_vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline rp_vec3 vcross(rp_vec3 a, rp_vec3 b) {
    return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static inline float   vlen2(rp_vec3 a) { return vdot(a, a); }
static inline float   vlen(rp_vec3 a)  { return sqrtf(vdot(a, a)); }
static inline rp_vec3 vnorm(rp_vec3 a) {
    float l = vlen(a);
    return l > 1e-12f ? vmul(a, 1.0f / l) : v3(0, 0, 0);
}
static inline float vget(rp_vec3 a, int i) { return i == 0 ? a.x : (i == 1 ? a.y : a.z); }
static inline float fminf3(float a, float b, float c) { return fminf(a, fminf(b, c)); }

/* ------------------------------------------------------------------ quat */
rp_quat rp_quat_identity(void) { rp_quat q = { 0, 0, 0, 1 }; return q; }

rp_quat rp_quat_mul(rp_quat a, rp_quat b) {
    rp_quat r;
    r.x = a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y;
    r.y = a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x;
    r.z = a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w;
    r.w = a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z;
    return r;
}

static rp_quat qnorm(rp_quat q) {
    float l = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (!(l > 1e-12f)) return rp_quat_identity();
    float i = 1.0f / l;
    rp_quat r = { q.x * i, q.y * i, q.z * i, q.w * i };
    return r;
}

rp_quat rp_quat_from_axis_angle(rp_vec3 axis, float a) {
    rp_vec3 n = vnorm(axis);
    float s = sinf(a * 0.5f);
    rp_quat q = { n.x * s, n.y * s, n.z * s, cosf(a * 0.5f) };
    return q;
}

rp_quat rp_quat_from_euler(float rx, float ry, float rz) {
    rp_quat qx = rp_quat_from_axis_angle(v3(1, 0, 0), rx);
    rp_quat qy = rp_quat_from_axis_angle(v3(0, 1, 0), ry);
    rp_quat qz = rp_quat_from_axis_angle(v3(0, 0, 1), rz);
    return qnorm(rp_quat_mul(qy, rp_quat_mul(qx, qz)));
}

static void quat_axes(rp_quat q, rp_vec3 ax[3]) {
    float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
    float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
    float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
    ax[0] = v3(1 - 2 * (yy + zz), 2 * (xy + wz), 2 * (xz - wy));
    ax[1] = v3(2 * (xy - wz), 1 - 2 * (xx + zz), 2 * (yz + wx));
    ax[2] = v3(2 * (xz + wy), 2 * (yz - wx), 1 - 2 * (xx + yy));
}

void rp_quat_to_euler(rp_quat q, float* rx, float* ry, float* rz) {
    rp_vec3 a[3];
    quat_axes(qnorm(q), a);
    /* m[row][col] = a[col].{x,y,z}[row];  R = Ry * Rx * Rz */
    float m12 = a[2].y;
    float sx = fmaxf(-1.0f, fminf(1.0f, -m12));
    float ex = asinf(sx), ey, ez;
    if (fabsf(m12) < 0.999999f) {
        ey = atan2f(a[2].x, a[2].z);
        ez = atan2f(a[0].y, a[1].y);
    } else {
        ey = atan2f(-a[0].z, a[0].x);
        ez = 0.0f;
    }
    if (rx) *rx = ex;
    if (ry) *ry = ey;
    if (rz) *rz = ez;
}

rp_vec3 rp_quat_rotate(rp_quat q, rp_vec3 v) {
    rp_vec3 a[3];
    quat_axes(q, a);
    return vadd(vadd(vmul(a[0], v.x), vmul(a[1], v.y)), vmul(a[2], v.z));
}

/* ------------------------------------------------------------------ types */
typedef struct {
    int       alive;
    rp_shape  shape;
    rp_vec3   size;              /* user size */
    rp_vec3   half;              /* half extents (ball: radius in all three) */
    rp_vec3   pos, prev_pos;
    rp_quat   rot, prev_rot;
    rp_vec3   local_com;         /* offset from shape origin to center of mass */
    rp_vec3   vel, ang;
    rp_vec3   force, torque;
    float     inv_mass;
    rp_vec3   inv_i;             /* inverse inertia, local diagonal */
    float     density, friction, elasticity, gravity_scale, fweight, eweight;
    int       anchored, can_collide;
    int       grounded;
    uint32_t  group, mask;
    uint32_t  heightfield_resolution;
    float*    heightfield_heights;
    rp_vec3   heightfield_origin, heightfield_axis_u;
    rp_vec3   heightfield_axis_v, heightfield_axis_height;
    uint32_t  mesh_vertex_count, mesh_index_count;
    rp_vec3*  mesh_vertices;
    uint32_t* mesh_indices;
    struct rp_mesh_bvh_node* mesh_bvh_nodes;
    uint32_t mesh_bvh_node_count;
    uint32_t* mesh_triangle_order;
    int       sleeping;
    float     sleep_time;
    int       has_contact;
    void*     user;
    /* derived */
    rp_vec3   ax[3];
    rp_vec3   lo, hi;            /* tight AABB */
    rp_vec3   flo, fhi;          /* fattened AABB for broadphase */
} rp_body;

typedef struct rp_mesh_bvh_node {
    rp_vec3 lo, hi;
    uint32_t first, count;
    uint32_t left, right;
} rp_mesh_bvh_node;

typedef struct {
    int     a, b;                /* a < b */
    rp_vec3 normal;              /* from a to b */
    rp_vec3 point;               /* world */
    rp_vec3 local_a;             /* contact point in a's frame (warm start matching) */
    float   sep;
    float   friction, elasticity;
    /* solver */
    rp_vec3 ra, rb, t1, t2;
    float   nmass, t1mass, t2mass, adj_sep, vn_pre;
    int     is_static;           /* touches an anchored body -> stiffer softness */
    float   jn, jt1, jt2, max_jn;
    rp_vec3 jt_world;
} rp_contact;

typedef struct {
    rp_vec3 normal;
    int     count;
    rp_vec3 point[4];
    float   sep[4];
} rp_manifold;

typedef struct { float x; int id; } rp_sweep_entry;

struct rp_world {
    rp_world_desc cfg;
    rp_body*  bodies;      int slots, slot_cap;
    int*      free_ids;    int free_count, free_cap;
    int       alive_count;
    rp_sweep_entry* order; int order_count, order_cap; int order_dirty;
    rp_contact* contacts;  int contact_count, contact_cap;
    rp_contact* prev;      int prev_count, prev_cap;
    int*      uf;          float* island_min; unsigned char* island_ok; int island_cap;
    float     accumulator;
};

static float mesh_triangle_centroid(
    const rp_vec3* vertices, const uint32_t* indices,
    uint32_t triangle, int axis) {
    const uint32_t first = triangle * 3;
    const double sum =
        (double)vget(vertices[indices[first]], axis) +
        (double)vget(vertices[indices[first + 1]], axis) +
        (double)vget(vertices[indices[first + 2]], axis);
    return (float)(sum / 3.0);
}

static void mesh_triangle_order_sort(
    uint32_t* order, int64_t left, int64_t right, int axis,
    const rp_vec3* vertices, const uint32_t* indices) {
    while (left < right) {
        int64_t first = left;
        int64_t last = right;
        const float pivot = mesh_triangle_centroid(
            vertices, indices, order[left + (right - left) / 2], axis);
        while (first <= last) {
            while (first <= right &&
                mesh_triangle_centroid(
                    vertices, indices, order[first], axis) < pivot) first++;
            while (last >= left &&
                mesh_triangle_centroid(
                    vertices, indices, order[last], axis) > pivot) last--;
            if (first <= last) {
                const uint32_t value = order[first];
                order[first] = order[last];
                order[last] = value;
                first++;
                last--;
            }
        }
        if (left < last) {
            mesh_triangle_order_sort(
                order, left, last, axis, vertices, indices);
        }
        left = first;
    }
}

static uint32_t mesh_bvh_build_node(
    rp_mesh_bvh_node* nodes, uint32_t* node_count,
    uint32_t* order, uint32_t first, uint32_t count,
    const rp_vec3* vertices, const uint32_t* indices) {
    const uint32_t node_index = (*node_count)++;
    rp_mesh_bvh_node* node = &nodes[node_index];
    node->lo = v3(FLT_MAX, FLT_MAX, FLT_MAX);
    node->hi = v3(-FLT_MAX, -FLT_MAX, -FLT_MAX);
    rp_vec3 centroid_lo = v3(FLT_MAX, FLT_MAX, FLT_MAX);
    rp_vec3 centroid_hi = v3(-FLT_MAX, -FLT_MAX, -FLT_MAX);
    for (uint32_t item = first; item < first + count; ++item) {
        const uint32_t triangle = order[item];
        const uint32_t triangle_first = triangle * 3;
        const rp_vec3 a = vertices[indices[triangle_first]];
        const rp_vec3 b = vertices[indices[triangle_first + 1]];
        const rp_vec3 c = vertices[indices[triangle_first + 2]];
        const rp_vec3 triangle_lo = v3(
            fminf3(a.x, b.x, c.x), fminf3(a.y, b.y, c.y),
            fminf3(a.z, b.z, c.z));
        const rp_vec3 triangle_hi = v3(
            -fminf3(-a.x, -b.x, -c.x), -fminf3(-a.y, -b.y, -c.y),
            -fminf3(-a.z, -b.z, -c.z));
        node->lo.x = fminf(node->lo.x, triangle_lo.x);
        node->lo.y = fminf(node->lo.y, triangle_lo.y);
        node->lo.z = fminf(node->lo.z, triangle_lo.z);
        node->hi.x = fmaxf(node->hi.x, triangle_hi.x);
        node->hi.y = fmaxf(node->hi.y, triangle_hi.y);
        node->hi.z = fmaxf(node->hi.z, triangle_hi.z);

        const float centroid_x = mesh_triangle_centroid(
            vertices, indices, triangle, 0);
        const float centroid_y = mesh_triangle_centroid(
            vertices, indices, triangle, 1);
        const float centroid_z = mesh_triangle_centroid(
            vertices, indices, triangle, 2);
        centroid_lo.x = fminf(centroid_lo.x, centroid_x);
        centroid_lo.y = fminf(centroid_lo.y, centroid_y);
        centroid_lo.z = fminf(centroid_lo.z, centroid_z);
        centroid_hi.x = fmaxf(centroid_hi.x, centroid_x);
        centroid_hi.y = fmaxf(centroid_hi.y, centroid_y);
        centroid_hi.z = fmaxf(centroid_hi.z, centroid_z);
    }

    node->first = first;
    node->count = count;
    node->left = UINT32_MAX;
    node->right = UINT32_MAX;
    if (count <= RP_MESH_BVH_LEAF_TRIANGLES) return node_index;

    const double extent_x = (double)centroid_hi.x - centroid_lo.x;
    const double extent_y = (double)centroid_hi.y - centroid_lo.y;
    const double extent_z = (double)centroid_hi.z - centroid_lo.z;
    const int axis = extent_x >= extent_y && extent_x >= extent_z ? 0 :
        (extent_y >= extent_z ? 1 : 2);
    mesh_triangle_order_sort(
        order, first, (int64_t)first + count - 1, axis, vertices, indices);
    const uint32_t left_count = count / 2;
    node->count = 0;
    node->left = mesh_bvh_build_node(
        nodes, node_count, order, first, left_count, vertices, indices);
    node->right = mesh_bvh_build_node(
        nodes, node_count, order, first + left_count, count - left_count,
        vertices, indices);
    return node_index;
}

static uint64_t mesh_bvh_node_capacity(uint32_t triangle_count) {
    if (triangle_count <= RP_MESH_BVH_LEAF_TRIANGLES) return 1;
    const uint32_t left_count = triangle_count / 2;
    return 1 + mesh_bvh_node_capacity(left_count) +
        mesh_bvh_node_capacity(triangle_count - left_count);
}

static int mesh_bvh_create(
    const rp_vec3* vertices, const uint32_t* indices,
    uint32_t index_count, rp_mesh_bvh_node** nodes_out,
    uint32_t* node_count_out, uint32_t** order_out) {
    const uint32_t triangle_count = index_count / 3;
    const uint64_t node_capacity = mesh_bvh_node_capacity(triangle_count);
    if (node_capacity > UINT32_MAX ||
        node_capacity > SIZE_MAX / sizeof(rp_mesh_bvh_node) ||
        (uint64_t)triangle_count > SIZE_MAX / sizeof(uint32_t)) return 0;

    rp_mesh_bvh_node* nodes = (rp_mesh_bvh_node*)malloc(
        (size_t)node_capacity * sizeof(rp_mesh_bvh_node));
    uint32_t* order = (uint32_t*)malloc(
        (size_t)triangle_count * sizeof(uint32_t));
    if (!nodes || !order) {
        free(nodes);
        free(order);
        return 0;
    }
    for (uint32_t triangle = 0; triangle < triangle_count; ++triangle) {
        order[triangle] = triangle;
    }
    uint32_t node_count = 0;
    mesh_bvh_build_node(
        nodes, &node_count, order, 0, triangle_count, vertices, indices);
    *nodes_out = nodes;
    *node_count_out = node_count;
    *order_out = order;
    return 1;
}

#define GROW(ptr, count, cap, type)                                              \
    do {                                                                         \
        if ((count) >= (cap)) {                                                  \
            int nc_ = (cap) ? (cap) * 2 : 64;                                    \
            type* np_ = (type*)realloc((ptr), (size_t)nc_ * sizeof(type));       \
            if (!np_) abort();                                                   \
            (ptr) = np_; (cap) = nc_;                                            \
        }                                                                        \
    } while (0)

/* ------------------------------------------------------------------ body helpers */
static inline rp_body* B(rp_world* w, int id) { return &w->bodies[id]; }
static inline const rp_body* CB(const rp_world* w, int id) { return &w->bodies[id]; }
static inline int valid_id(const rp_world* w, int id) {
    return w && id >= 0 && id < w->slots && w->bodies[id].alive;
}
static rp_vec3 body_origin_position(const rp_body* b, rp_quat rotation) {
    return vsub(b->pos, rp_quat_rotate(rotation, b->local_com));
}
static void wedge_local_vertices(const rp_body* b, rp_vec3 vertices[6]) {
    const float x = b->size.x * 0.5f;
    const float y = b->size.y * 0.5f;
    const float z = b->size.z * 0.5f;
    const rp_vec3 origin_vertices[6] = {
        { -x, -y, -z }, { x, -y, -z }, { x, y, -z },
        { -x, -y, z }, { x, -y, z }, { x, y, z }
    };
    for (int i = 0; i < 6; ++i) {
        vertices[i] = vsub(origin_vertices[i], b->local_com);
    }
}

static void apply_inv_inertia(const rp_body* b, rp_vec3 v, rp_vec3* out) {
    rp_vec3 r = v3(0, 0, 0);
    r = vadd(r, vmul(b->ax[0], b->inv_i.x * vdot(b->ax[0], v)));
    r = vadd(r, vmul(b->ax[1], b->inv_i.y * vdot(b->ax[1], v)));
    r = vadd(r, vmul(b->ax[2], b->inv_i.z * vdot(b->ax[2], v)));
    *out = r;
}
static inline rp_vec3 inv_inertia_mul(const rp_body* b, rp_vec3 v) {
    rp_vec3 r; apply_inv_inertia(b, v, &r); return r;
}

static void update_derived(rp_body* b) {
    quat_axes(b->rot, b->ax);
    if (b->shape == RP_HEIGHTFIELD) {
        uint32_t resolution = b->heightfield_resolution;
        rp_vec3 lo = v3(FLT_MAX, FLT_MAX, FLT_MAX);
        rp_vec3 hi = v3(-FLT_MAX, -FLT_MAX, -FLT_MAX);
        for (uint32_t z = 0; z < resolution; ++z) {
            for (uint32_t x = 0; x < resolution; ++x) {
                float u = (float)x / (float)(resolution - 1);
                float v = (float)z / (float)(resolution - 1);
                rp_vec3 p = vadd(b->heightfield_origin, b->pos);
                p = vadd(p, vmul(b->heightfield_axis_u, u));
                p = vadd(p, vmul(b->heightfield_axis_v, v));
                p = vadd(p, vmul(b->heightfield_axis_height,
                    b->heightfield_heights[(size_t)z * resolution + x]));
                lo.x = fminf(lo.x, p.x); lo.y = fminf(lo.y, p.y); lo.z = fminf(lo.z, p.z);
                hi.x = fmaxf(hi.x, p.x); hi.y = fmaxf(hi.y, p.y); hi.z = fmaxf(hi.z, p.z);
            }
        }
        b->lo = lo;
        b->hi = hi;
        return;
    }
    if (b->shape == RP_TRIANGLE_MESH) {
        rp_vec3 lo = v3(FLT_MAX, FLT_MAX, FLT_MAX);
        rp_vec3 hi = v3(-FLT_MAX, -FLT_MAX, -FLT_MAX);
        for (uint32_t i = 0; i < b->mesh_vertex_count; ++i) {
            rp_vec3 p = vadd(b->pos, rp_quat_rotate(b->rot, b->mesh_vertices[i]));
            lo.x = fminf(lo.x, p.x); lo.y = fminf(lo.y, p.y); lo.z = fminf(lo.z, p.z);
            hi.x = fmaxf(hi.x, p.x); hi.y = fmaxf(hi.y, p.y); hi.z = fmaxf(hi.z, p.z);
        }
        b->lo = lo;
        b->hi = hi;
        return;
    }
    if (b->shape == RP_WEDGE) {
        rp_vec3 vertices[6];
        wedge_local_vertices(b, vertices);
        rp_vec3 lo = v3(FLT_MAX, FLT_MAX, FLT_MAX);
        rp_vec3 hi = v3(-FLT_MAX, -FLT_MAX, -FLT_MAX);
        for (int i = 0; i < 6; ++i) {
            const rp_vec3 p = vadd(b->pos, rp_quat_rotate(b->rot, vertices[i]));
            lo.x = fminf(lo.x, p.x); lo.y = fminf(lo.y, p.y); lo.z = fminf(lo.z, p.z);
            hi.x = fmaxf(hi.x, p.x); hi.y = fmaxf(hi.y, p.y); hi.z = fmaxf(hi.z, p.z);
        }
        b->lo = lo;
        b->hi = hi;
        return;
    }
    rp_vec3 e;
    if (b->shape == RP_BALL) {
        e = b->half;
    } else {
        e.x = fabsf(b->ax[0].x) * b->half.x + fabsf(b->ax[1].x) * b->half.y + fabsf(b->ax[2].x) * b->half.z;
        e.y = fabsf(b->ax[0].y) * b->half.x + fabsf(b->ax[1].y) * b->half.y + fabsf(b->ax[2].y) * b->half.z;
        e.z = fabsf(b->ax[0].z) * b->half.x + fabsf(b->ax[1].z) * b->half.y + fabsf(b->ax[2].z) * b->half.z;
    }
    b->lo = vsub(b->pos, e);
    b->hi = vadd(b->pos, e);
}

static void recompute_mass(rp_body* b) {
    const rp_vec3 origin = body_origin_position(b, b->rot);
    const rp_vec3 previous_origin = body_origin_position(b, b->prev_rot);
    b->local_com = v3(0, 0, 0);
    if (b->shape == RP_HEIGHTFIELD || b->shape == RP_TRIANGLE_MESH) {
        b->half = v3(0, 0, 0);
        b->inv_mass = 0.0f;
        b->inv_i = v3(0, 0, 0);
        b->vel = v3(0, 0, 0);
        b->ang = v3(0, 0, 0);
        b->anchored = 1;
        return;
    }
    float sx = b->size.x, sy = b->size.y, sz = b->size.z;
    if (b->shape == RP_BALL) {
        float r = sx * 0.5f;
        b->half = v3(r, r, r);
    } else if (b->shape == RP_WEDGE) {
        b->local_com = v3(sx / 6.0f, -sy / 6.0f, 0.0f);
        b->half = v3(sx * (2.0f / 3.0f), sy * (2.0f / 3.0f), sz * 0.5f);
    } else {
        b->half = v3(sx * 0.5f, sy * 0.5f, sz * 0.5f);
    }
    b->pos = vadd(origin, rp_quat_rotate(b->rot, b->local_com));
    b->prev_pos = vadd(previous_origin, rp_quat_rotate(b->prev_rot, b->local_com));
    if (b->anchored) {
        b->inv_mass = 0.0f;
        b->inv_i = v3(0, 0, 0);
        b->vel = v3(0, 0, 0);
        b->ang = v3(0, 0, 0);
        return;
    }
    float m, ix, iy, iz;
    if (b->shape == RP_BALL) {
        float r = sx * 0.5f;
        m = b->density * (4.0f / 3.0f) * RP_PI * r * r * r;
        ix = iy = iz = 0.4f * m * r * r;
    } else if (b->shape == RP_WEDGE) {
        m = b->density * sx * sy * sz * 0.5f;
        ix = m * (sy * sy / 18.0f + sz * sz / 12.0f);
        iy = m * (sx * sx / 18.0f + sz * sz / 12.0f);
        iz = m * (sx * sx + sy * sy) / 18.0f;
    } else {
        m = b->density * sx * sy * sz;
        ix = m / 12.0f * (sy * sy + sz * sz);
        iy = m / 12.0f * (sx * sx + sz * sz);
        iz = m / 12.0f * (sx * sx + sy * sy);
    }
    if (m < 1e-6f) m = 1e-6f;
    b->inv_mass = 1.0f / m;
    b->inv_i = v3(1.0f / fmaxf(ix, 1e-9f), 1.0f / fmaxf(iy, 1e-9f), 1.0f / fmaxf(iz, 1e-9f));
}

static void wake(rp_body* b) { b->sleeping = 0; b->sleep_time = 0.0f; }

/* ------------------------------------------------------------------ world */
rp_world_desc rp_world_desc_default(void) {
    rp_world_desc d;
    d.gravity = v3(0, -196.2f, 0);
    d.step_hz = 240.0f;
    d.substeps = 4;
    d.max_steps_per_update = 12;
    d.allow_sleep = 1;
    return d;
}

rp_world* rp_world_create(const rp_world_desc* desc) {
    rp_world* w = (rp_world*)calloc(1, sizeof(rp_world));
    if (!w) return NULL;
    w->cfg = desc ? *desc : rp_world_desc_default();
    if (!finite_vec3(w->cfg.gravity)) w->cfg.gravity = rp_world_desc_default().gravity;
    if (!isfinite(w->cfg.step_hz) || !(w->cfg.step_hz > 1.0f)) {
        w->cfg.step_hz = 240.0f;
    }
    if (w->cfg.substeps < 1) w->cfg.substeps = 4;
    if (w->cfg.substeps > 16) w->cfg.substeps = 16;
    if (w->cfg.max_steps_per_update < 1) w->cfg.max_steps_per_update = 12;
    return w;
}

void rp_world_destroy(rp_world* w) {
    if (!w) return;
    for (int i = 0; i < w->slots; ++i) {
        free(w->bodies[i].heightfield_heights);
        free(w->bodies[i].mesh_vertices);
        free(w->bodies[i].mesh_indices);
        free(w->bodies[i].mesh_bvh_nodes);
        free(w->bodies[i].mesh_triangle_order);
    }
    free(w->bodies); free(w->free_ids); free(w->order);
    free(w->contacts); free(w->prev);
    free(w->uf); free(w->island_min); free(w->island_ok);
    free(w);
}

void rp_world_set_gravity(rp_world* w, rp_vec3 g) {
    if (w && finite_vec3(g)) w->cfg.gravity = g;
}
rp_vec3 rp_world_get_gravity(const rp_world* w) {
    return w ? w->cfg.gravity : v3(0, 0, 0);
}
int rp_world_body_count(const rp_world* w) { return w ? w->alive_count : 0; }
int rp_world_contact_count(const rp_world* w) { return w ? w->contact_count : 0; }
int rp_world_get_contact(const rp_world* w, int index, rp_contact_info* out) {
    if (!w || !out || index < 0 || index >= w->contact_count) return 0;
    const rp_contact* contact = &w->contacts[index];
    out->body_a = contact->a;
    out->body_b = contact->b;
    out->point = contact->point;
    out->normal = contact->normal;
    out->separation = contact->sep;
    return 1;
}
float rp_world_alpha(const rp_world* w) {
    if (!w) return 0.0f;
    float a = w->accumulator * w->cfg.step_hz;
    return a < 0 ? 0 : (a > 1 ? 1 : a);
}

/* ------------------------------------------------------------------ body API */
rp_body_desc rp_body_desc_default(void) {
    rp_body_desc d;
    memset(&d, 0, sizeof d);
    d.shape = RP_BOX;
    d.size = v3(4, 1, 2);
    d.rotation = rp_quat_identity();
    d.can_collide = 1;
    d.density = 0.7f;
    d.friction = 0.3f;
    d.elasticity = 0.5f;
    d.gravity_scale = 1.0f;
    d.friction_weight = 1.0f;
    d.elasticity_weight = 1.0f;
    d.group = 0;
    d.mask = 0xFFFFFFFFu;
    return d;
}

rp_body_id rp_body_create(rp_world* w, const rp_body_desc* desc) {
    if (!w) return RP_INVALID_BODY;
    rp_body_desc d = desc ? *desc : rp_body_desc_default();
    if (!finite_vec3(d.position) || !finite_vec3(d.size) ||
        !finite_quat(d.rotation) || !isfinite(d.density) ||
        !isfinite(d.friction) || !isfinite(d.elasticity) ||
        !isfinite(d.gravity_scale) || d.gravity_scale < 0.0f ||
        !isfinite(d.friction_weight) || !isfinite(d.elasticity_weight)) {
        return RP_INVALID_BODY;
    }
    float* copied_heights = NULL;
    rp_vec3* copied_vertices = NULL;
    uint32_t* copied_indices = NULL;
    rp_mesh_bvh_node* copied_bvh_nodes = NULL;
    uint32_t copied_bvh_node_count = 0;
    uint32_t* copied_triangle_order = NULL;
    if (d.shape == RP_HEIGHTFIELD) {
        if (!d.anchored || d.heightfield_resolution < 2 || !d.heightfield_heights ||
            d.heightfield_resolution > UINT32_MAX / d.heightfield_resolution) {
            return RP_INVALID_BODY;
        }
        float determinant = d.heightfield_axis_u.x * d.heightfield_axis_v.z -
            d.heightfield_axis_u.z * d.heightfield_axis_v.x;
        if (!isfinite(determinant) || fabsf(determinant) < 1e-8f ||
            !isfinite(d.heightfield_origin.x) || !isfinite(d.heightfield_origin.y) ||
            !isfinite(d.heightfield_origin.z) || !isfinite(d.heightfield_axis_u.x) ||
            !isfinite(d.heightfield_axis_u.y) || !isfinite(d.heightfield_axis_u.z) ||
            !isfinite(d.heightfield_axis_v.x) || !isfinite(d.heightfield_axis_v.y) ||
            !isfinite(d.heightfield_axis_v.z) || !isfinite(d.heightfield_axis_height.x) ||
            !isfinite(d.heightfield_axis_height.y) || !isfinite(d.heightfield_axis_height.z)) {
            return RP_INVALID_BODY;
        }
        size_t count = (size_t)d.heightfield_resolution * d.heightfield_resolution;
        copied_heights = (float*)malloc(count * sizeof(float));
        if (!copied_heights) return RP_INVALID_BODY;
        for (size_t i = 0; i < count; ++i) {
            if (!isfinite(d.heightfield_heights[i])) {
                free(copied_heights);
                return RP_INVALID_BODY;
            }
            copied_heights[i] = d.heightfield_heights[i];
        }
    } else if (d.shape == RP_TRIANGLE_MESH) {
        if (!d.anchored || d.mesh_vertex_count < 3 || !d.mesh_vertices ||
            d.mesh_index_count < 3 || d.mesh_index_count % 3 != 0 ||
            !d.mesh_indices) return RP_INVALID_BODY;
        copied_vertices = (rp_vec3*)malloc((size_t)d.mesh_vertex_count * sizeof(rp_vec3));
        copied_indices = (uint32_t*)malloc((size_t)d.mesh_index_count * sizeof(uint32_t));
        if (!copied_vertices || !copied_indices) {
            free(copied_vertices);
            free(copied_indices);
            return RP_INVALID_BODY;
        }
        for (uint32_t i = 0; i < d.mesh_vertex_count; ++i) {
            rp_vec3 vertex = d.mesh_vertices[i];
            if (!isfinite(vertex.x) || !isfinite(vertex.y) || !isfinite(vertex.z)) {
                free(copied_vertices);
                free(copied_indices);
                return RP_INVALID_BODY;
            }
            copied_vertices[i] = vertex;
        }
        for (uint32_t i = 0; i < d.mesh_index_count; ++i) {
            if (d.mesh_indices[i] >= d.mesh_vertex_count) {
                free(copied_vertices);
                free(copied_indices);
                return RP_INVALID_BODY;
            }
            copied_indices[i] = d.mesh_indices[i];
        }
        if (!mesh_bvh_create(
                copied_vertices, copied_indices, d.mesh_index_count,
                &copied_bvh_nodes, &copied_bvh_node_count,
                &copied_triangle_order)) {
            free(copied_vertices);
            free(copied_indices);
            return RP_INVALID_BODY;
        }
    } else if (d.shape != RP_BOX && d.shape != RP_BALL && d.shape != RP_WEDGE) {
        return RP_INVALID_BODY;
    }
    int id;
    if (w->free_count > 0) {
        id = w->free_ids[--w->free_count];
    } else {
        GROW(w->bodies, w->slots, w->slot_cap, rp_body);
        id = w->slots++;
    }
    rp_body* b = &w->bodies[id];
    memset(b, 0, sizeof *b);
    b->alive = 1;
    b->shape = d.shape;
    b->size = d.size;
    if (b->size.x < 0.001f) b->size.x = 0.001f;
    if (b->size.y < 0.001f) b->size.y = 0.001f;
    if (b->size.z < 0.001f) b->size.z = 0.001f;
    if (b->shape == RP_BALL) b->size = v3(b->size.x, b->size.x, b->size.x);
    b->pos = b->prev_pos = d.position;
    b->rot = b->prev_rot = qnorm(d.rotation);
    b->density = d.density > 0 ? d.density : 0.7f;
    b->friction = d.friction;
    b->elasticity = d.elasticity;
    b->gravity_scale = d.gravity_scale;
    b->fweight = d.friction_weight > 0 ? d.friction_weight : 1.0f;
    b->eweight = d.elasticity_weight > 0 ? d.elasticity_weight : 1.0f;
    b->anchored = d.anchored != 0;
    b->can_collide = d.can_collide != 0;
    b->group = d.group & 31u;
    b->mask = d.mask;
    if (b->shape == RP_HEIGHTFIELD) {
        b->heightfield_resolution = d.heightfield_resolution;
        b->heightfield_heights = copied_heights;
        b->heightfield_origin = d.heightfield_origin;
        b->heightfield_axis_u = d.heightfield_axis_u;
        b->heightfield_axis_v = d.heightfield_axis_v;
        b->heightfield_axis_height = d.heightfield_axis_height;
    } else if (b->shape == RP_TRIANGLE_MESH) {
        b->mesh_vertex_count = d.mesh_vertex_count;
        b->mesh_index_count = d.mesh_index_count;
        b->mesh_vertices = copied_vertices;
        b->mesh_indices = copied_indices;
        b->mesh_bvh_nodes = copied_bvh_nodes;
        b->mesh_bvh_node_count = copied_bvh_node_count;
        b->mesh_triangle_order = copied_triangle_order;
    }
    b->user = d.user;
    recompute_mass(b);
    update_derived(b);
    w->alive_count++;
    GROW(w->order, w->order_count, w->order_cap, rp_sweep_entry);
    w->order[w->order_count].id = id;
    w->order[w->order_count].x = b->lo.x;
    w->order_count++;
    w->order_dirty = 1;
    return id;
}

rp_body_id rp_create_box(rp_world* w, rp_vec3 size, rp_vec3 position, int anchored) {
    rp_body_desc d = rp_body_desc_default();
    d.size = size; d.position = position; d.anchored = anchored;
    return rp_body_create(w, &d);
}

rp_body_id rp_create_ball(rp_world* w, float diameter, rp_vec3 position, int anchored) {
    rp_body_desc d = rp_body_desc_default();
    d.shape = RP_BALL; d.size = v3(diameter, diameter, diameter);
    d.position = position; d.anchored = anchored;
    return rp_body_create(w, &d);
}

rp_body_id rp_create_heightfield(
    rp_world* w, uint32_t resolution, const float* heights,
    rp_vec3 origin, rp_vec3 axis_u, rp_vec3 axis_v, rp_vec3 axis_height) {
    rp_body_desc d = rp_body_desc_default();
    d.shape = RP_HEIGHTFIELD;
    d.anchored = 1;
    d.elasticity = 0.0f;
    d.heightfield_resolution = resolution;
    d.heightfield_heights = heights;
    d.heightfield_origin = origin;
    d.heightfield_axis_u = axis_u;
    d.heightfield_axis_v = axis_v;
    d.heightfield_axis_height = axis_height;
    return rp_body_create(w, &d);
}

rp_body_id rp_create_triangle_mesh(
    rp_world* w, uint32_t vertex_count, const rp_vec3* vertices,
    uint32_t index_count, const uint32_t* indices,
    rp_vec3 position, rp_quat rotation) {
    rp_body_desc d = rp_body_desc_default();
    d.shape = RP_TRIANGLE_MESH;
    d.anchored = 1;
    d.elasticity = 0.0f;
    d.position = position;
    d.rotation = rotation;
    d.mesh_vertex_count = vertex_count;
    d.mesh_vertices = vertices;
    d.mesh_index_count = index_count;
    d.mesh_indices = indices;
    return rp_body_create(w, &d);
}

rp_body_id rp_create_wedge(rp_world* w, rp_vec3 size, rp_vec3 position, int anchored) {
    if (!(size.x > 0.0f) || !(size.y > 0.0f) || !(size.z > 0.0f)) {
        return RP_INVALID_BODY;
    }
    if (!anchored) {
        rp_body_desc desc = rp_body_desc_default();
        desc.shape = RP_WEDGE;
        desc.size = size;
        desc.position = position;
        desc.anchored = 0;
        desc.elasticity = 0.0f;
        return rp_body_create(w, &desc);
    }
    const float x = size.x * 0.5f, y = size.y * 0.5f, z = size.z * 0.5f;
    const rp_vec3 vertices[6] = {
        { -x, -y, -z }, { x, -y, -z }, { x, y, -z },
        { -x, -y, z }, { x, -y, z }, { x, y, z }
    };
    const uint32_t indices[24] = {
        0, 1, 4, 0, 4, 3,
        0, 1, 2, 3, 5, 4,
        1, 2, 5, 1, 5, 4,
        0, 2, 5, 0, 5, 3
    };
    return rp_create_triangle_mesh(w, 6, vertices, 24, indices,
        position, rp_quat_identity());
}

void rp_body_destroy(rp_world* w, rp_body_id id) {
    if (!valid_id(w, id)) return;
    free(w->bodies[id].heightfield_heights);
    w->bodies[id].heightfield_heights = NULL;
    free(w->bodies[id].mesh_vertices);
    w->bodies[id].mesh_vertices = NULL;
    free(w->bodies[id].mesh_indices);
    w->bodies[id].mesh_indices = NULL;
    free(w->bodies[id].mesh_bvh_nodes);
    w->bodies[id].mesh_bvh_nodes = NULL;
    w->bodies[id].mesh_bvh_node_count = 0;
    free(w->bodies[id].mesh_triangle_order);
    w->bodies[id].mesh_triangle_order = NULL;
    w->bodies[id].alive = 0;
    w->alive_count--;
    GROW(w->free_ids, w->free_count, w->free_cap, int);
    w->free_ids[w->free_count++] = id;
    w->order_dirty = 1;
}

int rp_body_alive(const rp_world* w, rp_body_id id) { return valid_id(w, id); }

#define GETTER(type, name, expr, fallback) \
    type rp_body_get_##name(const rp_world* w, rp_body_id id) { \
        if (!valid_id(w, id)) return fallback; \
        const rp_body* b = CB(w, id); (void)b; return expr; }

GETTER(rp_shape, shape, b->shape, RP_BOX)
GETTER(rp_quat, rotation, b->rot, rp_quat_identity())
GETTER(rp_vec3, velocity, b->vel, v3(0, 0, 0))
GETTER(rp_vec3, angular_velocity, b->ang, v3(0, 0, 0))
GETTER(rp_vec3, size, b->size, v3(0, 0, 0))
GETTER(float, mass, (b->inv_mass > 0.0f ? 1.0f / b->inv_mass : 0.0f), 0.0f)
GETTER(int, anchored, b->anchored, 0)
GETTER(int, can_collide, b->can_collide, 0)
GETTER(int, grounded, b->grounded, 0)
GETTER(float, density, b->density, 0.0f)
GETTER(float, friction, b->friction, 0.0f)
GETTER(float, elasticity, b->elasticity, 0.0f)
GETTER(float, friction_weight, b->fweight, 0.0f)
GETTER(float, elasticity_weight, b->eweight, 0.0f)
GETTER(uint32_t, group, b->group, 0)
GETTER(uint32_t, mask, b->mask, 0)
GETTER(int, sleeping, b->sleeping, 0)
GETTER(void*, user, b->user, NULL)

int rp_body_is_sleeping(const rp_world* w, rp_body_id id) { return rp_body_get_sleeping(w, id); }
rp_vec3 rp_body_get_position(const rp_world* w, rp_body_id id) {
    if (!valid_id(w, id)) return v3(0, 0, 0);
    const rp_body* body = CB(w, id);
    return body_origin_position(body, body->rot);
}

void rp_body_set_position(rp_world* w, rp_body_id id, rp_vec3 p) {
    if (!valid_id(w, id) || !finite_vec3(p)) return;
    rp_body* b = B(w, id);
    const rp_vec3 com = vadd(p, rp_quat_rotate(b->rot, b->local_com));
    b->pos = b->prev_pos = com; wake(b); update_derived(b);
}
void rp_body_set_rotation(rp_world* w, rp_body_id id, rp_quat q) {
    if (!valid_id(w, id) || !finite_quat(q)) return;
    rp_body* b = B(w, id);
    if (b->shape == RP_HEIGHTFIELD) return;
    const rp_vec3 origin = body_origin_position(b, b->rot);
    b->rot = b->prev_rot = qnorm(q);
    const rp_vec3 com = vadd(origin, rp_quat_rotate(b->rot, b->local_com));
    b->pos = b->prev_pos = com; wake(b); update_derived(b);
}
void rp_body_set_velocity(rp_world* w, rp_body_id id, rp_vec3 v) {
    if (!valid_id(w, id) || !finite_vec3(v)) return;
    rp_body* b = B(w, id);
    if (b->anchored) return;
    b->vel = v; wake(b);
}
void rp_body_set_angular_velocity(rp_world* w, rp_body_id id, rp_vec3 v) {
    if (!valid_id(w, id) || !finite_vec3(v)) return;
    rp_body* b = B(w, id);
    if (b->anchored) return;
    b->ang = v; wake(b);
}
void rp_body_set_size(rp_world* w, rp_body_id id, rp_vec3 s) {
    if (!valid_id(w, id) || !finite_vec3(s)) return;
    rp_body* b = B(w, id);
    if (b->shape == RP_HEIGHTFIELD || b->shape == RP_TRIANGLE_MESH) return;
    if (s.x < 0.001f) s.x = 0.001f;
    if (s.y < 0.001f) s.y = 0.001f;
    if (s.z < 0.001f) s.z = 0.001f;
    b->size = b->shape == RP_BALL ? v3(s.x, s.x, s.x) : s;
    recompute_mass(b); update_derived(b); wake(b);
}
void rp_body_set_anchored(rp_world* w, rp_body_id id, int a) {
    if (!valid_id(w, id)) return;
    rp_body* b = B(w, id);
    b->anchored = a != 0; recompute_mass(b); wake(b);
}
void rp_body_set_can_collide(rp_world* w, rp_body_id id, int c) {
    if (!valid_id(w, id)) return;
    B(w, id)->can_collide = c != 0; wake(B(w, id));
}
void rp_body_set_density(rp_world* w, rp_body_id id, float d) {
    if (!valid_id(w, id) || !isfinite(d) || !(d > 0.0f)) return;
    B(w, id)->density = d; recompute_mass(B(w, id));
}
void rp_body_set_friction(rp_world* w, rp_body_id id, float f) {
    if (valid_id(w, id) && isfinite(f)) B(w, id)->friction = f < 0 ? 0 : f;
}
void rp_body_set_elasticity(rp_world* w, rp_body_id id, float e) {
    if (valid_id(w, id) && isfinite(e)) B(w, id)->elasticity = e < 0 ? 0 : (e > 1 ? 1 : e);
}
void rp_body_set_gravity_scale(rp_world* w, rp_body_id id, float gravity_scale) {
    if (!valid_id(w, id) || !isfinite(gravity_scale) || gravity_scale < 0.0f) return;
    rp_body* b = B(w, id);
    b->gravity_scale = gravity_scale;
    wake(b);
}
void rp_body_set_friction_weight(rp_world* w, rp_body_id id, float x) {
    if (valid_id(w, id) && isfinite(x) && x > 0) B(w, id)->fweight = x;
}
void rp_body_set_elasticity_weight(rp_world* w, rp_body_id id, float x) {
    if (valid_id(w, id) && isfinite(x) && x > 0) B(w, id)->eweight = x;
}
void rp_body_set_group(rp_world* w, rp_body_id id, uint32_t g) {
    if (valid_id(w, id)) { B(w, id)->group = g & 31u; wake(B(w, id)); }
}
void rp_body_set_mask(rp_world* w, rp_body_id id, uint32_t m) {
    if (valid_id(w, id)) { B(w, id)->mask = m; wake(B(w, id)); }
}
void rp_body_set_user(rp_world* w, rp_body_id id, void* u) {
    if (valid_id(w, id)) B(w, id)->user = u;
}
void rp_body_wake(rp_world* w, rp_body_id id) { if (valid_id(w, id)) wake(B(w, id)); }

void rp_body_apply_impulse(rp_world* w, rp_body_id id, rp_vec3 imp) {
    if (!valid_id(w, id) || !finite_vec3(imp)) return;
    rp_body* b = B(w, id);
    if (b->anchored) return;
    b->vel = vadd(b->vel, vmul(imp, b->inv_mass)); wake(b);
}
void rp_body_apply_angular_impulse(rp_world* w, rp_body_id id, rp_vec3 imp) {
    if (!valid_id(w, id) || !finite_vec3(imp)) return;
    rp_body* b = B(w, id);
    if (b->anchored) return;
    b->ang = vadd(b->ang, inv_inertia_mul(b, imp)); wake(b);
}
void rp_body_apply_impulse_at(rp_world* w, rp_body_id id, rp_vec3 imp, rp_vec3 pt) {
    if (!valid_id(w, id) || !finite_vec3(imp) || !finite_vec3(pt)) return;
    rp_body* b = B(w, id);
    rp_body_apply_impulse(w, id, imp);
    rp_body_apply_angular_impulse(w, id, vcross(vsub(pt, b->pos), imp));
}
void rp_body_add_force(rp_world* w, rp_body_id id, rp_vec3 f) {
    if (!valid_id(w, id) || !finite_vec3(f)) return;
    rp_body* b = B(w, id);
    if (b->anchored) return;
    b->force = vadd(b->force, f); wake(b);
}
void rp_body_add_torque(rp_world* w, rp_body_id id, rp_vec3 t) {
    if (!valid_id(w, id) || !finite_vec3(t)) return;
    rp_body* b = B(w, id);
    if (b->anchored) return;
    b->torque = vadd(b->torque, t); wake(b);
}

void rp_body_get_matrix(const rp_world* w, rp_body_id id, float out[16], int interpolate) {
    if (!out) return;
    memset(out, 0, 16 * sizeof(float));
    out[0] = out[5] = out[10] = out[15] = 1.0f;
    if (!valid_id(w, id)) return;
    const rp_body* b = CB(w, id);
    rp_vec3 p = b->pos;
    rp_quat q = b->rot;
    if (interpolate && !b->anchored) {
        float a = rp_world_alpha(w);
        p = vadd(vmul(b->prev_pos, 1.0f - a), vmul(b->pos, a));
        rp_quat q0 = b->prev_rot;
        float d = q0.x * q.x + q0.y * q.y + q0.z * q.z + q0.w * q.w;
        float s = d < 0 ? -1.0f : 1.0f;
        rp_quat n = { q0.x * (1 - a) + q.x * a * s, q0.y * (1 - a) + q.y * a * s,
                      q0.z * (1 - a) + q.z * a * s, q0.w * (1 - a) + q.w * a * s };
        q = qnorm(n);
    }
    p = vsub(p, rp_quat_rotate(q, b->local_com));
    rp_vec3 ax[3];
    quat_axes(q, ax);
    float sc[3] = { b->size.x, b->size.y, b->size.z };
    if (b->shape == RP_TRIANGLE_MESH || b->shape == RP_HEIGHTFIELD) {
        sc[0] = sc[1] = sc[2] = 1.0f;
    }
    for (int i = 0; i < 3; ++i) {
        out[i * 4 + 0] = ax[i].x * sc[i];
        out[i * 4 + 1] = ax[i].y * sc[i];
        out[i * 4 + 2] = ax[i].z * sc[i];
        out[i * 4 + 3] = 0.0f;
    }
    out[12] = p.x; out[13] = p.y; out[14] = p.z; out[15] = 1.0f;
}

/* ================================================================== narrowphase */

static float proj_radius(const rp_vec3 ax[3], rp_vec3 half, rp_vec3 dir) {
    return half.x * fabsf(vdot(ax[0], dir)) + half.y * fabsf(vdot(ax[1], dir)) +
           half.z * fabsf(vdot(ax[2], dir));
}

/* Sutherland-Hodgman: keep points with dot(p, n) <= d */
static int clip_poly(const rp_vec3* in, int n, rp_vec3 nrm, float d, rp_vec3* out) {
    int cnt = 0;
    if (n == 0) return 0;
    rp_vec3 prev = in[n - 1];
    float dp = vdot(prev, nrm) - d;
    for (int i = 0; i < n; ++i) {
        rp_vec3 cur = in[i];
        float dc = vdot(cur, nrm) - d;
        if ((dp <= 0.0f) != (dc <= 0.0f)) {
            float t = dp / (dp - dc);
            out[cnt++] = vadd(prev, vmul(vsub(cur, prev), t));
        }
        if (dc <= 0.0f) out[cnt++] = cur;
        prev = cur; dp = dc;
    }
    return cnt;
}

#define RP_POLY_MAX_VERTICES 8
#define RP_POLY_MAX_FACES 6
#define RP_POLY_MAX_FACE_VERTICES 4

typedef struct {
    rp_vec3 vertices[RP_POLY_MAX_VERTICES];
    int vertex_count;
    int face_count;
    int face_size[RP_POLY_MAX_FACES];
    int face_vertices[RP_POLY_MAX_FACES][RP_POLY_MAX_FACE_VERTICES];
    rp_vec3 face_normals[RP_POLY_MAX_FACES];
    rp_vec3 edge_directions[4];
    int edge_count;
} rp_poly;

static int is_poly_shape(rp_shape shape) {
    return shape == RP_BOX || shape == RP_WEDGE;
}

static void build_poly(const rp_body* body, rp_poly* poly) {
    memset(poly, 0, sizeof *poly);
    if (body->shape == RP_BOX) {
        const float x = body->half.x;
        const float y = body->half.y;
        const float z = body->half.z;
        const rp_vec3 local[8] = {
            { -x, -y, -z }, { x, -y, -z }, { x, y, -z }, { -x, y, -z },
            { -x, -y, z }, { x, -y, z }, { x, y, z }, { -x, y, z }
        };
        for (int i = 0; i < 8; ++i) {
            poly->vertices[i] = vadd(body->pos,
                vadd(vmul(body->ax[0], local[i].x),
                    vadd(vmul(body->ax[1], local[i].y),
                        vmul(body->ax[2], local[i].z))));
        }
        poly->vertex_count = 8;
        const int faces[6][4] = {
            { 0, 1, 5, 4 }, { 3, 7, 6, 2 }, { 0, 4, 7, 3 },
            { 1, 2, 6, 5 }, { 0, 3, 2, 1 }, { 4, 5, 6, 7 }
        };
        for (int face = 0; face < 6; ++face) {
            poly->face_size[face] = 4;
            memcpy(poly->face_vertices[face], faces[face], sizeof faces[face]);
        }
        poly->face_count = 6;
        poly->edge_directions[0] = body->ax[0];
        poly->edge_directions[1] = body->ax[1];
        poly->edge_directions[2] = body->ax[2];
        poly->edge_count = 3;
    } else {
        rp_vec3 local[6];
        wedge_local_vertices(body, local);
        for (int i = 0; i < 6; ++i) {
            poly->vertices[i] = vadd(body->pos, rp_quat_rotate(body->rot, local[i]));
        }
        poly->vertex_count = 6;
        const int face_sizes[5] = { 4, 4, 4, 3, 3 };
        const int faces[5][4] = {
            { 0, 1, 4, 3 }, { 1, 2, 5, 4 }, { 0, 2, 5, 3 },
            { 0, 1, 2, 0 }, { 3, 5, 4, 0 }
        };
        for (int face = 0; face < 5; ++face) {
            poly->face_size[face] = face_sizes[face];
            memcpy(poly->face_vertices[face], faces[face], sizeof faces[face]);
        }
        poly->face_count = 5;
        poly->edge_directions[0] = body->ax[0];
        poly->edge_directions[1] = body->ax[1];
        poly->edge_directions[2] = body->ax[2];
        poly->edge_directions[3] = vnorm(vadd(
            vmul(body->ax[0], body->size.x),
            vmul(body->ax[1], body->size.y)));
        poly->edge_count = 4;
    }

    for (int face = 0; face < poly->face_count; ++face) {
        const int* indices = poly->face_vertices[face];
        const rp_vec3 a = poly->vertices[indices[0]];
        const rp_vec3 b = poly->vertices[indices[1]];
        const rp_vec3 c = poly->vertices[indices[2]];
        rp_vec3 center = v3(0, 0, 0);
        for (int i = 0; i < poly->face_size[face]; ++i) {
            center = vadd(center, poly->vertices[indices[i]]);
        }
        center = vmul(center, 1.0f / (float)poly->face_size[face]);
        rp_vec3 normal = vnorm(vcross(vsub(b, a), vsub(c, a)));
        if (vdot(normal, vsub(center, body->pos)) < 0.0f) normal = vneg(normal);
        poly->face_normals[face] = normal;
    }
}

static void reduce_points(const rp_vec3* p, const float* s, int n, rp_vec3 nrm, rp_manifold* m) {
    if (n <= 4) {
        m->count = n;
        for (int i = 0; i < n; ++i) { m->point[i] = p[i]; m->sep[i] = s[i]; }
        return;
    }
    int i0 = 0;
    for (int i = 1; i < n; ++i) if (s[i] < s[i0]) i0 = i;
    int i1 = -1; float best = -1;
    for (int i = 0; i < n; ++i) {
        if (i == i0) continue;
        float d = vlen2(vsub(p[i], p[i0]));
        if (d > best) { best = d; i1 = i; }
    }
    int i2 = -1, i3 = -1; float amax = -FLT_MAX, amin = FLT_MAX;
    rp_vec3 e = vsub(p[i1], p[i0]);
    for (int i = 0; i < n; ++i) {
        if (i == i0 || i == i1) continue;
        float a = vdot(vcross(e, vsub(p[i], p[i0])), nrm);
        if (a > amax) { amax = a; i2 = i; }
    }
    for (int i = 0; i < n; ++i) {
        if (i == i0 || i == i1 || i == i2) continue;
        float a = vdot(vcross(e, vsub(p[i], p[i0])), nrm);
        if (a < amin) { amin = a; i3 = i; }
    }
    int pick[4] = { i0, i1, i2, i3 };
    m->count = 0;
    for (int k = 0; k < 4; ++k) {
        if (pick[k] < 0) continue;
        m->point[m->count] = p[pick[k]];
        m->sep[m->count] = s[pick[k]];
        m->count++;
    }
}

/* Box-box. Normal points from A to B. Returns 1 if (speculatively) touching. */
static int box_box(const rp_body* A, const rp_body* Bb, float margin, rp_manifold* out) {
    const rp_vec3* a = A->ax;
    const rp_vec3* b = Bb->ax;
    rp_vec3 ha = A->half, hb = Bb->half;
    rp_vec3 d = vsub(Bb->pos, A->pos);

    float face_sep = -FLT_MAX; int face_owner = 0, face_axis = 0;
    for (int i = 0; i < 3; ++i) {
        float s = fabsf(vdot(d, a[i])) - vget(ha, i) - proj_radius(b, hb, a[i]);
        if (s > margin) return 0;
        if (s > face_sep) { face_sep = s; face_owner = 0; face_axis = i; }
    }
    for (int i = 0; i < 3; ++i) {
        float s = fabsf(vdot(d, b[i])) - vget(hb, i) - proj_radius(a, ha, b[i]);
        if (s > margin) return 0;
        if (s > face_sep + 1e-5f) { face_sep = s; face_owner = 1; face_axis = i; }
    }

    float edge_sep = -FLT_MAX; int ei = 0, ej = 0; rp_vec3 edge_n = v3(0, 1, 0);
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            rp_vec3 c = vcross(a[i], b[j]);
            float l = vlen(c);
            if (l < 1e-4f) continue;
            rp_vec3 n = vmul(c, 1.0f / l);
            float dd = vdot(d, n);
            float s = fabsf(dd) - proj_radius(a, ha, n) - proj_radius(b, hb, n);
            if (s > margin) return 0;
            if (s > edge_sep) { edge_sep = s; ei = i; ej = j; edge_n = dd < 0 ? vneg(n) : n; }
        }
    }

    int use_edge = edge_sep > face_sep * 0.95f + 0.01f;

    if (use_edge) {
        rp_vec3 n = edge_n;
        rp_vec3 pa = A->pos, pb = Bb->pos;
        for (int k = 0; k < 3; ++k) {
            if (k != ei) {
                float sg = vdot(a[k], n) >= 0 ? 1.0f : -1.0f;
                pa = vadd(pa, vmul(a[k], sg * vget(ha, k)));
            }
            if (k != ej) {
                float sg = vdot(b[k], n) >= 0 ? 1.0f : -1.0f;
                pb = vsub(pb, vmul(b[k], sg * vget(hb, k)));
            }
        }
        rp_vec3 u = a[ei], v = b[ej];
        rp_vec3 w0 = vsub(pa, pb);
        float bb = vdot(u, v), dd = vdot(u, w0), ee = vdot(v, w0);
        float den = 1.0f - bb * bb;
        float s = 0, t = 0;
        if (den > 1e-8f) { s = (bb * ee - dd) / den; t = (ee - bb * dd) / den; }
        float hs = vget(ha, ei), ht = vget(hb, ej);
        s = fmaxf(-hs, fminf(hs, s));
        t = fmaxf(-ht, fminf(ht, t));
        rp_vec3 qa = vadd(pa, vmul(u, s));
        rp_vec3 qb = vadd(pb, vmul(v, t));
        out->normal = n;
        out->count = 1;
        out->point[0] = vmul(vadd(qa, qb), 0.5f);
        out->sep[0] = edge_sep;
        return 1;
    }

    /* face contact: clip incident face against reference face side planes */
    const rp_body* R = face_owner == 0 ? A : Bb;
    const rp_body* I = face_owner == 0 ? Bb : A;
    int k = face_axis;
    rp_vec3 toI = vsub(I->pos, R->pos);
    float sgn = vdot(R->ax[k], toI) >= 0 ? 1.0f : -1.0f;
    rp_vec3 rn = vmul(R->ax[k], sgn);              /* outward reference normal */

    int j = 0; float bestdot = -1.0f;
    for (int i = 0; i < 3; ++i) {
        float dt = fabsf(vdot(I->ax[i], rn));
        if (dt > bestdot) { bestdot = dt; j = i; }
    }
    float sj = vdot(I->ax[j], rn) > 0 ? -1.0f : 1.0f;
    rp_vec3 ic = vadd(I->pos, vmul(I->ax[j], sj * vget(I->half, j)));
    int p = (j + 1) % 3, q = (j + 2) % 3;
    rp_vec3 up = vmul(I->ax[p], vget(I->half, p));
    rp_vec3 uq = vmul(I->ax[q], vget(I->half, q));
    rp_vec3 poly[16], tmp[16];
    poly[0] = vadd(vadd(ic, up), uq);
    poly[1] = vadd(vsub(ic, up), uq);
    poly[2] = vsub(vsub(ic, up), uq);
    poly[3] = vsub(vadd(ic, up), uq);
    int n = 4;

    for (int m = 1; m <= 2; ++m) {
        int axis = (k + m) % 3;
        rp_vec3 sa = R->ax[axis];
        float h = vget(R->half, axis);
        float c = vdot(R->pos, sa);
        n = clip_poly(poly, n, sa, c + h, tmp);
        n = clip_poly(tmp, n, vneg(sa), -c + h, poly);
        if (n == 0) return 0;
    }

    float plane = vdot(R->pos, rn) + vget(R->half, k);
    rp_vec3 pts[16]; float seps[16]; int cnt = 0;
    for (int i = 0; i < n; ++i) {
        float s = vdot(poly[i], rn) - plane;
        if (s > margin) continue;
        pts[cnt] = vsub(poly[i], vmul(rn, s * 0.5f));
        seps[cnt] = s;
        cnt++;
    }
    if (cnt == 0) return 0;
    out->normal = face_owner == 0 ? rn : vneg(rn);
    reduce_points(pts, seps, cnt, out->normal, out);
    return 1;
}

/* Box (A) vs ball (B). Normal from box to ball. */
static int box_ball(const rp_body* A, const rp_body* Bb, float margin, rp_manifold* out) {
    float r = Bb->half.x;
    rp_vec3 rel = vsub(Bb->pos, A->pos);
    float loc[3] = { vdot(rel, A->ax[0]), vdot(rel, A->ax[1]), vdot(rel, A->ax[2]) };
    float h[3] = { A->half.x, A->half.y, A->half.z };
    float cl[3];
    int inside = 1;
    for (int i = 0; i < 3; ++i) {
        cl[i] = fmaxf(-h[i], fminf(h[i], loc[i]));
        if (fabsf(loc[i]) > h[i]) inside = 0;
    }
    rp_vec3 n, q;
    float sep;
    if (!inside) {
        rp_vec3 diff = vadd(vadd(vmul(A->ax[0], loc[0] - cl[0]), vmul(A->ax[1], loc[1] - cl[1])),
                            vmul(A->ax[2], loc[2] - cl[2]));
        float dist = vlen(diff);
        if (dist < 1e-9f) return 0;
        sep = dist - r;
        if (sep > margin) return 0;
        n = vmul(diff, 1.0f / dist);
        q = vadd(vadd(vadd(A->pos, vmul(A->ax[0], cl[0])), vmul(A->ax[1], cl[1])), vmul(A->ax[2], cl[2]));
    } else {
        int ax = 0; float mn = FLT_MAX;
        for (int i = 0; i < 3; ++i) {
            float pen = h[i] - fabsf(loc[i]);
            if (pen < mn) { mn = pen; ax = i; }
        }
        float sg = loc[ax] >= 0 ? 1.0f : -1.0f;
        n = vmul(A->ax[ax], sg);
        sep = -mn - r;
        q = vadd(Bb->pos, vmul(n, mn));
    }
    rp_vec3 sphere_pt = vsub(Bb->pos, vmul(n, r));
    out->normal = n;
    out->count = 1;
    out->point[0] = vmul(vadd(q, sphere_pt), 0.5f);
    out->sep[0] = sep;
    return 1;
}

static int ball_ball(const rp_body* A, const rp_body* Bb, float margin, rp_manifold* out) {
    float ra = A->half.x, rb = Bb->half.x;
    rp_vec3 d = vsub(Bb->pos, A->pos);
    float dist = vlen(d);
    float sep = dist - ra - rb;
    if (sep > margin) return 0;
    rp_vec3 n = dist > 1e-7f ? vmul(d, 1.0f / dist) : v3(0, 1, 0);
    out->normal = n;
    out->count = 1;
    out->point[0] = vmul(vadd(vadd(A->pos, vmul(n, ra)), vsub(Bb->pos, vmul(n, rb))), 0.5f);
    out->sep[0] = sep;
    return 1;
}

static float heightfield_sample(const rp_body* terrain, float u, float v) {
    uint32_t resolution = terrain->heightfield_resolution;
    float gx = fmaxf(0.0f, fminf((float)(resolution - 1), u * (float)(resolution - 1)));
    float gz = fmaxf(0.0f, fminf((float)(resolution - 1), v * (float)(resolution - 1)));
    uint32_t x = (uint32_t)gx, z = (uint32_t)gz;
    if (x >= resolution - 1) x = resolution - 2;
    if (z >= resolution - 1) z = resolution - 2;
    float fx = gx - (float)x, fz = gz - (float)z;
    const float* heights = terrain->heightfield_heights;
    float h00 = heights[(size_t)z * resolution + x];
    float h10 = heights[(size_t)z * resolution + x + 1];
    float h01 = heights[(size_t)(z + 1) * resolution + x];
    float h11 = heights[(size_t)(z + 1) * resolution + x + 1];
    if (fx + fz <= 1.0f) {
        return h00 + (h10 - h00) * fx + (h01 - h00) * fz;
    }
    return h11 + (h01 - h11) * (1.0f - fx) + (h10 - h11) * (1.0f - fz);
}

static int heightfield_world_to_grid(
    const rp_body* terrain, rp_vec3 p, float* out_u, float* out_v) {
    rp_vec3 origin = vadd(terrain->heightfield_origin, terrain->pos);
    rp_vec3 u_axis = terrain->heightfield_axis_u;
    rp_vec3 v_axis = terrain->heightfield_axis_v;
    float determinant = u_axis.x * v_axis.z - u_axis.z * v_axis.x;
    if (fabsf(determinant) < 1e-8f) return 0;
    float u = ((p.x - origin.x) * v_axis.z - (p.z - origin.z) * v_axis.x) / determinant;
    float v = (u_axis.x * (p.z - origin.z) - u_axis.z * (p.x - origin.x)) / determinant;
    for (int iteration = 0; iteration < 4; ++iteration) {
        float height = heightfield_sample(terrain, u, v);
        rp_vec3 adjusted = vsub(vsub(p, origin), vmul(terrain->heightfield_axis_height, height));
        u = (adjusted.x * v_axis.z - adjusted.z * v_axis.x) / determinant;
        v = (u_axis.x * adjusted.z - u_axis.z * adjusted.x) / determinant;
    }
    *out_u = u;
    *out_v = v;
    return isfinite(u) && isfinite(v);
}

static rp_vec3 heightfield_vertex(const rp_body* terrain, uint32_t x, uint32_t z) {
    uint32_t resolution = terrain->heightfield_resolution;
    float u = (float)x / (float)(resolution - 1);
    float v = (float)z / (float)(resolution - 1);
    rp_vec3 p = vadd(terrain->heightfield_origin, terrain->pos);
    p = vadd(p, vmul(terrain->heightfield_axis_u, u));
    p = vadd(p, vmul(terrain->heightfield_axis_v, v));
    p = vadd(p, vmul(terrain->heightfield_axis_height,
        terrain->heightfield_heights[(size_t)z * resolution + x]));
    return p;
}

static int heightfield_cell_range(
    const rp_body* terrain, const rp_body* query, uint32_t* min_x,
    uint32_t* max_x, uint32_t* min_z, uint32_t* max_z) {
    float u0 = FLT_MAX, v0 = FLT_MAX, u1 = -FLT_MAX, v1 = -FLT_MAX;
    for (int corner = 0; corner < 8; ++corner) {
        rp_vec3 p = v3(
            (corner & 1) ? query->hi.x : query->lo.x,
            (corner & 2) ? query->hi.y : query->lo.y,
            (corner & 4) ? query->hi.z : query->lo.z);
        float u, v;
        if (!heightfield_world_to_grid(terrain, p, &u, &v)) return 0;
        u0 = fminf(u0, u); u1 = fmaxf(u1, u);
        v0 = fminf(v0, v); v1 = fmaxf(v1, v);
    }
    if (u1 < 0.0f || v1 < 0.0f || u0 > 1.0f || v0 > 1.0f) return 0;
    uint32_t resolution = terrain->heightfield_resolution;
    float scale = (float)(resolution - 1);
    int32_t x0 = (int32_t)floorf(fmaxf(0.0f, u0) * scale) - 1;
    int32_t z0 = (int32_t)floorf(fmaxf(0.0f, v0) * scale) - 1;
    int32_t x1 = (int32_t)ceilf(fminf(1.0f, u1) * scale);
    int32_t z1 = (int32_t)ceilf(fminf(1.0f, v1) * scale);
    if (x0 < 0) x0 = 0;
    if (z0 < 0) z0 = 0;
    if (x1 > (int32_t)resolution - 2) x1 = (int32_t)resolution - 2;
    if (z1 > (int32_t)resolution - 2) z1 = (int32_t)resolution - 2;
    if (x0 > x1 || z0 > z1) return 0;
    *min_x = (uint32_t)x0; *max_x = (uint32_t)x1;
    *min_z = (uint32_t)z0; *max_z = (uint32_t)z1;
    return 1;
}

static float body_angular_travel(const rp_body* body, float dt) {
    float radius = vlen(body->half);
    float angle = vlen(body->ang) * dt;
    return fminf(radius * 2.0f, radius * angle);
}

static void make_swept_query(
    const rp_body* body, float dt, float margin, rp_body* query) {
    rp_vec3 displacement = vmul(body->vel, dt);
    float padding = margin + body_angular_travel(body, dt);
    rp_vec3 end_lo = vadd(body->lo, displacement);
    rp_vec3 end_hi = vadd(body->hi, displacement);
    query->lo = vsub(v3(
        fminf(body->lo.x, end_lo.x),
        fminf(body->lo.y, end_lo.y),
        fminf(body->lo.z, end_lo.z)), v3(padding, padding, padding));
    query->hi = vadd(v3(
        fmaxf(body->hi.x, end_hi.x),
        fmaxf(body->hi.y, end_hi.y),
        fmaxf(body->hi.z, end_hi.z)), v3(padding, padding, padding));
}

static rp_vec3 closest_point_triangle(rp_vec3 p, rp_vec3 a, rp_vec3 b, rp_vec3 c) {
    rp_vec3 ab = vsub(b, a), ac = vsub(c, a), ap = vsub(p, a);
    float d1 = vdot(ab, ap), d2 = vdot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) return a;
    rp_vec3 bp = vsub(p, b);
    float d3 = vdot(ab, bp), d4 = vdot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) return b;
    float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
        return vadd(a, vmul(ab, d1 / (d1 - d3)));
    }
    rp_vec3 cp = vsub(p, c);
    float d5 = vdot(ab, cp), d6 = vdot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) return c;
    float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
        return vadd(a, vmul(ac, d2 / (d2 - d6)));
    }
    float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
        return vadd(b, vmul(vsub(c, b),
            (d4 - d3) / ((d4 - d3) + (d5 - d6))));
    }
    float denominator = 1.0f / (va + vb + vc);
    return vadd(a, vadd(vmul(ab, vb * denominator), vmul(ac, vc * denominator)));
}

static void project_poly(const rp_poly* poly, rp_vec3 axis, float* minimum, float* maximum) {
    *minimum = *maximum = vdot(poly->vertices[0], axis);
    for (int i = 1; i < poly->vertex_count; ++i) {
        const float projection = vdot(poly->vertices[i], axis);
        *minimum = fminf(*minimum, projection);
        *maximum = fmaxf(*maximum, projection);
    }
}

static int poly_poly_contact(
    const rp_body* body_a, const rp_body* body_b, float margin, rp_manifold* out) {
    rp_poly a, b;
    build_poly(body_a, &a);
    build_poly(body_b, &b);
    rp_vec3 axes[32];
    int axis_count = 0;
    for (int i = 0; i < a.face_count; ++i) axes[axis_count++] = a.face_normals[i];
    for (int i = 0; i < b.face_count; ++i) axes[axis_count++] = b.face_normals[i];
    for (int i = 0; i < a.edge_count; ++i) {
        for (int j = 0; j < b.edge_count; ++j) {
            const rp_vec3 cross = vcross(a.edge_directions[i], b.edge_directions[j]);
            if (vlen2(cross) > 1e-10f) axes[axis_count++] = vnorm(cross);
        }
    }

    float best_separation = -FLT_MAX;
    rp_vec3 best_axis = v3(0, 1, 0);
    for (int i = 0; i < axis_count; ++i) {
        float min_a, max_a, min_b, max_b;
        project_poly(&a, axes[i], &min_a, &max_a);
        project_poly(&b, axes[i], &min_b, &max_b);
        const float toward_b = min_b - max_a;
        const float toward_a = min_a - max_b;
        const float separation = fmaxf(toward_a, toward_b);
        if (separation > margin) return 0;
        if (separation > best_separation) {
            best_separation = separation;
            best_axis = toward_b >= toward_a ? axes[i] : vneg(axes[i]);
        }
    }

    int reference_is_a = 1;
    int reference_face = 0;
    float reference_alignment = -FLT_MAX;
    for (int i = 0; i < a.face_count; ++i) {
        const float alignment = vdot(a.face_normals[i], best_axis);
        if (alignment > reference_alignment) {
            reference_alignment = alignment;
            reference_face = i;
        }
    }
    float other_alignment = -FLT_MAX;
    int other_face = 0;
    for (int i = 0; i < b.face_count; ++i) {
        const float alignment = vdot(b.face_normals[i], vneg(best_axis));
        if (alignment > other_alignment) {
            other_alignment = alignment;
            other_face = i;
        }
    }
    if (other_alignment > reference_alignment + 1e-4f) {
        reference_is_a = 0;
        reference_face = other_face;
    }

    const rp_poly* reference = reference_is_a ? &a : &b;
    const rp_poly* incident = reference_is_a ? &b : &a;
    const rp_vec3 reference_normal = reference_is_a ? best_axis : vneg(best_axis);
    const int* ref_indices = reference->face_vertices[reference_face];
    const int ref_size = reference->face_size[reference_face];
    const rp_vec3 ref_point = reference->vertices[ref_indices[0]];
    const float plane = vdot(ref_point, reference_normal);
    int incident_face = 0;
    float incident_alignment = FLT_MAX;
    for (int i = 0; i < incident->face_count; ++i) {
        const float alignment = vdot(incident->face_normals[i], reference_normal);
        if (alignment < incident_alignment) {
            incident_alignment = alignment;
            incident_face = i;
        }
    }

    rp_vec3 polygon[16], clipped[16];
    const int* incident_indices = incident->face_vertices[incident_face];
    int count = incident->face_size[incident_face];
    for (int i = 0; i < count; ++i) polygon[i] = incident->vertices[incident_indices[i]];
    rp_vec3 reference_center = v3(0, 0, 0);
    for (int i = 0; i < ref_size; ++i) {
        reference_center = vadd(reference_center, reference->vertices[ref_indices[i]]);
    }
    reference_center = vmul(reference_center, 1.0f / (float)ref_size);
    for (int i = 0; i < ref_size && count > 0; ++i) {
        const rp_vec3 edge_start = reference->vertices[ref_indices[i]];
        const rp_vec3 edge_end = reference->vertices[ref_indices[(i + 1) % ref_size]];
        rp_vec3 side_normal = vnorm(vcross(vsub(edge_end, edge_start), reference_normal));
        if (vdot(vsub(reference_center, edge_start), side_normal) > 0.0f) {
            side_normal = vneg(side_normal);
        }
        count = clip_poly(polygon, count, side_normal, vdot(edge_start, side_normal), clipped);
        memcpy(polygon, clipped, (size_t)count * sizeof(rp_vec3));
    }

    rp_vec3 points[16];
    float separations[16];
    int point_count = 0;
    for (int i = 0; i < count; ++i) {
        const float separation = vdot(polygon[i], reference_normal) - plane;
        if (separation > margin) continue;
        points[point_count] = vsub(
            polygon[i], vmul(reference_normal, separation * 0.5f));
        separations[point_count] = separation;
        point_count++;
    }
    if (point_count > 0) {
        out->normal = best_axis;
        reduce_points(points, separations, point_count, best_axis, out);
        return 1;
    }

    rp_vec3 support_a = a.vertices[0], support_b = b.vertices[0];
    float maximum_a = vdot(support_a, best_axis);
    float minimum_b = vdot(support_b, best_axis);
    for (int i = 1; i < a.vertex_count; ++i) {
        const float projection = vdot(a.vertices[i], best_axis);
        if (projection > maximum_a) { maximum_a = projection; support_a = a.vertices[i]; }
    }
    for (int i = 1; i < b.vertex_count; ++i) {
        const float projection = vdot(b.vertices[i], best_axis);
        if (projection < minimum_b) { minimum_b = projection; support_b = b.vertices[i]; }
    }
    out->normal = best_axis;
    out->count = 1;
    out->point[0] = vmul(vadd(support_a, support_b), 0.5f);
    out->sep[0] = best_separation;
    return 1;
}

static int poly_ball_contact(
    const rp_body* poly_body, const rp_body* ball, float margin, rp_manifold* out) {
    rp_poly poly;
    build_poly(poly_body, &poly);
    rp_vec3 closest = v3(0, 0, 0);
    float closest_distance2 = FLT_MAX;
    int inside = 1;
    int nearest_face = 0;
    float nearest_inside_distance = FLT_MAX;
    for (int face = 0; face < poly.face_count; ++face) {
        const int* indices = poly.face_vertices[face];
        const rp_vec3 face_point = poly.vertices[indices[0]];
        const rp_vec3 normal = poly.face_normals[face];
        const float signed_distance = vdot(vsub(ball->pos, face_point), normal);
        if (signed_distance > 0.0f) inside = 0;
        if (-signed_distance < nearest_inside_distance) {
            nearest_inside_distance = -signed_distance;
            nearest_face = face;
        }
        for (int i = 1; i + 1 < poly.face_size[face]; ++i) {
            const rp_vec3 point = closest_point_triangle(
                ball->pos, face_point,
                poly.vertices[indices[i]], poly.vertices[indices[i + 1]]);
            const float distance2 = vlen2(vsub(ball->pos, point));
            if (distance2 < closest_distance2) {
                closest_distance2 = distance2;
                closest = point;
            }
        }
    }

    const float radius = ball->half.x;
    rp_vec3 normal;
    float separation;
    if (inside) {
        normal = poly.face_normals[nearest_face];
        separation = -nearest_inside_distance - radius;
    } else {
        const float distance = sqrtf(closest_distance2);
        separation = distance - radius;
        if (separation > margin || distance < 1e-8f) return 0;
        normal = vmul(vsub(ball->pos, closest), 1.0f / distance);
    }
    if (separation > margin) return 0;
    const rp_vec3 sphere_point = vsub(ball->pos, vmul(normal, radius));
    out->normal = normal;
    out->count = 1;
    out->point[0] = vmul(vadd(closest, sphere_point), 0.5f);
    out->sep[0] = separation;
    return 1;
}

static int wedge_triangle_contact(
    const rp_body* body, rp_vec3 a, rp_vec3 b, rp_vec3 c,
    float margin, rp_manifold* out) {
    rp_poly poly;
    build_poly(body, &poly);
    const rp_vec3 triangle_edges[3] = {
        vsub(b, a), vsub(c, b), vsub(a, c)
    };
    rp_vec3 axes[32];
    int axis_count = 0;
    for (int face = 0; face < poly.face_count; ++face) {
        axes[axis_count++] = poly.face_normals[face];
    }
    const rp_vec3 triangle_normal = vnorm(vcross(triangle_edges[0], vsub(c, a)));
    if (vlen2(triangle_normal) < 0.5f) return 0;
    axes[axis_count++] = triangle_normal;
    for (int edge = 0; edge < poly.edge_count; ++edge) {
        for (int triangle_edge = 0; triangle_edge < 3; ++triangle_edge) {
            const rp_vec3 axis = vcross(
                poly.edge_directions[edge], triangle_edges[triangle_edge]);
            if (vlen2(axis) > 1e-10f) axes[axis_count++] = vnorm(axis);
        }
    }

    const rp_vec3 triangle_vertices[3] = { a, b, c };
    float best_separation = -FLT_MAX;
    rp_vec3 best_axis = triangle_normal;
    for (int axis_index = 0; axis_index < axis_count; ++axis_index) {
        const rp_vec3 axis = axes[axis_index];
        float poly_min = vdot(poly.vertices[0], axis);
        float poly_max = poly_min;
        for (int i = 1; i < poly.vertex_count; ++i) {
            const float projection = vdot(poly.vertices[i], axis);
            poly_min = fminf(poly_min, projection);
            poly_max = fmaxf(poly_max, projection);
        }
        float triangle_min = vdot(triangle_vertices[0], axis);
        float triangle_max = triangle_min;
        for (int i = 1; i < 3; ++i) {
            const float projection = vdot(triangle_vertices[i], axis);
            triangle_min = fminf(triangle_min, projection);
            triangle_max = fmaxf(triangle_max, projection);
        }
        const float toward_triangle = triangle_min - poly_max;
        const float toward_body = poly_min - triangle_max;
        const float separation = fmaxf(toward_triangle, toward_body);
        if (separation > margin) return 0;
        if (separation > best_separation) {
            best_separation = separation;
            best_axis = toward_triangle >= toward_body ? axis : vneg(axis);
        }
    }

    int face_index = -1;
    float face_alignment = 0.98f;
    for (int face = 0; face < poly.face_count; ++face) {
        const float alignment = vdot(poly.face_normals[face], best_axis);
        if (alignment > face_alignment) {
            face_alignment = alignment;
            face_index = face;
        }
    }
    if (face_index >= 0) {
        const int* face = poly.face_vertices[face_index];
        const int face_size = poly.face_size[face_index];
        const rp_vec3 face_point = poly.vertices[face[0]];
        const float plane = vdot(face_point, best_axis);
        rp_vec3 polygon[16] = { a, b, c };
        rp_vec3 clipped[16];
        int count = 3;
        rp_vec3 face_center = v3(0, 0, 0);
        for (int i = 0; i < face_size; ++i) {
            face_center = vadd(face_center, poly.vertices[face[i]]);
        }
        face_center = vmul(face_center, 1.0f / (float)face_size);
        for (int i = 0; i < face_size && count > 0; ++i) {
            const rp_vec3 edge_start = poly.vertices[face[i]];
            const rp_vec3 edge_end = poly.vertices[face[(i + 1) % face_size]];
            rp_vec3 side_normal = vnorm(vcross(vsub(edge_end, edge_start), best_axis));
            if (vdot(vsub(face_center, edge_start), side_normal) > 0.0f) {
                side_normal = vneg(side_normal);
            }
            count = clip_poly(polygon, count, side_normal,
                vdot(edge_start, side_normal), clipped);
            memcpy(polygon, clipped, (size_t)count * sizeof(rp_vec3));
        }
        rp_vec3 points[16];
        float separations[16];
        int point_count = 0;
        for (int i = 0; i < count; ++i) {
            const float separation = vdot(polygon[i], best_axis) - plane;
            if (separation > margin) continue;
            points[point_count] = vsub(polygon[i], vmul(best_axis, separation * 0.5f));
            separations[point_count] = separation;
            point_count++;
        }
        if (point_count > 0) {
            out->normal = best_axis;
            reduce_points(points, separations, point_count, best_axis, out);
            return 1;
        }
    }

    float support_projection = -FLT_MAX;
    rp_vec3 support = poly.vertices[0];
    for (int i = 0; i < poly.vertex_count; ++i) {
        const float projection = vdot(poly.vertices[i], best_axis);
        if (projection > support_projection) {
            support_projection = projection;
            support = poly.vertices[i];
        }
    }
    const rp_vec3 triangle_point = closest_point_triangle(support, a, b, c);
    out->normal = best_axis;
    out->count = 1;
    out->point[0] = vmul(vadd(support, triangle_point), 0.5f);
    out->sep[0] = best_separation;
    return 1;
}

static int triangle_contact(
    const rp_body* body, rp_vec3 a, rp_vec3 b, rp_vec3 c,
    float margin, int make_face_manifold, rp_manifold* out) {
    rp_vec3 triangle_normal = vnorm(vcross(vsub(b, a), vsub(c, a)));
    if (vlen2(triangle_normal) < 0.5f) return 0;
    if (body->shape == RP_BALL) {
        rp_vec3 point = closest_point_triangle(body->pos, a, b, c);
        rp_vec3 delta = vsub(point, body->pos);
        float distance = vlen(delta);
        float separation = distance - body->half.x;
        if (separation > margin) return 0;
        rp_vec3 normal = distance > 1e-7f
            ? vmul(delta, 1.0f / distance)
            : vmul(triangle_normal,
                vdot(triangle_normal, vsub(vmul(vadd(vadd(a, b), c), 1.0f / 3.0f),
                    body->pos)) >= 0.0f ? 1.0f : -1.0f);
        out->normal = normal;
        out->count = 1;
        out->point[0] = vmul(vadd(point, vsub(body->pos, vmul(normal, body->half.x))), 0.5f);
        out->sep[0] = separation;
        return 1;
    }
    if (body->shape == RP_WEDGE) {
        return wedge_triangle_contact(body, a, b, c, margin, out);
    }

    rp_vec3 edges[3] = { vsub(b, a), vsub(c, b), vsub(a, c) };
    rp_vec3 axes[13];
    int axis_count = 0;
    axes[axis_count++] = body->ax[0];
    axes[axis_count++] = body->ax[1];
    axes[axis_count++] = body->ax[2];
    axes[axis_count++] = triangle_normal;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            rp_vec3 axis = vcross(body->ax[i], edges[j]);
            if (vlen2(axis) > 1e-10f) axes[axis_count++] = vnorm(axis);
        }
    }
    float best_separation = -FLT_MAX;
    rp_vec3 best_axis = triangle_normal;
    rp_vec3 vertices[3] = { a, b, c };
    for (int i = 0; i < axis_count; ++i) {
        rp_vec3 axis = axes[i];
        float center = vdot(body->pos, axis);
        float radius = body->half.x * fabsf(vdot(body->ax[0], axis)) +
            body->half.y * fabsf(vdot(body->ax[1], axis)) +
            body->half.z * fabsf(vdot(body->ax[2], axis));
        float triangle_min = vdot(vertices[0], axis);
        float triangle_max = triangle_min;
        for (int j = 1; j < 3; ++j) {
            float projection = vdot(vertices[j], axis);
            triangle_min = fminf(triangle_min, projection);
            triangle_max = fmaxf(triangle_max, projection);
        }
        float separation = fmaxf(triangle_min - (center + radius),
            (center - radius) - triangle_max);
        if (separation > margin) return 0;
        if (separation > best_separation) {
            best_separation = separation;
            best_axis = axis;
        }
    }
    rp_vec3 centroid = vmul(vadd(vadd(a, b), c), 1.0f / 3.0f);
    if (vdot(vsub(centroid, body->pos), best_axis) < 0.0f) {
        best_axis = vneg(best_axis);
    }
    rp_vec3 support = body->pos;
    int face_axis = -1;
    float face_sign = 1.0f;
    for (int i = 0; i < 3; ++i) {
        float alignment = vdot(body->ax[i], best_axis);
        if (fabsf(alignment) > 0.98f) {
            face_axis = i;
            face_sign = alignment < 0.0f ? -1.0f : 1.0f;
            support = vadd(support, vmul(body->ax[i], face_sign * vget(body->half, i)));
            break;
        }
    }
    if (face_axis < 0) {
        for (int i = 0; i < 3; ++i) {
            float sign = vdot(body->ax[i], best_axis) < 0.0f ? -1.0f : 1.0f;
            support = vadd(support, vmul(body->ax[i], sign * vget(body->half, i)));
        }
    }

    if (make_face_manifold && face_axis >= 0) {
        const int side_u = (face_axis + 1) % 3;
        const int side_v = (face_axis + 2) % 3;
        rp_vec3 poly[16] = { a, b, c };
        rp_vec3 clipped[16];
        int count = 3;
        const int side_axes[2] = { side_u, side_v };
        for (int side = 0; side < 2; ++side) {
            const int axis = side_axes[side];
            const rp_vec3 direction = body->ax[axis];
            const float center = vdot(body->pos, direction);
            const float extent = vget(body->half, axis);
            count = clip_poly(poly, count, direction, center + extent, clipped);
            count = clip_poly(clipped, count, vneg(direction), -center + extent, poly);
            if (count == 0) break;
        }
        if (count > 0) {
            const rp_vec3 face_normal = vmul(body->ax[face_axis], face_sign);
            const float face_plane = vdot(body->pos, face_normal) +
                vget(body->half, face_axis);
            rp_vec3 points[16];
            float separations[16];
            for (int i = 0; i < count; ++i) {
                const float distance = vdot(poly[i], face_normal) - face_plane;
                const rp_vec3 on_box = vsub(poly[i], vmul(face_normal, distance));
                points[i] = vmul(vadd(poly[i], on_box), 0.5f);
                separations[i] = best_separation;
            }
            out->normal = best_axis;
            reduce_points(points, separations, count, out->normal, out);
            return 1;
        }
    }

    rp_vec3 point = closest_point_triangle(support, a, b, c);
    out->normal = best_axis;
    out->count = 1;
    out->point[0] = vmul(vadd(support, point), 0.5f);
    out->sep[0] = best_separation;
    return 1;
}

static int dispatch(const rp_body* A, const rp_body* Bb, float margin, rp_manifold* m) {
    if (A->shape == RP_BOX && Bb->shape == RP_BOX) return box_box(A, Bb, margin, m);
    if (is_poly_shape(A->shape) && is_poly_shape(Bb->shape)) {
        return poly_poly_contact(A, Bb, margin, m);
    }
    if (A->shape == RP_BOX && Bb->shape == RP_BALL) return box_ball(A, Bb, margin, m);
    if (A->shape == RP_WEDGE && Bb->shape == RP_BALL) {
        return poly_ball_contact(A, Bb, margin, m);
    }
    if (A->shape == RP_BALL && Bb->shape == RP_BOX) {
        if (!box_ball(Bb, A, margin, m)) return 0;
        m->normal = vneg(m->normal);
        return 1;
    }
    if (A->shape == RP_BALL && Bb->shape == RP_WEDGE) {
        if (!poly_ball_contact(Bb, A, margin, m)) return 0;
        m->normal = vneg(m->normal);
        return 1;
    }
    return ball_ball(A, Bb, margin, m);
}

/* ================================================================== contact generation */

static int pair_filter(const rp_body* a, const rp_body* b) {
    if (!a->can_collide || !b->can_collide) return 0;
    if (!((a->mask >> b->group) & 1u) || !((b->mask >> a->group) & 1u)) return 0;
    return 1;
}

static uint64_t pair_key(int a, int b) { return ((uint64_t)(uint32_t)a << 32) | (uint32_t)b; }

static int cmp_sweep(const void* x, const void* y) {
    float a = ((const rp_sweep_entry*)x)->x, b = ((const rp_sweep_entry*)y)->x;
    return (a > b) - (a < b);
}
static int cmp_contact(const void* x, const void* y) {
    const rp_contact* a = (const rp_contact*)x; const rp_contact* b = (const rp_contact*)y;
    uint64_t ka = pair_key(a->a, a->b), kb = pair_key(b->a, b->b);
    return (ka > kb) - (ka < kb);
}

static void add_contacts(rp_world* w, int ia, int ib, const rp_manifold* m) {
    const rp_body* A = &w->bodies[ia];
    const rp_body* Bb = &w->bodies[ib];
    float fw = A->fweight + Bb->fweight, ew = A->eweight + Bb->eweight;
    float fr = (A->friction * A->fweight + Bb->friction * Bb->fweight) / fw;
    float el = (A->elasticity * A->eweight + Bb->elasticity * Bb->eweight) / ew;
    if (!A->anchored && m->normal.y < -0.5f) B(w, ia)->grounded = 1;
    if (!Bb->anchored && m->normal.y > 0.5f) B(w, ib)->grounded = 1;
    for (int i = 0; i < m->count; ++i) {
        GROW(w->contacts, w->contact_count, w->contact_cap, rp_contact);
        rp_contact* c = &w->contacts[w->contact_count++];
        memset(c, 0, sizeof *c);
        c->a = ia; c->b = ib;
        c->normal = m->normal;
        c->point = m->point[i];
        c->sep = m->sep[i];
        c->friction = fr;
        c->elasticity = el;
        rp_vec3 r = vsub(c->point, A->pos);
        c->local_a = v3(vdot(r, A->ax[0]), vdot(r, A->ax[1]), vdot(r, A->ax[2]));
    }
}

static void add_triangle_contact(
    rp_world* w, int ia, int ib, const rp_manifold* manifold,
    int reduce_manifold) {
    const rp_body* body_a = &w->bodies[ia];
    const rp_body* body = body_a;
    if (body->shape == RP_HEIGHTFIELD || body->shape == RP_TRIANGLE_MESH) {
        body = &w->bodies[ib];
    }
    float min_dimension = 2.0f * fminf3(body->half.x, body->half.y, body->half.z);
    float merge_distance = fmaxf(0.025f, min_dimension * 0.1f);
    float merge_distance2 = merge_distance * merge_distance;
    if (!reduce_manifold) {
        int pair_contacts = 0;
        for (int i = 0; i < w->contact_count; ++i) {
            rp_contact* contact = &w->contacts[i];
            if (contact->a != ia || contact->b != ib) continue;
            pair_contacts++;
            if (vdot(contact->normal, manifold->normal) < 0.97f ||
                vlen2(vsub(contact->point, manifold->point[0])) > merge_distance2) {
                continue;
            }
            if (manifold->sep[0] < contact->sep) {
                contact->point = manifold->point[0];
                contact->sep = manifold->sep[0];
                rp_vec3 relative = vsub(contact->point, body_a->pos);
                contact->local_a = v3(
                    vdot(relative, body_a->ax[0]),
                    vdot(relative, body_a->ax[1]),
                    vdot(relative, body_a->ax[2]));
            }
            return;
        }
        if (pair_contacts < RP_MAX_TRI_CONTACTS) add_contacts(w, ia, ib, manifold);
        return;
    }

    rp_vec3 points[RP_MAX_TRI_CONTACTS + 4];
    float separations[RP_MAX_TRI_CONTACTS + 4];
    int point_count = 0;
    int cluster_count = 0;
    int pair_contacts = 0;
    for (int i = 0; i < w->contact_count; ++i) {
        const rp_contact* contact = &w->contacts[i];
        if (contact->a != ia || contact->b != ib) continue;
        pair_contacts++;
        if (vdot(contact->normal, manifold->normal) < 0.97f) continue;
        points[point_count] = contact->point;
        separations[point_count] = contact->sep;
        point_count++;
        cluster_count++;
    }
    for (int point_index = 0; point_index < manifold->count; ++point_index) {
        int merged = -1;
        for (int i = 0; i < point_count; ++i) {
            if (vlen2(vsub(points[i], manifold->point[point_index])) <= merge_distance2) {
                merged = i;
                break;
            }
        }
        if (merged >= 0) {
            if (manifold->sep[point_index] < separations[merged]) {
                points[merged] = manifold->point[point_index];
                separations[merged] = manifold->sep[point_index];
            }
        } else if (point_count < (int)(sizeof points / sizeof points[0])) {
            points[point_count] = manifold->point[point_index];
            separations[point_count] = manifold->sep[point_index];
            point_count++;
        }
    }
    if (point_count == 0) return;

    rp_manifold reduced;
    memset(&reduced, 0, sizeof reduced);
    reduced.normal = manifold->normal;
    reduce_points(points, separations, point_count, reduced.normal, &reduced);
    const int other_pair_contacts = pair_contacts - cluster_count;
    if (other_pair_contacts + reduced.count > RP_MAX_TRI_CONTACTS) {
        reduced.count = RP_MAX_TRI_CONTACTS - other_pair_contacts;
    }

    int write = 0;
    for (int read = 0; read < w->contact_count; ++read) {
        const rp_contact* contact = &w->contacts[read];
        if (contact->a == ia && contact->b == ib &&
            vdot(contact->normal, manifold->normal) >= 0.97f) {
            continue;
        }
        if (write != read) w->contacts[write] = *contact;
        write++;
    }
    w->contact_count = write;
    if (reduced.count > 0) add_contacts(w, ia, ib, &reduced);
}

static int heightfield_contacts(
    rp_world* w, int ia, int ib, float dt, float margin) {
    const rp_body* A = &w->bodies[ia];
    int terrain_id = A->shape == RP_HEIGHTFIELD ? ia : ib;
    int body_id = terrain_id == ia ? ib : ia;
    const rp_body* terrain = &w->bodies[terrain_id];
    const rp_body* body = &w->bodies[body_id];
    rp_body query;
    memset(&query, 0, sizeof query);
    make_swept_query(body, dt, margin, &query);
    const float contact_margin = margin + body_angular_travel(body, dt);
    uint32_t min_x, max_x, min_z, max_z;
    if (!heightfield_cell_range(terrain, &query, &min_x, &max_x, &min_z, &max_z)) {
        return 0;
    }

    int added = 0;
    for (uint32_t z = min_z; z <= max_z; ++z) {
        for (uint32_t x = min_x; x <= max_x; ++x) {
            rp_vec3 p00 = heightfield_vertex(terrain, x, z);
            rp_vec3 p10 = heightfield_vertex(terrain, x + 1, z);
            rp_vec3 p01 = heightfield_vertex(terrain, x, z + 1);
            rp_vec3 p11 = heightfield_vertex(terrain, x + 1, z + 1);
            rp_vec3 triangles[2][3] = {
                { p00, p10, p01 },
                { p10, p11, p01 }
            };
            for (int triangle = 0; triangle < 2; ++triangle) {
                rp_manifold manifold;
                if (!triangle_contact(body, triangles[triangle][0], triangles[triangle][1],
                        triangles[triangle][2], contact_margin, 0, &manifold)) continue;
                if (body_id != ia) manifold.normal = vneg(manifold.normal);
                add_triangle_contact(w, ia, ib, &manifold, body->shape == RP_WEDGE);
                added = 1;
            }
        }
    }
    return added;
}

static int heightfield_world_y(
    const rp_body* terrain, float x, float z, float* world_y) {
    float u, v;
    if (!heightfield_world_to_grid(terrain, v3(x, 0.0f, z), &u, &v) ||
        u < 0.0f || u > 1.0f || v < 0.0f || v > 1.0f) return 0;
    float height = heightfield_sample(terrain, u, v);
    rp_vec3 point = vadd(terrain->heightfield_origin, terrain->pos);
    point = vadd(point, vmul(terrain->heightfield_axis_u, u));
    point = vadd(point, vmul(terrain->heightfield_axis_v, v));
    point = vadd(point, vmul(terrain->heightfield_axis_height, height));
    *world_y = point.y;
    return isfinite(*world_y);
}

static int heightfield_is_world_horizontal(const rp_body* terrain) {
    const float tolerance = 1e-5f;
    return fabsf(terrain->heightfield_axis_u.y) <= tolerance &&
        fabsf(terrain->heightfield_axis_v.y) <= tolerance &&
        fabsf(terrain->heightfield_axis_height.x) <= tolerance &&
        fabsf(terrain->heightfield_axis_height.z) <= tolerance &&
        fabsf(terrain->heightfield_axis_height.y) > tolerance;
}

static void project_grounded_heightfields(rp_world* w) {
    for (int i = 0; i < w->slots; ++i) {
        rp_body* body = &w->bodies[i];
        if (!body->alive || body->anchored || !body->grounded ||
            !body->has_contact) continue;
        float lowest_y = body->pos.y - body->half.y;
        rp_vec3 lowest_point = body->pos;
        if (body->shape == RP_WEDGE) {
            rp_vec3 vertices[6];
            wedge_local_vertices(body, vertices);
            lowest_y = FLT_MAX;
            for (int vertex = 0; vertex < 6; ++vertex) {
                const rp_vec3 point = vadd(
                    body->pos, rp_quat_rotate(body->rot, vertices[vertex]));
                if (point.y < lowest_y) {
                    lowest_y = point.y;
                    lowest_point = point;
                }
            }
        } else if (body->shape != RP_BALL) {
            lowest_y = FLT_MAX;
            for (int x = -1; x <= 1; x += 2) {
                for (int y = -1; y <= 1; y += 2) {
                    for (int z = -1; z <= 1; z += 2) {
                        rp_vec3 point = body->pos;
                        point = vadd(point, vmul(body->ax[0], body->half.x * (float)x));
                        point = vadd(point, vmul(body->ax[1], body->half.y * (float)y));
                        point = vadd(point, vmul(body->ax[2], body->half.z * (float)z));
                        if (point.y < lowest_y) {
                            lowest_y = point.y;
                            lowest_point = point;
                        }
                    }
                }
            }
        }
        for (int terrain_id = 0; terrain_id < w->slots; ++terrain_id) {
            const rp_body* terrain = &w->bodies[terrain_id];
            if (!terrain->alive || terrain->shape != RP_HEIGHTFIELD ||
                !heightfield_is_world_horizontal(terrain)) continue;
            float surface_y;
            if (!heightfield_world_y(
                    terrain, lowest_point.x, lowest_point.z, &surface_y)) continue;
            float correction = surface_y - lowest_y;
            if (correction <= RP_SLOP || correction > RP_MARGIN * 3.0f) continue;
            body->pos.y += correction;
            update_derived(body);
            if (correction > 0.0f && body->vel.y < 0.0f &&
                fabsf(body->vel.y) < 1.0f) body->vel.y = 0.0f;
        }
    }
}

static int mesh_bounds_overlap(
    rp_vec3 left_lo, rp_vec3 left_hi, rp_vec3 right_lo, rp_vec3 right_hi) {
    return left_hi.x >= right_lo.x && left_lo.x <= right_hi.x &&
        left_hi.y >= right_lo.y && left_lo.y <= right_hi.y &&
        left_hi.z >= right_lo.z && left_lo.z <= right_hi.z;
}

static void mesh_world_bounds_to_local(
    const rp_body* mesh, rp_vec3 world_lo, rp_vec3 world_hi,
    rp_vec3* local_lo, rp_vec3* local_hi) {
    const rp_quat inverse = {
        -mesh->rot.x, -mesh->rot.y, -mesh->rot.z, mesh->rot.w
    };
    *local_lo = v3(FLT_MAX, FLT_MAX, FLT_MAX);
    *local_hi = v3(-FLT_MAX, -FLT_MAX, -FLT_MAX);
    for (int corner = 0; corner < 8; ++corner) {
        const rp_vec3 world = v3(
            (corner & 1) ? world_hi.x : world_lo.x,
            (corner & 2) ? world_hi.y : world_lo.y,
            (corner & 4) ? world_hi.z : world_lo.z);
        const rp_vec3 local = rp_quat_rotate(
            inverse, vsub(world, mesh->pos));
        local_lo->x = fminf(local_lo->x, local.x);
        local_lo->y = fminf(local_lo->y, local.y);
        local_lo->z = fminf(local_lo->z, local.z);
        local_hi->x = fmaxf(local_hi->x, local.x);
        local_hi->y = fmaxf(local_hi->y, local.y);
        local_hi->z = fmaxf(local_hi->z, local.z);
    }
}

static int triangle_mesh_contacts(
    rp_world* w, int ia, int ib, float dt, float margin) {
    const rp_body* A = &w->bodies[ia];
    int mesh_id = A->shape == RP_TRIANGLE_MESH ? ia : ib;
    int body_id = mesh_id == ia ? ib : ia;
    const rp_body* mesh = &w->bodies[mesh_id];
    const rp_body* body = &w->bodies[body_id];
    rp_body query;
    memset(&query, 0, sizeof query);
    make_swept_query(body, dt, margin, &query);
    const float contact_margin = margin + body_angular_travel(body, dt);
    rp_vec3 local_lo, local_hi;
    mesh_world_bounds_to_local(mesh, query.lo, query.hi, &local_lo, &local_hi);
    uint32_t stack[RP_MESH_BVH_STACK_CAPACITY];
    uint32_t stack_count = 0;
    if (mesh->mesh_bvh_node_count > 0) stack[stack_count++] = 0;
    int added = 0;
    while (stack_count > 0) {
        const rp_mesh_bvh_node* node =
            &mesh->mesh_bvh_nodes[stack[--stack_count]];
        if (!mesh_bounds_overlap(local_lo, local_hi, node->lo, node->hi)) continue;
        if (node->count == 0) {
            stack[stack_count++] = node->left;
            stack[stack_count++] = node->right;
            continue;
        }
        for (uint32_t item = node->first; item < node->first + node->count; ++item) {
            const uint32_t triangle = mesh->mesh_triangle_order[item];
            const uint32_t first = triangle * 3;
            rp_vec3 a = vadd(mesh->pos, rp_quat_rotate(
                mesh->rot, mesh->mesh_vertices[mesh->mesh_indices[first]]));
            rp_vec3 b = vadd(mesh->pos, rp_quat_rotate(
                mesh->rot, mesh->mesh_vertices[mesh->mesh_indices[first + 1]]));
            rp_vec3 c = vadd(mesh->pos, rp_quat_rotate(
                mesh->rot, mesh->mesh_vertices[mesh->mesh_indices[first + 2]]));
            rp_manifold manifold;
            if (!triangle_contact(body, a, b, c, contact_margin, 1, &manifold)) continue;
            if (body_id != ia) manifold.normal = vneg(manifold.normal);
            add_triangle_contact(w, ia, ib, &manifold, 1);
            added = 1;
        }
    }
    return added;
}

/* copy accumulated impulses from last step's matching contact */
static void warm_match(rp_world* w, int first_new) {
    if (w->prev_count == 0) return;
    for (int i = first_new; i < w->contact_count; ++i) {
        rp_contact* c = &w->contacts[i];
        uint64_t key = pair_key(c->a, c->b);
        int lo = 0, hi = w->prev_count;
        while (lo < hi) {
            int mid = (lo + hi) / 2;
            if (pair_key(w->prev[mid].a, w->prev[mid].b) < key) lo = mid + 1; else hi = mid;
        }
        const rp_body* A = &w->bodies[c->a];
        const rp_body* Bb = &w->bodies[c->b];
        float thr = 0.35f * fminf(fminf3(A->half.x, A->half.y, A->half.z),
                                  fminf3(Bb->half.x, Bb->half.y, Bb->half.z));
        thr = fmaxf(thr, 0.02f);
        float best = thr * thr; int found = -1;
        for (int k = lo; k < w->prev_count && pair_key(w->prev[k].a, w->prev[k].b) == key; ++k) {
            float d = vlen2(vsub(w->prev[k].local_a, c->local_a));
            if (d < best) { best = d; found = k; }
        }
        if (found >= 0) {
            const rp_contact* p = &w->prev[found];
            c->jn = p->jn;
            c->jt_world = p->jt_world;
        }
    }
}

static void generate_contacts(rp_world* w, float dt) {
    w->contact_count = 0;

    /* compact the sweep list and refresh fat AABBs */
    int n = 0;
    for (int i = 0; i < w->order_count; ++i) {
        int id = w->order[i].id;
        rp_body* b = &w->bodies[id];
        if (!b->alive) continue;
        float grow = RP_MARGIN + (b->anchored || b->sleeping ? 0.0f :
            vlen(b->vel) * dt + body_angular_travel(b, dt));
        b->flo = vsub(b->lo, v3(grow, grow, grow));
        b->fhi = vadd(b->hi, v3(grow, grow, grow));
        w->order[n].id = id;
        w->order[n].x = b->flo.x;
        n++;
    }
    w->order_count = n;
    if (w->order_dirty) {
        qsort(w->order, (size_t)n, sizeof(rp_sweep_entry), cmp_sweep);
        w->order_dirty = 0;
    } else {
        for (int i = 1; i < n; ++i) {
            rp_sweep_entry key = w->order[i];
            int j = i - 1;
            while (j >= 0 && w->order[j].x > key.x) { w->order[j + 1] = w->order[j]; --j; }
            w->order[j + 1] = key;
        }
    }

    for (int s = 0; s < w->slots; ++s) {
        if (!w->bodies[s].alive) continue;
        if (!w->bodies[s].sleeping) {
            w->bodies[s].grounded = 0;
            w->bodies[s].has_contact = 0;
        }
    }

    for (int i = 0; i < n; ++i) {
        int ia = w->order[i].id;
        rp_body* A = &w->bodies[ia];
        float maxx = A->fhi.x;
        for (int j = i + 1; j < n && w->order[j].x <= maxx; ++j) {
            int ib = w->order[j].id;
            rp_body* Bb = &w->bodies[ib];
            int a_idle = A->anchored || A->sleeping;
            int b_idle = Bb->anchored || Bb->sleeping;
            if (a_idle && b_idle) continue;
            if (A->fhi.y < Bb->flo.y || Bb->fhi.y < A->flo.y) continue;
            if (A->fhi.z < Bb->flo.z || Bb->fhi.z < A->flo.z) continue;
            if (!pair_filter(A, Bb)) continue;

            int lo_id = ia < ib ? ia : ib, hi_id = ia < ib ? ib : ia;
            rp_body* P = &w->bodies[lo_id];
            rp_body* Q = &w->bodies[hi_id];

            float rel = vlen(vsub(P->vel, Q->vel));
            float margin = RP_MARGIN + fminf(rel * dt, RP_MAX_SPEC_MARGIN);
            int has_contact = 0;
            if (P->shape == RP_HEIGHTFIELD || Q->shape == RP_HEIGHTFIELD) {
                has_contact = heightfield_contacts(w, lo_id, hi_id, dt, margin);
            } else if (P->shape == RP_TRIANGLE_MESH || Q->shape == RP_TRIANGLE_MESH) {
                has_contact = triangle_mesh_contacts(w, lo_id, hi_id, dt, margin);
            } else {
                rp_manifold m;
                if (dispatch(P, Q, margin, &m)) {
                    add_contacts(w, lo_id, hi_id, &m);
                    has_contact = 1;
                }
            }
            if (!has_contact) continue;

            /* touching something awake wakes the sleeper */
            if (P->sleeping && !Q->anchored) wake(P);
            if (Q->sleeping && !P->anchored) wake(Q);
            P->has_contact = Q->has_contact = 1;
        }
    }
    warm_match(w, 0);
}

/* ================================================================== solver
 *
 * "Soft step" (as in Box2D v3): the step is split into substeps. Every substep:
 * integrate velocities -> warm start ->
 * ONE soft-constraint iteration (with push-out bias) -> integrate positions ->
 * ONE relax iteration (no bias, removes the energy the push-out added).
 * Fast motion increases the substep count and refreshes contacts between them. */

typedef struct { float bias_rate, mass_scale, impulse_scale; } rp_soft;

static rp_soft make_soft(float hertz, float zeta, float h) {
    rp_soft s;
    if (hertz <= 0.0f) { s.bias_rate = 0.0f; s.mass_scale = 1.0f; s.impulse_scale = 0.0f; return s; }
    float omega = 2.0f * RP_PI * hertz;
    float a1 = 2.0f * zeta + h * omega;
    float a2 = h * omega * a1;
    float a3 = 1.0f / (1.0f + a2);
    s.bias_rate = omega / a1;
    s.mass_scale = a2 * a3;
    s.impulse_scale = a3;
    return s;
}

static void tangent_basis(rp_vec3 n, rp_vec3* t1, rp_vec3* t2) {
    rp_vec3 ref = fabsf(n.x) < 0.57735f ? v3(1, 0, 0) : (fabsf(n.y) < 0.57735f ? v3(0, 1, 0) : v3(0, 0, 1));
    *t1 = vnorm(vcross(n, ref));
    *t2 = vcross(n, *t1);
}

static float eff_mass(const rp_body* A, const rp_body* Bb, rp_vec3 ra, rp_vec3 rb, rp_vec3 d) {
    float k = A->inv_mass + Bb->inv_mass;
    rp_vec3 raxd = vcross(ra, d), rbxd = vcross(rb, d);
    k += vdot(vcross(inv_inertia_mul(A, raxd), ra), d);
    k += vdot(vcross(inv_inertia_mul(Bb, rbxd), rb), d);
    return k > 1e-12f ? 1.0f / k : 0.0f;
}

static inline rp_vec3 rel_vel(const rp_body* A, const rp_body* Bb, rp_vec3 ra, rp_vec3 rb) {
    return vsub(vadd(Bb->vel, vcross(Bb->ang, rb)), vadd(A->vel, vcross(A->ang, ra)));
}

static inline void apply_pair(rp_body* A, rp_body* Bb, rp_vec3 ra, rp_vec3 rb, rp_vec3 P) {
    A->vel = vsub(A->vel, vmul(P, A->inv_mass));
    A->ang = vsub(A->ang, inv_inertia_mul(A, vcross(ra, P)));
    Bb->vel = vadd(Bb->vel, vmul(P, Bb->inv_mass));
    Bb->ang = vadd(Bb->ang, inv_inertia_mul(Bb, vcross(rb, P)));
}

static inline rp_quat qconj(rp_quat q) { rp_quat r = { -q.x, -q.y, -q.z, q.w }; return r; }

/* separation of a contact point right now (bodies have moved since the contact was built) */
static float current_sep(const rp_body* A, const rp_body* Bb, const rp_contact* c) {
    rp_vec3 prA = c->ra, prB = c->rb;
    rp_vec3 dpA = v3(0, 0, 0), dpB = v3(0, 0, 0);
    if (A->inv_mass > 0.0f) {
        dpA = vsub(A->pos, A->prev_pos);
        prA = rp_quat_rotate(rp_quat_mul(A->rot, qconj(A->prev_rot)), c->ra);
    }
    if (Bb->inv_mass > 0.0f) {
        dpB = vsub(Bb->pos, Bb->prev_pos);
        prB = rp_quat_rotate(rp_quat_mul(Bb->rot, qconj(Bb->prev_rot)), c->rb);
    }
    rp_vec3 d = vadd(vsub(dpB, dpA), vsub(prB, prA));
    return vdot(d, c->normal) + c->adj_sep;
}

static void prepare_contacts(rp_world* w) {
    for (int i = 0; i < w->contact_count; ++i) {
        rp_contact* c = &w->contacts[i];
        rp_body* A = &w->bodies[c->a];
        rp_body* Bb = &w->bodies[c->b];
        c->ra = vsub(c->point, A->pos);
        c->rb = vsub(c->point, Bb->pos);
        tangent_basis(c->normal, &c->t1, &c->t2);
        c->nmass = eff_mass(A, Bb, c->ra, c->rb, c->normal);
        c->t1mass = eff_mass(A, Bb, c->ra, c->rb, c->t1);
        c->t2mass = eff_mass(A, Bb, c->ra, c->rb, c->t2);
        c->vn_pre = vdot(rel_vel(A, Bb, c->ra, c->rb), c->normal);
        c->adj_sep = c->sep - vdot(vsub(c->rb, c->ra), c->normal);
        c->is_static = (A->inv_mass == 0.0f || Bb->inv_mass == 0.0f);
        /* re-project the stored tangent impulse onto the current basis */
        rp_vec3 jt = vsub(c->jt_world, vmul(c->normal, vdot(c->jt_world, c->normal)));
        c->jt1 = vdot(jt, c->t1);
        c->jt2 = vdot(jt, c->t2);
        c->max_jn = 0.0f;
    }
}

static void warm_start(rp_world* w) {
    for (int i = 0; i < w->contact_count; ++i) {
        rp_contact* c = &w->contacts[i];
        if (c->jn == 0.0f && c->jt1 == 0.0f && c->jt2 == 0.0f) continue;
        rp_vec3 P = vadd(vmul(c->normal, c->jn), vadd(vmul(c->t1, c->jt1), vmul(c->t2, c->jt2)));
        apply_pair(&w->bodies[c->a], &w->bodies[c->b], c->ra, c->rb, P);
    }
}

static void solve_contacts(rp_world* w, float inv_h, rp_soft contact_soft, rp_soft static_soft, int use_bias) {
    for (int i = 0; i < w->contact_count; ++i) {
        rp_contact* c = &w->contacts[i];
        rp_body* A = &w->bodies[c->a];
        rp_body* Bb = &w->bodies[c->b];
        float s = current_sep(A, Bb, c);

        /* normal */
        {
            rp_vec3 rv = rel_vel(A, Bb, c->ra, c->rb);
            float vn = vdot(rv, c->normal);
            float bias = 0.0f, mass_scale = 1.0f, impulse_scale = 0.0f;
            if (s > 0.0f) {
                bias = s * inv_h;                    /* speculative: may close the gap, no more */
            } else if (use_bias) {
                const rp_soft* so = c->is_static ? &static_soft : &contact_soft;
                float se = fminf(0.0f, s + RP_SLOP);
                bias = fmaxf(so->bias_rate * se, -RP_MAX_PUSH);
                mass_scale = so->mass_scale;
                impulse_scale = so->impulse_scale;
            }
            float lambda = -c->nmass * mass_scale * (vn + bias) - impulse_scale * c->jn;
            float nj = fmaxf(c->jn + lambda, 0.0f);
            lambda = nj - c->jn;
            c->jn = nj;
            if (nj > c->max_jn) c->max_jn = nj;
            if (lambda != 0.0f) apply_pair(A, Bb, c->ra, c->rb, vmul(c->normal, lambda));
        }
        /* friction (cone), limited by the normal impulse just computed */
        {
            rp_vec3 rv = rel_vel(A, Bb, c->ra, c->rb);
            float d1 = -vdot(rv, c->t1) * c->t1mass;
            float d2 = -vdot(rv, c->t2) * c->t2mass;
            float n1 = c->jt1 + d1, n2 = c->jt2 + d2;
            float maxf = c->friction * c->jn;
            float mag = sqrtf(n1 * n1 + n2 * n2);
            if (mag > maxf) {
                float k = mag > 1e-12f ? maxf / mag : 0.0f;
                n1 *= k; n2 *= k;
            }
            d1 = n1 - c->jt1; d2 = n2 - c->jt2;
            c->jt1 = n1; c->jt2 = n2;
            if (d1 != 0.0f || d2 != 0.0f)
                apply_pair(A, Bb, c->ra, c->rb, vadd(vmul(c->t1, d1), vmul(c->t2, d2)));
        }
    }
}

static void apply_restitution(rp_world* w) {
    for (int i = 0; i < w->contact_count; ++i) {
        rp_contact* c = &w->contacts[i];
        if (c->elasticity <= 0.0f || c->vn_pre > -RP_BOUNCE_THRESHOLD || c->max_jn <= 0.0f) continue;
        rp_body* A = &w->bodies[c->a];
        rp_body* Bb = &w->bodies[c->b];
        float vn = vdot(rel_vel(A, Bb, c->ra, c->rb), c->normal);
        float lambda = -c->nmass * (vn + c->elasticity * c->vn_pre);
        float nj = fmaxf(c->jn + lambda, 0.0f);
        lambda = nj - c->jn;
        c->jn = nj;
        if (lambda != 0.0f) apply_pair(A, Bb, c->ra, c->rb, vmul(c->normal, lambda));
    }
}

/* ================================================================== sleeping */

static int uf_find(int* p, int x) {
    while (p[x] != x) { p[x] = p[p[x]]; x = p[x]; }
    return x;
}

static void update_sleep(rp_world* w, float dt) {
    if (!w->cfg.allow_sleep) return;
    if (w->island_cap < w->slots) {
        int nc = w->slots + 64;
        w->uf = (int*)realloc(w->uf, (size_t)nc * sizeof(int));
        w->island_min = (float*)realloc(w->island_min, (size_t)nc * sizeof(float));
        w->island_ok = (unsigned char*)realloc(w->island_ok, (size_t)nc);
        if (!w->uf || !w->island_min || !w->island_ok) abort();
        w->island_cap = nc;
    }
    for (int i = 0; i < w->slots; ++i) {
        rp_body* b = &w->bodies[i];
        w->uf[i] = i;
        w->island_min[i] = FLT_MAX;
        w->island_ok[i] = 1;
        if (!b->alive || b->anchored || b->sleeping) continue;
        if (vlen2(b->vel) < RP_SLEEP_LIN * RP_SLEEP_LIN && vlen2(b->ang) < RP_SLEEP_ANG * RP_SLEEP_ANG)
            b->sleep_time += dt;
        else
            b->sleep_time = 0.0f;
    }
    for (int i = 0; i < w->contact_count; ++i) {
        const rp_contact* c = &w->contacts[i];
        const rp_body* A = &w->bodies[c->a];
        const rp_body* Bb = &w->bodies[c->b];
        if (A->anchored || Bb->anchored) continue;
        int ra = uf_find(w->uf, c->a), rb = uf_find(w->uf, c->b);
        if (ra != rb) w->uf[ra] = rb;
    }
    for (int i = 0; i < w->contact_count; ++i) {
        const rp_contact* c = &w->contacts[i];
        if (c->sep >= -0.01f) continue;
        const rp_body* A = &w->bodies[c->a];
        const rp_body* Bb = &w->bodies[c->b];
        if (!A->anchored) w->island_ok[uf_find(w->uf, c->a)] = 0;
        if (!Bb->anchored) w->island_ok[uf_find(w->uf, c->b)] = 0;
    }
    for (int i = 0; i < w->slots; ++i) {
        const rp_body* b = &w->bodies[i];
        if (!b->alive || b->anchored || b->sleeping) continue;
        int r = uf_find(w->uf, i);
        if (b->sleep_time < w->island_min[r]) w->island_min[r] = b->sleep_time;
        if (!b->has_contact) w->island_ok[r] = 0;
    }
    for (int i = 0; i < w->slots; ++i) {
        rp_body* b = &w->bodies[i];
        if (!b->alive || b->anchored || b->sleeping) continue;
        int r = uf_find(w->uf, i);
        if (w->island_ok[r] && w->island_min[r] >= RP_SLEEP_TIME) {
            b->sleeping = 1;
            b->vel = v3(0, 0, 0);
            b->ang = v3(0, 0, 0);
        }
    }
}

/* ================================================================== step */

static int choose_collision_substeps(const rp_world* w, float dt);
static void save_contacts_for_warm_start(rp_world* w);

static void step_internal(rp_world* w, float dt, int adaptive_substeps) {
    for (int i = 0; i < w->slots; ++i) {
        rp_body* b = &w->bodies[i];
        if (!b->alive) continue;
        b->prev_pos = b->pos;
        b->prev_rot = b->rot;
    }

    const int substeps = adaptive_substeps
        ? choose_collision_substeps(w, dt)
        : w->cfg.substeps;
    const int refresh_contacts = substeps > w->cfg.substeps;
    const float h = dt / (float)substeps;
    const float inv_h = 1.0f / h;
    const float hertz = fminf(270.0f, 0.28125f * inv_h);
    const rp_soft contact_soft = make_soft(hertz, 1.0f, h);
    const rp_soft static_soft = make_soft(2.0f * hertz, 1.0f, h);

    for (int sub = 0; sub < substeps; ++sub) {
        if (refresh_contacts || sub == 0) {
            generate_contacts(w, refresh_contacts ? h : dt);
            prepare_contacts(w);
        }

        /* integrate velocities */
        for (int i = 0; i < w->slots; ++i) {
            rp_body* b = &w->bodies[i];
            if (!b->alive || b->anchored || b->sleeping) continue;
            b->vel = vadd(b->vel, vadd(
                vmul(w->cfg.gravity, b->gravity_scale * h),
                vmul(b->force, b->inv_mass * h)));
            b->ang = vadd(b->ang, vmul(inv_inertia_mul(b, b->torque), h));
            b->ang = vmul(b->ang, 1.0f / (1.0f + RP_AIR_ANG_DAMP * h));
            if (b->has_contact) b->ang = vmul(b->ang, 1.0f / (1.0f + RP_CONTACT_ANG_DAMP * h));
            float sp = vlen(b->vel);
            if (sp > RP_MAX_SPEED) b->vel = vmul(b->vel, RP_MAX_SPEED / sp);
            float an = vlen(b->ang);
            if (an > RP_MAX_ANGULAR) b->ang = vmul(b->ang, RP_MAX_ANGULAR / an);
        }

        warm_start(w);
        solve_contacts(w, inv_h, contact_soft, static_soft, 1);

        /* integrate positions */
        for (int i = 0; i < w->slots; ++i) {
            rp_body* b = &w->bodies[i];
            if (!b->alive || b->anchored || b->sleeping) continue;
            b->pos = vadd(b->pos, vmul(b->vel, h));
            rp_quat dq = { b->ang.x * h * 0.5f, b->ang.y * h * 0.5f, b->ang.z * h * 0.5f, 0.0f };
            rp_quat d = rp_quat_mul(dq, b->rot);
            b->rot = qnorm((rp_quat){ b->rot.x + d.x, b->rot.y + d.y, b->rot.z + d.z, b->rot.w + d.w });
            update_derived(b);
        }

        solve_contacts(w, inv_h, contact_soft, static_soft, 0);   /* relax */
        if (refresh_contacts && sub + 1 < substeps) {
            save_contacts_for_warm_start(w);
        }
    }
    apply_restitution(w);

    save_contacts_for_warm_start(w);

    update_sleep(w, dt);
    project_grounded_heightfields(w);
}

static void clear_forces(rp_world* w) {
    for (int i = 0; i < w->slots; ++i) {
        w->bodies[i].force = v3(0, 0, 0);
        w->bodies[i].torque = v3(0, 0, 0);
    }
}

void rp_world_step(rp_world* w, float dt) {
    if (!w || !isfinite(dt) || !(dt > 0.0f)) return;
    step_internal(w, dt, 1);
    clear_forces(w);
}

void rp_world_step_fixed(rp_world* w, float dt) {
    if (!w || !isfinite(dt) || !(dt > 0.0f)) return;
    const float max_step = 1.0f / (4.0f * w->cfg.step_hz);
    float remaining = dt;
    while (remaining > 1e-7f) {
        const float step = fminf(remaining, max_step);
        step_internal(w, step, 0);
        remaining -= step;
    }
    clear_forces(w);
}

void rp_world_update(rp_world* w, float frame_dt) {
    if (!w || !isfinite(frame_dt) || !(frame_dt > 0.0f)) return;
    float step = 1.0f / w->cfg.step_hz;
    w->accumulator += frame_dt;
    float cap = step * (float)w->cfg.max_steps_per_update;
    if (w->accumulator > cap) w->accumulator = cap;
    int ran = 0;
    while (w->accumulator >= step) {
        step_internal(w, step, 1);
        w->accumulator -= step;
        ran++;
    }
    if (ran) clear_forces(w);
}

static int choose_collision_substeps(const rp_world* w, float dt) {
    int steps = w->cfg.substeps;
    for (int i = 0; i < w->slots; ++i) {
        const rp_body* body = &w->bodies[i];
        if (!body->alive || body->anchored || body->sleeping) continue;
        const float minimum_dimension = 2.0f *
            fminf3(body->half.x, body->half.y, body->half.z);
        const float target_travel = fmaxf(0.005f, minimum_dimension * 0.25f);
        const rp_vec3 acceleration = vadd(
            vmul(w->cfg.gravity, body->gravity_scale),
            vmul(body->force, body->inv_mass));
        const float travel = vlen(body->vel) * dt +
            0.5f * vlen(acceleration) * dt * dt +
            body_angular_travel(body, dt);
        if (!isfinite(travel)) return RP_MAX_CCD_SUBSTEPS;
        const float requested = ceilf(travel / target_travel);
        if (requested >= (float)RP_MAX_CCD_SUBSTEPS) {
            return RP_MAX_CCD_SUBSTEPS;
        }
        if ((int)requested > steps) steps = (int)requested;
    }
    return steps;
}

static void save_contacts_for_warm_start(rp_world* w) {
    for (int i = 0; i < w->contact_count; ++i) {
        rp_contact* contact = &w->contacts[i];
        contact->jt_world = vadd(
            vmul(contact->t1, contact->jt1),
            vmul(contact->t2, contact->jt2));
    }
    if (w->contact_count > 0) {
        qsort(w->contacts, (size_t)w->contact_count,
            sizeof(rp_contact), cmp_contact);
    }
    if (w->prev_cap < w->contact_count) {
        int capacity = w->contact_count + 64;
        rp_contact* previous = (rp_contact*)realloc(
            w->prev, (size_t)capacity * sizeof(rp_contact));
        if (!previous) abort();
        w->prev = previous;
        w->prev_cap = capacity;
    }
    if (w->contact_count > 0) {
        memcpy(w->prev, w->contacts,
            (size_t)w->contact_count * sizeof(rp_contact));
    }
    w->prev_count = w->contact_count;
}

/* ================================================================== raycast */

static int ray_box(const rp_body* b, rp_vec3 o, rp_vec3 d, float maxd, float* t_out, rp_vec3* n_out) {
    rp_vec3 rel = vsub(o, b->pos);
    float lo[3] = { vdot(rel, b->ax[0]), vdot(rel, b->ax[1]), vdot(rel, b->ax[2]) };
    float ld[3] = { vdot(d, b->ax[0]), vdot(d, b->ax[1]), vdot(d, b->ax[2]) };
    float h[3] = { b->half.x, b->half.y, b->half.z };
    float tmin = 0.0f, tmax = maxd;
    int axis = -1; float sign = 0;
    for (int i = 0; i < 3; ++i) {
        if (fabsf(ld[i]) < 1e-9f) {
            if (fabsf(lo[i]) > h[i]) return 0;
            continue;
        }
        float t1 = (-h[i] - lo[i]) / ld[i], t2 = (h[i] - lo[i]) / ld[i];
        float sg = -1.0f;
        if (t1 > t2) { float t = t1; t1 = t2; t2 = t; sg = 1.0f; }
        if (t1 > tmin) { tmin = t1; axis = i; sign = sg; }
        if (t2 < tmax) tmax = t2;
        if (tmin > tmax) return 0;
    }
    if (axis < 0) return 0;               /* origin inside the box: no hit */
    *t_out = tmin;
    *n_out = vmul(b->ax[axis], sign);
    return 1;
}

static int ray_poly(const rp_body* body, rp_vec3 origin, rp_vec3 direction,
    float max_distance, float* out_t, rp_vec3* out_normal) {
    rp_poly poly;
    build_poly(body, &poly);
    float enter = 0.0f;
    float exit = max_distance;
    rp_vec3 enter_normal = v3(0, 0, 0);
    for (int face = 0; face < poly.face_count; ++face) {
        const int* indices = poly.face_vertices[face];
        const rp_vec3 normal = poly.face_normals[face];
        const float distance = vdot(vsub(poly.vertices[indices[0]], origin), normal);
        const float denominator = vdot(direction, normal);
        if (fabsf(denominator) < 1e-9f) {
            if (distance < 0.0f) return 0;
            continue;
        }
        const float t = distance / denominator;
        if (denominator < 0.0f) {
            if (t > enter) {
                enter = t;
                enter_normal = normal;
            }
        } else if (t < exit) {
            exit = t;
        }
        if (enter > exit) return 0;
    }
    if (enter_normal.x == 0.0f && enter_normal.y == 0.0f &&
        enter_normal.z == 0.0f) return 0;
    *out_t = enter;
    *out_normal = enter_normal;
    return 1;
}

static int ray_ball(const rp_body* b, rp_vec3 o, rp_vec3 d, float maxd, float* t_out, rp_vec3* n_out) {
    float r = b->half.x;
    rp_vec3 m = vsub(o, b->pos);
    float bb = vdot(m, d), cc = vdot(m, m) - r * r;
    if (cc > 0.0f && bb > 0.0f) return 0;
    float disc = bb * bb - cc;
    if (disc < 0.0f) return 0;
    float t = -bb - sqrtf(disc);
    if (t < 0.0f || t > maxd) return 0;
    *t_out = t;
    *n_out = vnorm(vsub(vadd(o, vmul(d, t)), b->pos));
    return 1;
}

static int ray_triangle(
    rp_vec3 origin, rp_vec3 direction, float max_distance,
    rp_vec3 a, rp_vec3 b, rp_vec3 c, float* distance, rp_vec3* normal) {
    rp_vec3 edge1 = vsub(b, a), edge2 = vsub(c, a);
    rp_vec3 p = vcross(direction, edge2);
    float determinant = vdot(edge1, p);
    if (fabsf(determinant) < 1e-8f) return 0;
    float inverse = 1.0f / determinant;
    rp_vec3 offset = vsub(origin, a);
    float u = vdot(offset, p) * inverse;
    if (u < 0.0f || u > 1.0f) return 0;
    rp_vec3 q = vcross(offset, edge1);
    float v = vdot(direction, q) * inverse;
    if (v < 0.0f || u + v > 1.0f) return 0;
    float t = vdot(edge2, q) * inverse;
    if (t < 0.0f || t > max_distance) return 0;
    *distance = t;
    *normal = vnorm(vcross(edge1, edge2));
    if (vdot(*normal, direction) > 0.0f) *normal = vneg(*normal);
    return 1;
}

static int ray_heightfield(
    const rp_body* terrain, rp_vec3 origin, rp_vec3 direction,
    float max_distance, float* distance, rp_vec3* normal) {
    rp_body query;
    memset(&query, 0, sizeof query);
    rp_vec3 end = vadd(origin, vmul(direction, max_distance));
    query.lo = v3(fminf(origin.x, end.x), fminf(origin.y, end.y), fminf(origin.z, end.z));
    query.hi = v3(fmaxf(origin.x, end.x), fmaxf(origin.y, end.y), fmaxf(origin.z, end.z));
    uint32_t min_x, max_x, min_z, max_z;
    if (!heightfield_cell_range(terrain, &query, &min_x, &max_x, &min_z, &max_z)) return 0;
    int found = 0;
    float best = max_distance;
    for (uint32_t z = min_z; z <= max_z; ++z) {
        for (uint32_t x = min_x; x <= max_x; ++x) {
            rp_vec3 p00 = heightfield_vertex(terrain, x, z);
            rp_vec3 p10 = heightfield_vertex(terrain, x + 1, z);
            rp_vec3 p01 = heightfield_vertex(terrain, x, z + 1);
            rp_vec3 p11 = heightfield_vertex(terrain, x + 1, z + 1);
            rp_vec3 points[2][3] = { { p00, p10, p01 }, { p10, p11, p01 } };
            for (int triangle = 0; triangle < 2; ++triangle) {
                float hit_distance;
                rp_vec3 hit_normal;
                if (ray_triangle(origin, direction, best,
                        points[triangle][0], points[triangle][1], points[triangle][2],
                        &hit_distance, &hit_normal)) {
                    best = hit_distance;
                    *normal = hit_normal;
                    found = 1;
                }
            }
        }
    }
    if (found) *distance = best;
    return found;
}

static int ray_mesh_bounds(
    rp_vec3 origin, rp_vec3 direction, float max_distance,
    rp_vec3 lo, rp_vec3 hi) {
    float near_distance = 0.0f;
    float far_distance = max_distance;
    for (int axis = 0; axis < 3; ++axis) {
        const float origin_axis = vget(origin, axis);
        const float direction_axis = vget(direction, axis);
        const float minimum = vget(lo, axis);
        const float maximum = vget(hi, axis);
        if (fabsf(direction_axis) < 1e-8f) {
            if (origin_axis < minimum || origin_axis > maximum) return 0;
            continue;
        }
        float first = (minimum - origin_axis) / direction_axis;
        float last = (maximum - origin_axis) / direction_axis;
        if (first > last) {
            const float temporary = first;
            first = last;
            last = temporary;
        }
        near_distance = fmaxf(near_distance, first);
        far_distance = fminf(far_distance, last);
        if (near_distance > far_distance) return 0;
    }
    return far_distance >= 0.0f && near_distance <= max_distance;
}

static int ray_triangle_mesh(
    const rp_body* mesh, rp_vec3 origin, rp_vec3 direction,
    float max_distance, float* distance, rp_vec3* normal) {
    const rp_quat inverse = {
        -mesh->rot.x, -mesh->rot.y, -mesh->rot.z, mesh->rot.w
    };
    const rp_vec3 local_origin = rp_quat_rotate(
        inverse, vsub(origin, mesh->pos));
    const rp_vec3 local_direction = rp_quat_rotate(inverse, direction);
    uint32_t stack[RP_MESH_BVH_STACK_CAPACITY];
    uint32_t stack_count = 0;
    if (mesh->mesh_bvh_node_count > 0) stack[stack_count++] = 0;
    int found = 0;
    float best = max_distance;
    while (stack_count > 0) {
        const rp_mesh_bvh_node* node =
            &mesh->mesh_bvh_nodes[stack[--stack_count]];
        if (!ray_mesh_bounds(
                local_origin, local_direction, best, node->lo, node->hi)) continue;
        if (node->count == 0) {
            stack[stack_count++] = node->left;
            stack[stack_count++] = node->right;
            continue;
        }
        for (uint32_t item = node->first; item < node->first + node->count; ++item) {
            const uint32_t triangle = mesh->mesh_triangle_order[item];
            const uint32_t first = triangle * 3;
            const rp_vec3 a = mesh->mesh_vertices[mesh->mesh_indices[first]];
            const rp_vec3 b = mesh->mesh_vertices[mesh->mesh_indices[first + 1]];
            const rp_vec3 c = mesh->mesh_vertices[mesh->mesh_indices[first + 2]];
            float hit_distance;
            rp_vec3 hit_normal;
            if (ray_triangle(local_origin, local_direction, best, a, b, c,
                    &hit_distance, &hit_normal)) {
                best = hit_distance;
                *normal = rp_quat_rotate(mesh->rot, hit_normal);
                found = 1;
            }
        }
    }
    if (found) *distance = best;
    return found;
}

int rp_raycast(const rp_world* w, rp_vec3 origin, rp_vec3 direction, float max_distance,
               uint32_t mask, rp_body_id ignore, rp_ray_hit* out) {
    rp_vec3 d = vnorm(direction);
    if (vlen2(d) < 0.5f || !(max_distance > 0.0f)) return 0;
    float best = max_distance; int hit = -1; rp_vec3 bn = v3(0, 1, 0);
    for (int i = 0; i < w->slots; ++i) {
        const rp_body* b = &w->bodies[i];
        if (!b->alive || i == ignore || !b->can_collide) continue;
        if (!((mask >> b->group) & 1u)) continue;
        float t; rp_vec3 n;
        int ok;
        if (b->shape == RP_BALL) ok = ray_ball(b, origin, d, best, &t, &n);
        else if (b->shape == RP_HEIGHTFIELD) {
            ok = ray_heightfield(b, origin, d, best, &t, &n);
        } else if (b->shape == RP_TRIANGLE_MESH) {
            ok = ray_triangle_mesh(b, origin, d, best, &t, &n);
        } else if (b->shape == RP_WEDGE) {
            ok = ray_poly(b, origin, d, best, &t, &n);
        } else {
            ok = ray_box(b, origin, d, best, &t, &n);
        }
        if (ok && t <= best) { best = t; hit = i; bn = n; }
    }
    if (hit < 0) return 0;
    if (out) {
        out->body = hit;
        out->distance = best;
        out->point = vadd(origin, vmul(d, best));
        out->normal = bn;
    }
    return 1;
}

/* Behavioural tests: build with `make test`. Exit code != 0 on failure. */
#include "rbxphys.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static int g_fail = 0;
#define CHECK(cond, ...)                                                        \
    do {                                                                        \
        if (!(cond)) { g_fail++; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } \
    } while (0)

static rp_vec3 V(float x, float y, float z) { rp_vec3 v = { x, y, z }; return v; }
static void run(rp_world* w, float seconds) {
    int n = (int)(seconds * 240.0f);
    for (int i = 0; i < n; ++i) rp_world_step(w, 1.0f / 240.0f);
}
static rp_body_id floor_box(rp_world* w) {          /* top surface at y = 0 */
    return rp_create_box(w, V(400, 2, 400), V(0, -1, 0), 1);
}

static void test_rest(void) {
    printf("rest on floor\n");
    rp_world* w = rp_world_create(NULL);
    floor_box(w);
    rp_body_id b = rp_create_box(w, V(4, 1, 2), V(0, 10, 0), 0);
    run(w, 4.0f);
    rp_vec3 p = rp_body_get_position(w, b);
    CHECK(fabsf(p.y - 0.5f) < 0.02f, "rest height %.4f (expected 0.5)", p.y);
    CHECK(rp_body_is_sleeping(w, b), "should be asleep");
    rp_world_destroy(w);
}

static void test_friction(void) {
    printf("sliding friction\n");
    rp_world* w = rp_world_create(NULL);
    floor_box(w);
    rp_body_id b = rp_create_box(w, V(4, 1, 2), V(0, 0.5f, 0), 0);
    run(w, 0.3f);
    rp_body_set_velocity(w, b, V(20, 0, 0));
    float x0 = rp_body_get_position(w, b).x;
    run(w, 4.0f);
    float dist = rp_body_get_position(w, b).x - x0;
    float expect = 20.0f * 20.0f / (2.0f * 0.3f * 196.2f);
    printf("  slid %.3f studs (theory %.3f)\n", dist, expect);
    CHECK(fabsf(dist - expect) < expect * 0.12f, "slide distance off");
    rp_world_destroy(w);
}

static void test_bounce(void) {
    printf("ball bounce\n");
    rp_world* w = rp_world_create(NULL);
    floor_box(w);
    rp_body_id b = rp_create_ball(w, 2.0f, V(0, 21.0f, 0), 0);   /* centre 21 -> bottom at 20 */
    float apex = 0; int bounced = 0; float prev_vy = 0;
    for (int i = 0; i < 240 * 4; ++i) {
        rp_world_step(w, 1.0f / 240.0f);
        rp_vec3 v = rp_body_get_velocity(w, b);
        rp_vec3 p = rp_body_get_position(w, b);
        if (prev_vy < 0 && v.y > 0) bounced = 1;
        if (bounced && p.y > apex) apex = p.y;
        if (bounced && v.y < 0 && apex > 2) break;
        prev_vy = v.y;
    }
    float h = apex - 1.0f;       /* height of ball bottom above floor */
    printf("  rebound height %.2f (e=0.5 -> ~%.2f)\n", h, 20.0f * 0.25f);
    CHECK(h > 3.5f && h < 6.5f, "rebound height %.2f", h);
    rp_world_destroy(w);
}

static void test_stack(void) {
    printf("stack of 10 boxes\n");
    rp_world* w = rp_world_create(NULL);
    floor_box(w);
    rp_body_id ids[10];
    for (int i = 0; i < 10; ++i) ids[i] = rp_create_box(w, V(4, 1, 4), V(0, 0.5f + i * 1.0f, 0), 0);
    run(w, 10.0f);
    float drift = 0;
    for (int i = 0; i < 10; ++i) {
        rp_vec3 p = rp_body_get_position(w, ids[i]);
        float dx = fabsf(p.x) + fabsf(p.z);
        float dy = fabsf(p.y - (0.5f + i));
        if (dx > drift) drift = dx;
        CHECK(dy < 0.06f, "box %d height error %.3f", i, dy);
    }
    printf("  max lateral drift %.4f\n", drift);
    CHECK(drift < 0.05f, "stack drifted %.3f", drift);
    rp_world_destroy(w);
}

static void test_topple_tilted(void) {
    printf("tilted box falls flat\n");
    rp_world* w = rp_world_create(NULL);
    floor_box(w);
    rp_body_desc d = rp_body_desc_default();
    d.size = V(4, 1, 2);
    d.position = V(0, 4, 0);
    d.rotation = rp_quat_from_euler(0.0f, 0.0f, 0.6f);
    rp_body_id b = rp_body_create(w, &d);
    run(w, 5.0f);
    rp_vec3 p = rp_body_get_position(w, b);
    rp_vec3 up = rp_quat_rotate(rp_body_get_rotation(w, b), V(0, 1, 0));
    CHECK(fabsf(p.y - 0.5f) < 0.03f, "final height %.3f", p.y);
    CHECK(fabsf(up.y) > 0.999f, "not flat, up.y=%.4f", up.y);
    rp_world_destroy(w);
}

static void test_edge_landing(void) {
    printf("box landing on its edge (edge-edge / vertex paths)\n");
    rp_world* w = rp_world_create(NULL);
    floor_box(w);
    rp_body_desc d = rp_body_desc_default();
    d.size = V(2, 2, 2);
    d.position = V(0, 6, 0);
    d.rotation = rp_quat_from_euler(0.7853982f, 0.0f, 0.7853982f);
    rp_body_id b = rp_body_create(w, &d);
    run(w, 6.0f);
    rp_vec3 p = rp_body_get_position(w, b);
    rp_vec3 up = rp_quat_rotate(rp_body_get_rotation(w, b), V(0, 1, 0));
    CHECK(fabsf(p.y - sqrtf(2.0f)) < 0.03f, "final edge-support height %.3f", p.y);
    CHECK(fabsf(fabsf(up.x) - 0.70710678f) < 0.02f &&
          fabsf(fabsf(up.y) - 0.70710678f) < 0.02f &&
          fabsf(up.z) < 0.02f, "box did not settle on an edge");
    rp_world_destroy(w);
}

static void test_no_tunnel(void) {
    printf("fast ball vs thin wall\n");
    rp_world* w = rp_world_create(NULL);
    rp_world_desc wd = rp_world_desc_default();
    wd.gravity = V(0, 0, 0);
    rp_world_destroy(w);
    w = rp_world_create(&wd);
    rp_create_box(w, V(0.2f, 50, 50), V(20, 0, 0), 1);
    rp_body_id b = rp_create_ball(w, 1.0f, V(0, 0, 0), 0);
    rp_body_set_velocity(w, b, V(900, 0, 0));
    run(w, 0.5f);
    rp_vec3 p = rp_body_get_position(w, b);
    CHECK(p.x < 20.0f, "ball tunnelled to x=%.2f", p.x);
    rp_world_destroy(w);
}

static void test_sphere_box_roll(void) {
    printf("ball rolls and stops\n");
    rp_world* w = rp_world_create(NULL);
    floor_box(w);
    rp_body_id b = rp_create_ball(w, 2.0f, V(0, 1.0f, 0), 0);
    run(w, 0.3f);
    rp_body_set_velocity(w, b, V(30, 0, 0));
    run(w, 25.0f);
    rp_vec3 v = rp_body_get_velocity(w, b);
    rp_vec3 p = rp_body_get_position(w, b);
    CHECK(fabsf(p.y - 1.0f) < 0.02f, "ball height %.3f", p.y);
    CHECK(fabsf(v.x) < 1.0f, "still rolling at %.2f", v.x);
    rp_world_destroy(w);
}

static void test_impulse_and_mass(void) {
    printf("mass / impulse\n");
    rp_world_desc wd = rp_world_desc_default();
    wd.gravity = V(0, 0, 0);
    rp_world* w = rp_world_create(&wd);
    rp_body_id b = rp_create_box(w, V(4, 1, 2), V(0, 0, 0), 0);
    float m = rp_body_get_mass(w, b);
    CHECK(fabsf(m - 5.6f) < 1e-3f, "mass %.3f (expected 5.6)", m);
    rp_body_apply_impulse(w, b, V(m * 10.0f, 0, 0));
    CHECK(fabsf(rp_body_get_velocity(w, b).x - 10.0f) < 1e-3f, "impulse velocity");
    rp_body_apply_impulse_at(w, b, V(0, 5, 0), V(1, 0, 0));
    CHECK(fabsf(rp_body_get_angular_velocity(w, b).z) > 0.01f, "off-centre impulse should spin");
    rp_world_destroy(w);
}

static void test_raycast(void) {
    printf("raycast\n");
    rp_world* w = rp_world_create(NULL);
    floor_box(w);
    rp_body_id b = rp_create_box(w, V(2, 2, 2), V(10, 1, 0), 1);
    rp_body_id s = rp_create_ball(w, 2.0f, V(0, 5, 10), 1);
    rp_ray_hit h;
    int ok = rp_raycast(w, V(0, 1, 0), V(1, 0, 0), 100.0f, 0xFFFFFFFFu, RP_INVALID_BODY, &h);
    CHECK(ok && h.body == b && fabsf(h.distance - 9.0f) < 1e-3f && h.normal.x < -0.99f, "box ray");
    ok = rp_raycast(w, V(0, 5, 0), V(0, 0, 1), 100.0f, 0xFFFFFFFFu, RP_INVALID_BODY, &h);
    CHECK(ok && h.body == s && fabsf(h.distance - 9.0f) < 1e-3f, "ball ray");
    ok = rp_raycast(w, V(0, 20, 0), V(0, -1, 0), 100.0f, 0xFFFFFFFFu, RP_INVALID_BODY, &h);
    CHECK(ok && fabsf(h.point.y) < 1e-3f, "floor ray (y=%.3f)", h.point.y);
    ok = rp_raycast(w, V(0, 20, 0), V(0, 1, 0), 100.0f, 0xFFFFFFFFu, RP_INVALID_BODY, &h);
    CHECK(!ok, "ray into sky");
    rp_world_destroy(w);
}

static void test_euler(void) {
    printf("euler roundtrip\n");
    float rx = 0.3f, ry = -1.1f, rz = 0.8f, ox, oy, oz;
    rp_quat q = rp_quat_from_euler(rx, ry, rz);
    rp_quat_to_euler(q, &ox, &oy, &oz);
    CHECK(fabsf(ox - rx) < 1e-4f && fabsf(oy - ry) < 1e-4f && fabsf(oz - rz) < 1e-4f,
          "got %.4f %.4f %.4f", ox, oy, oz);
    /* Roblox order Y*X*Z: yaw 90deg turns +X into -Z */
    rp_vec3 r = rp_quat_rotate(rp_quat_from_euler(0, 1.5707963f, 0), V(1, 0, 0));
    CHECK(fabsf(r.z + 1.0f) < 1e-4f && fabsf(r.x) < 1e-4f, "yaw direction %.3f %.3f", r.x, r.z);
}

static void test_groups(void) {
    printf("collision groups\n");
    rp_world* w = rp_world_create(NULL);
    rp_body_desc fd = rp_body_desc_default();
    fd.size = V(400, 2, 400); fd.position = V(0, -1, 0); fd.anchored = 1; fd.group = 1;
    rp_body_create(w, &fd);
    rp_body_desc bd = rp_body_desc_default();
    bd.position = V(0, 5, 0); bd.group = 2; bd.mask = ~(1u << 1);   /* ignores group 1 */
    rp_body_id b = rp_body_create(w, &bd);
    run(w, 2.0f);
    CHECK(rp_body_get_position(w, b).y < -20.0f, "body should fall through the floor");
    rp_world_destroy(w);
}

static void test_heightfield_rest_and_raycast(void) {
    printf("heightfield support and raycast\n");
    rp_world* w = rp_world_create(NULL);
    float heights[4] = { 0, 0, 0, 0 };
    rp_body_id terrain = rp_create_heightfield(
        w, 2, heights, V(-20, 0, -20), V(40, 0, 0), V(0, 0, 40), V(0, 1, 0));
    CHECK(rp_body_alive(w, terrain), "heightfield creation failed");
    rp_body_id b = rp_create_box(w, V(4, 1, 2), V(0, 10, 0), 0);
    run(w, 4.0f);
    rp_vec3 p = rp_body_get_position(w, b);
    CHECK(fabsf(p.y - 0.5f) < 0.03f, "rest height %.4f", p.y);
    rp_ray_hit hit;
    int ok = rp_raycast(w, V(10, 20, 10), V(0, -1, 0), 50, 0xFFFFFFFFu,
        RP_INVALID_BODY, &hit);
    CHECK(ok && hit.body == terrain && fabsf(hit.distance - 20.0f) < 1e-3f,
        "terrain raycast distance %.3f", ok ? hit.distance : -1.0f);
    rp_world_destroy(w);
}

static void test_heightfield_slope(void) {
    printf("heightfield slope contact\n");
    rp_world* w = rp_world_create(NULL);
    float heights[4] = { 0, 0, 1, 1 };
    rp_create_heightfield(
        w, 2, heights, V(-20, 0, -20), V(40, 0, 0), V(0, 0, 40), V(0, 20, 0));
    rp_body_id ball = rp_create_ball(w, 2.0f, V(0, 12.0f, 0), 0);
    run(w, 0.8f);
    rp_vec3 p = rp_body_get_position(w, ball);
    CHECK(p.z < -1.0f, "ball did not roll downhill (z=%.3f)", p.z);
    CHECK(p.y > 0.8f && p.y < 21.0f, "ball tunneled through slope (y=%.3f)", p.y);
    rp_world_destroy(w);
}

static void test_heightfield_swept_cells(void) {
    printf("heightfield swept cell coverage\n");
    rp_world_desc desc = rp_world_desc_default();
    desc.gravity = V(0, 0, 0);
    rp_world* w = rp_world_create(&desc);
    float heights[81] = { 0 };
    for (uint32_t z = 0; z < 9; ++z) heights[z * 9 + 4] = 1.0f;
    rp_create_heightfield(
        w, 9, heights, V(-4, 0, -1), V(8, 0, 0), V(0, 0, 2), V(0, 1, 0));
    rp_body_id body = rp_create_box(w, V(0.2f, 0.2f, 0.2f), V(-2, 0.2f, 0), 0);
    rp_body_set_velocity(w, body, V(120, 0, 0));
    rp_world_step(w, 0.05f);
    rp_vec3 p = rp_body_get_position(w, body);
    rp_vec3 velocity = rp_body_get_velocity(w, body);
    CHECK(p.x < 1.0f && velocity.x < 120.0f,
        "fast body tunneled through swept terrain cells (x=%.3f vx=%.3f)",
        p.x, velocity.x);
    rp_world_destroy(w);
}

static void test_tilted_heightfield_projection(void) {
    printf("tilted heightfield projection\n");
    rp_world* w = rp_world_create(NULL);
    float heights[4] = { 1, 1, 1, 1 };
    rp_create_heightfield(
        w, 2, heights, V(-5, 0, -5), V(10, 0, 0), V(0, 0.5f, 10),
        V(0, 0.6f, 0.8f));
    rp_body_id body = rp_create_ball(w, 1.0f, V(0, 10, 0.8f), 0);
    run(w, 2.0f);
    rp_vec3 p = rp_body_get_position(w, body);
    float surface_y = 0.5f * ((p.z + 5.0f - 0.8f) / 10.0f) + 0.6f;
    float expected_center_y = surface_y + 0.5f / sqrtf(1.0025f);
    CHECK(fabsf(p.y - expected_center_y) < 0.03f,
        "tilted terrain support was projected in world Y (y=%.3f expected=%.3f)",
        p.y, expected_center_y);
    rp_world_destroy(w);
}

static void test_box_heightfield_slope(void) {
    printf("box sliding on heightfield slope\n");
    rp_world* w = rp_world_create(NULL);
    float heights[4] = { 0, 0, 1, 1 };
    rp_create_heightfield(
        w, 2, heights, V(-20, 0, -20), V(40, 0, 0), V(0, 0, 40), V(0, 20, 0));
    rp_body_id box = rp_create_box(w, V(1, 1, 1), V(0, 12, 0), 0);
    run(w, 1.0f);
    const rp_vec3 position = rp_body_get_position(w, box);
    CHECK(position.z < -1.0f, "box did not slide downhill (z=%.3f)", position.z);
    CHECK(position.y > 0.45f && position.y < 21.0f,
        "box tunneled through slope (y=%.3f)", position.y);
    rp_world_destroy(w);
}

static void test_triangle_mesh_swept_contacts(void) {
    printf("triangle mesh swept contacts\n");
    rp_world_desc desc = rp_world_desc_default();
    desc.gravity = V(0, 0, 0);
    rp_world* w = rp_world_create(&desc);
    const rp_vec3 vertices[4] = {
        { 0, -5, -5 }, { 0, 5, -5 }, { 0, -5, 5 }, { 0, 5, 5 }
    };
    const uint32_t indices[6] = { 0, 1, 2, 1, 3, 2 };
    rp_create_triangle_mesh(
        w, 4, vertices, 6, indices, V(0, 0, 0), rp_quat_identity());
    rp_body_id body = rp_create_ball(w, 0.2f, V(-2, 0, 0), 0);
    rp_body_set_velocity(w, body, V(120, 0, 0));
    rp_world_step(w, 0.05f);
    rp_vec3 p = rp_body_get_position(w, body);
    rp_vec3 velocity = rp_body_get_velocity(w, body);
    CHECK(p.x < 0.25f && velocity.x < 1.0f,
        "fast body tunneled through triangle mesh (x=%.3f vx=%.3f)",
        p.x, velocity.x);
    rp_world_destroy(w);
}

static void test_large_triangle_mesh_bvh(void) {
    printf("large triangle mesh BVH contacts and raycast\n");
    const uint32_t triangle_count = 1024;
    rp_vec3* vertices = (rp_vec3*)malloc(
        (size_t)triangle_count * 3 * sizeof(rp_vec3));
    uint32_t* indices = (uint32_t*)malloc(
        (size_t)triangle_count * 3 * sizeof(uint32_t));
    CHECK(vertices && indices, "large mesh test allocation failed");
    for (uint32_t triangle = 0; triangle < triangle_count; ++triangle) {
        const float x = (float)triangle * 4.0f;
        const uint32_t first = triangle * 3;
        vertices[first] = V(x, -2, -2);
        vertices[first + 1] = V(x, 2, -2);
        vertices[first + 2] = V(x, 0, 2);
        indices[first] = first;
        indices[first + 1] = first + 1;
        indices[first + 2] = first + 2;
    }

    rp_world_desc desc = rp_world_desc_default();
    desc.gravity = V(0, 0, 0);
    rp_world* w = rp_world_create(&desc);
    const rp_body_id mesh = rp_create_triangle_mesh(
        w, triangle_count * 3, vertices, triangle_count * 3, indices,
        V(10, 0, 20), rp_quat_from_axis_angle(V(0, 1, 0), 1.57079632679f));
    free(vertices);
    free(indices);
    CHECK(rp_body_alive(w, mesh), "large triangle mesh BVH creation failed");

    rp_ray_hit hit;
    CHECK(rp_raycast(
            w, V(10, 0, 21), V(0, 0, -1), 5.0f,
            0xFFFFFFFFu, RP_INVALID_BODY, &hit),
        "BVH raycast missed the nearest mesh triangle");
    CHECK(hit.body == mesh && fabsf(hit.distance - 1.0f) < 1e-4f,
        "BVH raycast returned body %d at distance %.3f",
        hit.body, hit.distance);

    const float target_x = (float)(triangle_count / 2) * 4.0f;
    const float target_z = 20.0f - target_x;
    const rp_body_id ball = rp_create_ball(w, 0.5f, V(10, 0, target_z + 2.0f), 0);
    rp_body_set_velocity(w, ball, V(0, 0, -120));
    rp_world_step(w, 0.05f);
    const rp_vec3 position = rp_body_get_position(w, ball);
    const rp_vec3 velocity = rp_body_get_velocity(w, ball);
    CHECK(position.z > target_z - 0.5f && velocity.z > -1.0f,
        "rotated BVH contact missed the target triangle (z=%.3f vz=%.3f)",
        position.z, velocity.z);
    rp_world_destroy(w);
}

static void test_triangle_mesh_bvh_capacity(void) {
    printf("triangle mesh BVH capacity for uneven splits\n");
    const uint32_t triangle_count = 40;
    rp_vec3* vertices = (rp_vec3*)malloc(
        (size_t)triangle_count * 3 * sizeof(rp_vec3));
    uint32_t* indices = (uint32_t*)malloc(
        (size_t)triangle_count * 3 * sizeof(uint32_t));
    if (!vertices || !indices) {
        CHECK(0, "uneven-split mesh test allocation failed");
        free(vertices);
        free(indices);
        return;
    }

    for (uint32_t triangle = 0; triangle < triangle_count; ++triangle) {
        const float x = (float)triangle * 4.0f;
        const uint32_t first = triangle * 3;
        vertices[first] = V(x, -1, -1);
        vertices[first + 1] = V(x, 1, -1);
        vertices[first + 2] = V(x, 0, 1);
        indices[first] = first;
        indices[first + 1] = first + 1;
        indices[first + 2] = first + 2;
    }

    rp_world_desc desc = rp_world_desc_default();
    desc.gravity = V(0, 0, 0);
    rp_world* w = rp_world_create(&desc);
    const rp_body_id mesh = rp_create_triangle_mesh(
        w, triangle_count * 3, vertices, triangle_count * 3, indices,
        V(0, 0, 0), rp_quat_identity());
    free(vertices);
    free(indices);
    CHECK(rp_body_alive(w, mesh), "uneven-split BVH creation failed");

    rp_ray_hit hit;
    const int found = rp_raycast(
        w, V(155, 0, 0), V(1, 0, 0), 2.0f,
        0xFFFFFFFFu, RP_INVALID_BODY, &hit);
    CHECK(found && hit.body == mesh && fabsf(hit.distance - 1.0f) < 1e-4f,
        "BVH raycast missed the last triangle in an uneven split");
    rp_world_destroy(w);
}

static void test_box_triangle_manifold(void) {
    printf("box-triangle contact manifold and debug query\n");
    rp_world_desc desc = rp_world_desc_default();
    desc.gravity = V(0, 0, 0);
    rp_world* w = rp_world_create(&desc);
    const rp_vec3 vertices[3] = {
        { -5, 0, -5 }, { 5, 0, -5 }, { 0, 0, 5 }
    };
    const uint32_t indices[3] = { 0, 1, 2 };
    const rp_body_id mesh = rp_create_triangle_mesh(
        w, 3, vertices, 3, indices, V(0, 0, 0), rp_quat_identity());
    const rp_body_id box = rp_create_box(w, V(2, 1, 2), V(0, 0.49f, 0), 0);
    rp_world_step(w, 1.0f / 240.0f);
    const int contact_count = rp_world_contact_count(w);
    CHECK(contact_count >= 2 && contact_count <= 4,
        "box against triangle produced %d contacts (expected 2..4)", contact_count);
    rp_contact_info contact = { 0 };
    CHECK(rp_world_get_contact(w, 0, &contact), "first contact was not readable");
    CHECK(contact.body_a == mesh && contact.body_b == box,
        "contact body order was %d/%d (expected %d/%d)",
        contact.body_a, contact.body_b, mesh, box);
    CHECK(fabsf(contact.normal.y) > 0.9f,
        "contact normal was not vertical (%.3f, %.3f, %.3f)",
        contact.normal.x, contact.normal.y, contact.normal.z);
    CHECK(!rp_world_get_contact(w, contact_count, &contact),
        "out-of-range contact index was accepted");
    rp_world_destroy(w);
}

static void test_render_matrix_mesh_scale(void) {
    printf("mesh render matrix does not reapply size\n");
    rp_world* w = rp_world_create(NULL);
    const rp_vec3 vertices[3] = {
        { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }
    };
    const uint32_t indices[3] = { 0, 1, 2 };
    const rp_body_id mesh = rp_create_triangle_mesh(
        w, 3, vertices, 3, indices, V(2, 3, 4), rp_quat_identity());
    float matrix[16] = { 0 };
    rp_body_get_matrix(w, mesh, matrix, 0);
    CHECK(fabsf(matrix[0] - 1.0f) < 1e-6f &&
        fabsf(matrix[5] - 1.0f) < 1e-6f &&
        fabsf(matrix[10] - 1.0f) < 1e-6f,
        "triangle mesh was scaled by default size (%.3f, %.3f, %.3f)",
        matrix[0], matrix[5], matrix[10]);
    CHECK(fabsf(matrix[12] - 2.0f) < 1e-6f &&
        fabsf(matrix[13] - 3.0f) < 1e-6f &&
        fabsf(matrix[14] - 4.0f) < 1e-6f,
        "triangle mesh translation was changed");
    const float heights[4] = { 0, 0, 0, 0 };
    const rp_body_id heightfield = rp_create_heightfield(
        w, 2, heights, V(0, 0, 0), V(1, 0, 0), V(0, 0, 1), V(0, 1, 0));
    rp_body_get_matrix(w, heightfield, matrix, 0);
    CHECK(fabsf(matrix[0] - 1.0f) < 1e-6f &&
        fabsf(matrix[5] - 1.0f) < 1e-6f &&
        fabsf(matrix[10] - 1.0f) < 1e-6f,
        "heightfield was scaled by default size");
    const rp_body_id box = rp_create_box(w, V(4, 1, 2), V(0, 0, 0), 0);
    rp_body_get_matrix(w, box, matrix, 0);
    CHECK(fabsf(matrix[0] - 4.0f) < 1e-6f &&
        fabsf(matrix[5] - 1.0f) < 1e-6f &&
        fabsf(matrix[10] - 2.0f) < 1e-6f,
        "box matrix scale was not preserved");
    rp_world_destroy(w);
}

static void test_finite_input_validation(void) {
    printf("finite input validation\n");
    rp_world* w = rp_world_create(NULL);
    rp_body_desc desc = rp_body_desc_default();
    desc.position.x = NAN;
    CHECK(rp_body_create(w, &desc) == RP_INVALID_BODY,
        "NaN body position was accepted");
    desc = rp_body_desc_default();
    desc.size.y = INFINITY;
    CHECK(rp_body_create(w, &desc) == RP_INVALID_BODY,
        "infinite body size was accepted");
    CHECK(rp_world_body_count(w) == 0,
        "invalid body input consumed a body slot");

    rp_body_id body = rp_create_box(w, V(1, 1, 1), V(0, 0, 0), 0);
    rp_body_set_velocity(w, body, V(NAN, 1, 0));
    CHECK(rp_body_get_velocity(w, body).x == 0.0f,
        "non-finite velocity changed body state");
    rp_vec3 gravity = rp_world_get_gravity(w);
    rp_world_set_gravity(w, V(INFINITY, 0, 0));
    CHECK(rp_world_get_gravity(w).x == gravity.x,
        "non-finite gravity changed world state");
    rp_world_step(NULL, 1.0f);
    rp_world_update(NULL, 1.0f);
    rp_world_step(w, INFINITY);
    rp_world_update(w, NAN);
    rp_vec3 p = rp_body_get_position(w, body);
    CHECK(p.x == 0.0f && p.y == 0.0f && p.z == 0.0f,
        "invalid time step changed body position");
    rp_world_destroy(w);
}

static void test_invalid_heightfield(void) {
    printf("heightfield input validation\n");
    rp_world* w = rp_world_create(NULL);
    float heights[4] = { 0, 0, 0, 0 };
    rp_body_id flat_axes = rp_create_heightfield(
        w, 2, heights, V(0, 0, 0), V(1, 0, 0), V(2, 0, 0), V(0, 1, 0));
    CHECK(flat_axes == RP_INVALID_BODY, "degenerate heightfield axes accepted");
    rp_body_id valid = rp_create_heightfield(
        w, 2, heights, V(0, 0, 0), V(1, 0, 0), V(0, 0, 1), V(0, 1, 0));
    CHECK(valid == 0, "invalid field consumed a body slot");
    rp_world_destroy(w);
}

static void test_static_mesh_and_wedge(void) {
    printf("static triangle mesh and wedge\n");
    rp_world* w = rp_world_create(NULL);
    rp_body_id wedge = rp_create_wedge(w, V(100, 4, 10), V(0, 0, 0), 1);
    rp_body_id body = rp_create_box(w, V(2, 1, 2), V(0, 10, 0), 0);
    CHECK(rp_body_alive(w, wedge), "wedge creation failed");
    rp_ray_hit hit;
    int wedge_ray = rp_raycast(w, V(0, 5, 0), V(0, -1, 0), 20,
        0xFFFFFFFFu, RP_INVALID_BODY, &hit);
    CHECK(wedge_ray && hit.body == wedge && fabsf(hit.distance - 5.0f) < 1e-3f,
        "wedge raycast");
    run(w, 4.0f);
    rp_vec3 p = rp_body_get_position(w, body);
    float wedge_surface_y = p.x * (4.0f / 100.0f);
    CHECK(fabsf(p.y - (wedge_surface_y + 0.5f)) < 0.2f,
        "wedge rest height %.3f at x=%.3f", p.y, p.x);

    const rp_vec3 vertices[4] = {
        { -5, 0, -5 }, { 5, 0, -5 }, { -5, 0, 5 }, { 5, 0, 5 }
    };
    const uint32_t indices[6] = { 0, 1, 2, 1, 3, 2 };
    rp_body_id mesh = rp_create_triangle_mesh(
        w, 4, vertices, 6, indices, V(20, 0, 20), rp_quat_identity());
    rp_body_id mesh_body = rp_create_ball(w, 2, V(20, 10, 20), 0);
    CHECK(rp_body_alive(w, mesh), "triangle mesh creation failed");
    run(w, 3.0f);
    p = rp_body_get_position(w, mesh_body);
    CHECK(fabsf(p.y - 1.0f) < 0.05f, "mesh rest height %.3f", p.y);
    int ok = rp_raycast(w, V(24, 5, 24), V(0, -1, 0), 10,
        0xFFFFFFFFu, RP_INVALID_BODY, &hit);
    CHECK(ok && hit.body == mesh && fabsf(hit.distance - 5.0f) < 1e-3f,
        "mesh raycast");
    rp_world_destroy(w);
}

static void test_dynamic_wedge(void) {
    printf("dynamic wedge convex contacts and center of mass\n");
    rp_world_desc desc = rp_world_desc_default();
    desc.gravity = V(0, 0, 0);
    rp_world* w = rp_world_create(&desc);
    const rp_body_id wedge = rp_create_wedge(w, V(2, 2, 2), V(3, 4, 5), 0);
    CHECK(wedge != RP_INVALID_BODY, "dynamic wedge creation failed");
    CHECK(rp_body_get_shape(w, wedge) == RP_WEDGE, "dynamic wedge has the wrong shape");
    CHECK(fabsf(rp_body_get_mass(w, wedge) - 2.8f) < 1e-4f,
        "wedge mass %.4f does not use half-box volume", rp_body_get_mass(w, wedge));

    const rp_vec3 original_position = rp_body_get_position(w, wedge);
    rp_body_set_rotation(w, wedge,
        rp_quat_from_axis_angle(V(0, 0, 1), 1.5707963f));
    rp_vec3 rotated_position = rp_body_get_position(w, wedge);
    CHECK(fabsf(rotated_position.x - original_position.x) < 1e-5f &&
        fabsf(rotated_position.y - original_position.y) < 1e-5f &&
        fabsf(rotated_position.z - original_position.z) < 1e-5f,
        "rotating wedge changed its geometric-origin position");
    float matrix[16] = { 0 };
    rp_body_get_matrix(w, wedge, matrix, 0);
    CHECK(fabsf(matrix[12] - original_position.x) < 1e-5f &&
        fabsf(matrix[13] - original_position.y) < 1e-5f &&
        fabsf(matrix[14] - original_position.z) < 1e-5f,
        "wedge render matrix translation is not the geometric origin");
    rp_world_destroy(w);

    w = rp_world_create(&desc);
    rp_body_desc wedge_desc = rp_body_desc_default();
    wedge_desc.shape = RP_WEDGE;
    wedge_desc.size = V(2, 2, 2);
    wedge_desc.anchored = 1;
    const rp_body_id convex_wedge = rp_body_create(w, &wedge_desc);
    CHECK(convex_wedge != RP_INVALID_BODY, "anchored convex wedge creation failed");
    rp_ray_hit wedge_hit;
    CHECK(rp_raycast(w, V(0, 2, 0), V(0, -1, 0), 5.0f,
        0xFFFFFFFFu, RP_INVALID_BODY, &wedge_hit) &&
        wedge_hit.body == convex_wedge && fabsf(wedge_hit.distance - 2.0f) < 1e-4f,
        "convex wedge raycast did not follow its sloped face");
    const rp_body_id empty_region_box =
        rp_create_box(w, V(0.2f, 0.2f, 0.2f), V(-0.5f, 0.5f, 0), 0);
    rp_world_step(w, 1.0f / 240.0f);
    CHECK(rp_world_contact_count(w) == 0,
        "box in the empty half of wedge bounds produced a false contact");
    CHECK(rp_body_get_position(w, empty_region_box).y == 0.5f,
        "box in empty wedge region was displaced");
    rp_world_destroy(w);

    w = rp_world_create(NULL);
    floor_box(w);
    const rp_body_id falling_wedge =
        rp_create_wedge(w, V(2, 2, 2), V(0, 8, 0), 0);
    run(w, 4.0f);
    const rp_vec3 rested = rp_body_get_position(w, falling_wedge);
    CHECK(fabsf(rested.y - 1.0f) < 0.03f,
        "dynamic wedge did not settle on its flat base (y=%.4f)", rested.y);
    const rp_vec3 rested_up = rp_quat_rotate(
        rp_body_get_rotation(w, falling_wedge), V(0, 1, 0));
    CHECK(fabsf(rested_up.x) < 0.02f && fabsf(rested_up.z) < 0.02f,
        "dynamic wedge tilted on a flat box floor (up=%.3f,%.3f,%.3f)",
        rested_up.x, rested_up.y, rested_up.z);
    CHECK(rp_body_get_shape(w, falling_wedge) == RP_WEDGE,
        "dynamic wedge changed shape while simulated");
    rp_world_destroy(w);

    w = rp_world_create(NULL);
    const float flat_heights[4] = { 0, 0, 0, 0 };
    rp_create_heightfield(w, 2, flat_heights, V(-10, 0, -10),
        V(20, 0, 0), V(0, 0, 20), V(0, 1, 0));
    const rp_body_id terrain_wedge =
        rp_create_wedge(w, V(2, 2, 2), V(0, 8, 0), 0);
    run(w, 4.0f);
    const rp_vec3 terrain_rest = rp_body_get_position(w, terrain_wedge);
    const rp_vec3 terrain_rotation = rp_quat_rotate(
        rp_body_get_rotation(w, terrain_wedge), V(0, 1, 0));
    CHECK(fabsf(terrain_rest.y - 1.0f) < 0.08f &&
        fabsf(terrain_rotation.x) < 0.05f && fabsf(terrain_rotation.z) < 0.05f,
        "dynamic wedge did not settle on Heightfield (y=%.4f up=%.3f,%.3f,%.3f contacts=%d)",
        terrain_rest.y, terrain_rotation.x, terrain_rotation.y, terrain_rotation.z,
        rp_world_contact_count(w));
    rp_world_destroy(w);

    w = rp_world_create(NULL);
    const rp_vec3 mesh_vertices[4] = {
        { -10, 0, -10 }, { 10, 0, -10 }, { -10, 0, 10 }, { 10, 0, 10 }
    };
    const uint32_t mesh_indices[6] = { 0, 1, 2, 1, 3, 2 };
    rp_create_triangle_mesh(w, 4, mesh_vertices, 6, mesh_indices,
        V(0, 0, 0), rp_quat_identity());
    const rp_body_id mesh_wedge =
        rp_create_wedge(w, V(2, 2, 2), V(0, 8, 0), 0);
    run(w, 4.0f);
    const rp_vec3 mesh_rest = rp_body_get_position(w, mesh_wedge);
    const rp_vec3 mesh_up = rp_quat_rotate(rp_body_get_rotation(w, mesh_wedge), V(0, 1, 0));
    CHECK(fabsf(mesh_rest.y - 1.0f) < 0.08f &&
        fabsf(mesh_up.x) < 0.05f && fabsf(mesh_up.z) < 0.05f,
        "dynamic wedge did not settle on triangle mesh (y=%.4f up=%.3f,%.3f,%.3f)",
        mesh_rest.y, mesh_up.x, mesh_up.y, mesh_up.z);
    rp_world_destroy(w);

    desc.gravity = V(0, 0, 0);
    w = rp_world_create(&desc);
    wedge_desc.position = V(0, 0, 0);
    rp_body_create(w, &wedge_desc);
    rp_create_ball(w, 0.5f, V(0, -1.05f, 0), 0);
    rp_world_step(w, 1.0f / 240.0f);
    CHECK(rp_world_contact_count(w) > 0,
        "ball did not contact convex wedge base");
    rp_world_destroy(w);
}

static void test_perf(void) {
    printf("perf: 600 boxes + 100 balls pile\n");
    rp_world* w = rp_world_create(NULL);
    floor_box(w);
    rp_create_box(w, V(2, 40, 60), V(-30, 20, 0), 1);
    rp_create_box(w, V(2, 40, 60), V(30, 20, 0), 1);
    rp_create_box(w, V(60, 40, 2), V(0, 20, -30), 1);
    rp_create_box(w, V(60, 40, 2), V(0, 20, 30), 1);
    srand(7);
    for (int i = 0; i < 600; ++i) {
        rp_vec3 p = V((rand() % 400) / 10.0f - 20, 2 + (i / 60) * 2.2f, (rand() % 400) / 10.0f - 20);
        rp_body_desc d = rp_body_desc_default();
        d.size = V(2, 1, 1.5f); d.position = p;
        d.rotation = rp_quat_from_euler((rand() % 628) / 100.0f, (rand() % 628) / 100.0f, (rand() % 628) / 100.0f);
        rp_body_create(w, &d);
    }
    for (int i = 0; i < 100; ++i)
        rp_create_ball(w, 1.5f, V((rand() % 400) / 10.0f - 20, 30 + i * 0.5f, (rand() % 400) / 10.0f - 20), 0);
    clock_t t0 = clock();
    int steps = 240 * 5;
    for (int i = 0; i < steps; ++i) rp_world_step(w, 1.0f / 240.0f);
    double ms = 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC / steps;
    printf("  %.3f ms/step (%d contacts at end)\n", ms, rp_world_contact_count(w));
    for (int i = 1; i < 800; ++i) {
        if (!rp_body_alive(w, i)) continue;
        rp_vec3 p = rp_body_get_position(w, i);
        if (!(fabsf(p.x) < 40 && p.y > -1 && p.y < 60 && fabsf(p.z) < 40)) {
            if (!rp_body_get_anchored(w, i)) { CHECK(0, "body %d escaped: %.1f %.1f %.1f", i, p.x, p.y, p.z); break; }
        }
    }
    rp_world_destroy(w);
}

int main(void) {
    test_euler();
    test_impulse_and_mass();
    test_rest();
    test_friction();
    test_bounce();
    test_stack();
    test_topple_tilted();
    test_edge_landing();
    test_sphere_box_roll();
    test_no_tunnel();
    test_raycast();
    test_groups();
    test_heightfield_rest_and_raycast();
    test_heightfield_slope();
    test_heightfield_swept_cells();
    test_tilted_heightfield_projection();
    test_box_heightfield_slope();
    test_triangle_mesh_swept_contacts();
    test_large_triangle_mesh_bvh();
    test_triangle_mesh_bvh_capacity();
    test_box_triangle_manifold();
    test_render_matrix_mesh_scale();
    test_finite_input_validation();
    test_invalid_heightfield();
    test_static_mesh_and_wedge();
    test_dynamic_wedge();
    test_perf();
    printf(g_fail ? "\n%d FAILED\n" : "\nall tests passed\n", g_fail);
    return g_fail ? 1 : 0;
}

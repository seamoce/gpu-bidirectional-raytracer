/* Unit tests for src/kernel/rt_integrator.h. */
#include "kernel/rt_integrator.h"

#include "test_framework.h"

static RtPrimitive sphere(float radius, RtVec3 position, RtVec3 emission, RtVec3 color, rt_uint kind)
{
	RtPrimitive s = {0};
	s.radius = radius;
	s.position = position;
	s.material = (RtMaterial){emission, color, kind, 0.f};
	return s;
}

/* Horizontal square with its center on the y axis. */
static RtPrimitive panel(float y, float side, bool downward, RtVec3 emission)
{
	RtPrimitive p = {0};
	p.shape = RT_SHAPE_QUAD;
	p.position = rt_vec3(-0.5f * side, y, -0.5f * side);
	p.edge_u = downward ? rt_vec3(side, 0.f, 0.f) : rt_vec3(0.f, 0.f, side);
	p.edge_v = downward ? rt_vec3(0.f, 0.f, side) : rt_vec3(side, 0.f, 0.f);
	p.material = (RtMaterial){emission, rt_vec3_splat(1.f), RT_MATERIAL_DIFFUSE, 0.f};
	return p;
}

static RtReceiver receiver_facing(RtVec3 normal)
{
	RtReceiver receiver = {0};
	receiver.material.color = rt_vec3_splat(1.f);
	receiver.normal = normal;
	receiver.view = normal;
	return receiver;
}

static RtRenderSettings settings_for(rt_uint primitive_count, rt_uint emitter_count, rt_uint vpl_count)
{
	RtRenderSettings s;
	s.width = 4;
	s.height = 4;
	s.frame_index = 0;
	s.seed = 1;
	s.primitive_count = primitive_count;
	s.emitter_count = emitter_count;
	s.virtual_light_count = vpl_count;
	s.max_camera_depth = RT_DEFAULT_MAX_CAMERA_DEPTH;
	s.max_light_depth = RT_DEFAULT_MAX_LIGHT_DEPTH;
	return s;
}

TEST(light_path_without_emitters_yields_no_virtual_light)
{
	RtPrimitive spheres[] = {sphere(1.f, rt_vec3_zero(), rt_vec3_zero(), rt_vec3_splat(1.f), RT_MATERIAL_DIFFUSE)};
	RtRng rng = rt_rng_create(0, 0, 0);
	RtVirtualLight vpl = rt_trace_light_path(spheres, NULL, settings_for(1, 0, 1), 0, &rng);
	EXPECT_TRUE(rt_vec3_is_zero(vpl.power));
}

TEST(light_path_deposits_virtual_light_on_enclosing_diffuse_surface)
{
	/* A small light inside a big diffuse sphere: every path lands on the shell. */
	RtPrimitive spheres[] = {
	    sphere(100.f, rt_vec3_zero(), rt_vec3_zero(), rt_vec3(0.5f, 0.25f, 1.f), RT_MATERIAL_DIFFUSE),
	    sphere(1.f, rt_vec3_zero(), rt_vec3_splat(8.f), rt_vec3_zero(), RT_MATERIAL_DIFFUSE),
	};
	rt_uint emitters[] = {1};
	RtRenderSettings settings = settings_for(2, 1, 64);
	for (rt_uint i = 0; i < 64; ++i)
	{
		RtRng rng = rt_light_path_rng(settings, i);
		RtVirtualLight vpl = rt_trace_light_path(spheres, emitters, settings, i, &rng);
		EXPECT_NEAR(100.f, rt_vec3_length(vpl.position), 1e-2);
		EXPECT_NEAR(1.f, rt_vec3_length(vpl.normal), 1e-5);
		EXPECT_TRUE(rt_vec3_dot(vpl.normal, vpl.position) < 0.f);   /* faces the inside */
		EXPECT_VEC3_NEAR(rt_vec3(1.f, 0.5f, 2.f), vpl.power, 1e-5); /* 8 * 0.25 * color */
	}
}

TEST(light_path_beyond_first_diffuse_hit_adds_indirect_light)
{
	/* Almost every ray hits the shell twice: the tiny central emitter can
	 * intercept a few returning rays. With albedo 1/2, summing both diffuse
	 * hits should carry 1 + 1/2 units of power, on average. */
	RtPrimitive spheres[] = {
	    sphere(100.f, rt_vec3_zero(), rt_vec3_zero(), rt_vec3_splat(0.5f), RT_MATERIAL_DIFFUSE),
	    sphere(1.f, rt_vec3_zero(), rt_vec3_splat(8.f), rt_vec3_zero(), RT_MATERIAL_DIFFUSE),
	};
	rt_uint emitters[] = {1};
	const rt_uint count = 4096u;
	RtRenderSettings shallow = settings_for(2, 1, count);
	RtRenderSettings deep = shallow;
	deep.max_light_depth = 2u;
	double total = 0.0;
	rt_uint later_hits = 0u;
	for (rt_uint i = 0; i < count; ++i)
	{
		RtRng first_rng = rt_light_path_rng(shallow, i);
		RtRng deep_rng = rt_light_path_rng(deep, i);
		RtVirtualLight first = rt_trace_light_path(spheres, emitters, shallow, i, &first_rng);
		RtVirtualLight bounced = rt_trace_light_path(spheres, emitters, deep, i, &deep_rng);
		if (rt_vec3_length(rt_vec3_sub(first.position, bounced.position)) > 0.1f)
			++later_hits;
		total += bounced.power.x;
	}
	EXPECT_TRUE(later_hits > count / 3u && later_hits < 2u * count / 3u);
	EXPECT_NEAR(1.5, total / count, 0.05);
}

TEST(light_pass_keeps_virtual_lights_of_every_emitter)
{
	/* Regression: the legacy CUDA light pass wrote every light's VPLs to the same slots, so
	 * only the last light survived. Each light sits in its own diffuse shell; the shared
	 * VPL buffer must hold points on both shells, one slot per path. */
	RtPrimitive spheres[] = {
	    sphere(10.f, rt_vec3(-100.f, 0.f, 0.f), rt_vec3_zero(), rt_vec3_splat(0.5f), RT_MATERIAL_DIFFUSE),
	    sphere(10.f, rt_vec3(100.f, 0.f, 0.f), rt_vec3_zero(), rt_vec3_splat(0.5f), RT_MATERIAL_DIFFUSE),
	    sphere(1.f, rt_vec3(-100.f, 0.f, 0.f), rt_vec3_splat(4.f), rt_vec3_zero(), RT_MATERIAL_DIFFUSE),
	    sphere(1.f, rt_vec3(100.f, 0.f, 0.f), rt_vec3_splat(4.f), rt_vec3_zero(), RT_MATERIAL_DIFFUSE),
	};
	rt_uint emitters[] = {2, 3};
	enum
	{
		VPL_COUNT = 16
	};
	RtRenderSettings settings = settings_for(4, 2, VPL_COUNT);
	RtVirtualLight vpls[VPL_COUNT];
	for (rt_uint i = 0; i < VPL_COUNT; ++i)
	{
		RtRng rng = rt_light_path_rng(settings, i);
		vpls[i] = rt_trace_light_path(spheres, emitters, settings, i, &rng);
	}

	int on_left = 0, on_right = 0;
	for (rt_uint i = 0; i < VPL_COUNT; ++i)
	{
		RtVec3 centre = spheres[emitters[i % 2u]].position;
		EXPECT_NEAR(10.f, rt_vec3_length(rt_vec3_sub(vpls[i].position, centre)), 1e-2);
		on_left += vpls[i].position.x < 0.f;
		on_right += vpls[i].position.x > 0.f;
	}
	EXPECT_TRUE(on_left == VPL_COUNT / 2);
	EXPECT_TRUE(on_right == VPL_COUNT / 2);
}

TEST(light_pass_balances_emitters_with_an_uneven_path_budget)
{
	/* Equal lamps light isolated shells. With three paths, both shells must
	 * contribute equally to the camera's average, even if one gets two paths. */
	RtVec3 left = rt_vec3(-100.f, 0.f, 0.f);
	RtVec3 right = rt_vec3(100.f, 0.f, 0.f);
	RtPrimitive spheres[] = {
	    sphere(10.f, left, rt_vec3_zero(), rt_vec3_splat(1.f), RT_MATERIAL_DIFFUSE),
	    sphere(10.f, right, rt_vec3_zero(), rt_vec3_splat(1.f), RT_MATERIAL_DIFFUSE),
	    sphere(1.f, left, rt_vec3_splat(4.f), rt_vec3_zero(), RT_MATERIAL_DIFFUSE),
	    sphere(1.f, right, rt_vec3_splat(4.f), rt_vec3_zero(), RT_MATERIAL_DIFFUSE),
	};
	rt_uint emitters[] = {2, 3};
	RtRenderSettings settings = settings_for(4, 2, 3);
	float left_power = 0.f, right_power = 0.f;
	for (rt_uint i = 0; i < 3u; ++i)
	{
		RtRng rng = rt_light_path_rng(settings, i);
		RtVirtualLight vpl = rt_trace_light_path(spheres, emitters, settings, i, &rng);
		if (vpl.position.x < 0.f)
			left_power += vpl.power.x;
		else
			right_power += vpl.power.x;
	}
	EXPECT_NEAR(1.f, left_power / 3.f, 1e-5);
	EXPECT_NEAR(1.f, right_power / 3.f, 1e-5);

	/* With fewer paths than lamps, both must still contribute over frames. */
	settings.virtual_light_count = 1u;
	left_power = 0.f;
	right_power = 0.f;
	for (settings.frame_index = 0u; settings.frame_index < 1024u; ++settings.frame_index)
	{
		RtRng rng = rt_light_path_rng(settings, 0u);
		RtVirtualLight vpl = rt_trace_light_path(spheres, emitters, settings, 0u, &rng);
		if (vpl.position.x < 0.f)
			left_power += vpl.power.x;
		else
			right_power += vpl.power.x;
	}
	EXPECT_NEAR(1.f, left_power / 1024.f, 0.12);
	EXPECT_NEAR(1.f, right_power / 1024.f, 0.12);
}

TEST(area_light_estimate_matches_analytic_irradiance)
{
	/* Irradiance from a sphere of radius r at height h above a facing point: pi * L * (r/h)^2. */
	const float r = 0.5f, h = 10.f, L = 3.f;
	RtPrimitive spheres[] = {sphere(r, rt_vec3(0.f, h, 0.f), rt_vec3_splat(L), rt_vec3_zero(), RT_MATERIAL_DIFFUSE)};
	RtReceiver receiver = receiver_facing(rt_vec3(0.f, 1.f, 0.f));
	RtRng rng = rt_rng_create(9, 0, 0);
	const int n = 200000;
	double mean = 0.0;
	for (int i = 0; i < n; ++i)
		mean += rt_sample_area_lights(spheres, 1, receiver, &rng).x / n;
	EXPECT_NEAR(RT_PI * L * (r / h) * (r / h), mean, 0.02 * RT_PI * L * (r / h) * (r / h));
}

TEST(area_light_is_blocked_by_occluder_and_ignored_below_horizon)
{
	RtPrimitive primitives[] = {
	    sphere(0.5f, rt_vec3(0.f, 10.f, 0.f), rt_vec3_splat(3.f), rt_vec3_zero(), RT_MATERIAL_DIFFUSE),
	    panel(5.f, 2.f, false, rt_vec3_zero()),
	};
	RtReceiver up = receiver_facing(rt_vec3(0.f, 1.f, 0.f));
	RtReceiver down = receiver_facing(rt_vec3(0.f, -1.f, 0.f));
	RtRng rng = rt_rng_create(1, 0, 0);
	for (int i = 0; i < 1000; ++i)
	{
		EXPECT_TRUE(rt_vec3_is_zero(rt_sample_area_lights(primitives, 2, up, &rng)));
		EXPECT_TRUE(rt_vec3_is_zero(rt_sample_area_lights(primitives, 1, down, &rng)));
	}
}

TEST(virtual_light_contribution_uses_both_cosines)
{
	RtVirtualLight vpls[1];
	vpls[0].position = rt_vec3(0.f, 4.f, 0.f);
	vpls[0].normal = rt_vec3(0.f, -1.f, 0.f);
	vpls[0].power = rt_vec3(2.f, 4.f, 6.f);
	RtRng rng = rt_rng_create(0, 0, 0);

	RtReceiver receiver = receiver_facing(rt_vec3(0.f, 1.f, 0.f));
	RtVec3 facing = rt_sample_virtual_light(NULL, 0, vpls, 1, receiver, &rng);
	EXPECT_VEC3_NEAR(vpls[0].power, facing, 1e-5);

	receiver.normal = rt_vec3_normalize(rt_vec3(1.f, 1.f, 0.f));
	RtVec3 tilted = rt_sample_virtual_light(NULL, 0, vpls, 1, receiver, &rng);
	EXPECT_VEC3_NEAR(rt_vec3_scale(vpls[0].power, sqrtf(0.5f)), tilted, 1e-5);

	vpls[0].normal = rt_vec3(0.f, 1.f, 0.f); /* VPL emits away from the point */
	EXPECT_TRUE(rt_vec3_is_zero(rt_sample_virtual_light(NULL, 0, vpls, 1, receiver, &rng)));
	EXPECT_TRUE(rt_vec3_is_zero(rt_sample_virtual_light(NULL, 0, vpls, 0, receiver, &rng)));
}

TEST(camera_path_sees_emitter_directly)
{
	RtPrimitive spheres[] = {sphere(1.f, rt_vec3(0.f, 0.f, -5.f), rt_vec3(1.f, 2.f, 3.f), rt_vec3_zero(), RT_MATERIAL_DIFFUSE)};
	RtRng rng = rt_rng_create(0, 0, 0);
	RtVec3 hit = rt_trace_camera_path(spheres, NULL, settings_for(1, 1, 0), rt_ray(rt_vec3_zero(), rt_vec3(0.f, 0.f, -1.f)), &rng);
	EXPECT_VEC3_NEAR(rt_vec3(1.f, 2.f, 3.f), hit, 1e-5);
	RtVec3 miss = rt_trace_camera_path(spheres, NULL, settings_for(1, 1, 0), rt_ray(rt_vec3_zero(), rt_vec3(0.f, 0.f, 1.f)), &rng);
	EXPECT_TRUE(rt_vec3_is_zero(miss));
}

TEST(camera_path_sees_emitter_through_mirror)
{
	/* Mirror in front, light behind the camera: radiance = color * emission. */
	RtPrimitive spheres[] = {
	    sphere(1.f, rt_vec3(0.f, 0.f, -5.f), rt_vec3_zero(), rt_vec3_splat(0.5f), RT_MATERIAL_SPECULAR),
	    sphere(1.f, rt_vec3(0.f, 0.f, 5.f), rt_vec3_splat(2.f), rt_vec3_zero(), RT_MATERIAL_DIFFUSE),
	};
	RtRng rng = rt_rng_create(0, 0, 0);
	RtVec3 c = rt_trace_camera_path(spheres, NULL, settings_for(2, 1, 0), rt_ray(rt_vec3_zero(), rt_vec3(0.f, 0.f, -1.f)), &rng);
	EXPECT_VEC3_NEAR(rt_vec3_splat(1.f), c, 1e-4);
}

TEST(rectangular_area_light_has_the_expected_irradiance_and_winding)
{
	const float height = 10.f, side = 1.f, emission = 3.f;
	RtPrimitive front = panel(height, side, true, rt_vec3_splat(emission));
	RtPrimitive back = panel(height, side, false, rt_vec3_splat(emission));
	RtReceiver receiver = receiver_facing(rt_vec3(0.f, 1.f, 0.f));
	RtRng rng = rt_rng_create(0, 0, 0);
	/* At this distance, all points on the panel are close to its center
	 * direction: irradiance is approximately emission * area / height². */
	for (int i = 0; i < 64; ++i)
	{
		EXPECT_NEAR(emission * side * side / (height * height),
		            rt_sample_area_lights(&front, 1, receiver, &rng).x, 0.0003);
		EXPECT_TRUE(rt_vec3_is_zero(rt_sample_area_lights(&back, 1, receiver, &rng)));
	}

	RtRay ray = rt_ray(rt_vec3_zero(), rt_vec3_normalize(rt_vec3(0.04f, 1.f, 0.f)));
	EXPECT_NEAR(emission, rt_trace_camera_path(&front, NULL, settings_for(1, 1, 0), ray, &rng).x, 1e-6);
	EXPECT_TRUE(rt_vec3_is_zero(rt_trace_camera_path(&back, NULL, settings_for(1, 1, 0), ray, &rng)));
}

TEST(light_path_leaves_the_emitting_side_of_a_panel)
{
	RtPrimitive primitives[] = {panel(0.f, 2.f, false, rt_vec3_splat(4.f)),
	                            panel(5.f, 100.f, true, rt_vec3_zero()),
	                            panel(-5.f, 100.f, false, rt_vec3_zero())};
	rt_uint emitters[] = {0u};
	RtRenderSettings settings = settings_for(3, 1, 128);
	int lit = 0;
	for (rt_uint i = 0; i < settings.virtual_light_count; ++i)
	{
		RtRng rng = rt_light_path_rng(settings, i);
		RtVirtualLight vpl = rt_trace_light_path(primitives, emitters, settings, i, &rng);
		if (!rt_vec3_is_zero(vpl.power))
		{
			++lit;
			EXPECT_NEAR(5.f, vpl.position.y, 1e-5);
			EXPECT_VEC3_NEAR(rt_vec3(0.f, -1.f, 0.f), vpl.normal, 1e-5);
		}
	}
	EXPECT_TRUE(lit > 120);
}

TEST(rough_metal_direct_lighting_depends_on_view_even_when_the_continuation_is_rejected)
{
	RtPrimitive primitives[] = {panel(0.f, 20.f, false, rt_vec3_zero()),
	                            panel(10.f, 1.f, true, rt_vec3_splat(3.f))};
	primitives[0].material = (RtMaterial){rt_vec3_zero(), rt_vec3(0.9f, 0.6f, 0.3f), RT_MATERIAL_ROUGH_METAL, 0.5f};
	RtRenderSettings settings = settings_for(2, 1, 0);
	settings.max_camera_depth = 1;
	RtRay aligned = rt_ray(rt_vec3(0.f, 1.f, 0.f), rt_vec3(0.f, -1.f, 0.f));
	RtRay off_axis = rt_ray(rt_vec3(1.f, 1.f, 0.f), rt_vec3_normalize(rt_vec3(-1.f, -1.f, 0.f)));
	int rejected = 0;
	for (rt_uint i = 0; i < 128; ++i)
	{
		RtRng rng = rt_rng_create(i, 0, 0), off_rng = rng, sample_rng = rng;
		RtSurface hit = rt_surface_at(aligned, rt_scene_intersect(primitives, 2, aligned));
		RtScatter next = rt_scatter(primitives[0].material, hit, aligned.direction, &sample_rng);
		rejected += rt_vec3_is_zero(next.weight);
		RtVec3 highlight = rt_trace_camera_path(primitives, NULL, settings, aligned, &rng);
		RtVec3 dim = rt_trace_camera_path(primitives, NULL, settings, off_axis, &off_rng);
		EXPECT_TRUE(highlight.x > 4.f * dim.x && dim.x > 0.f);
		EXPECT_TRUE(highlight.x > highlight.y && highlight.y > highlight.z);
	}
	EXPECT_TRUE(rejected > 0);
}

const TestSuite rt_integrator_suite = TEST_SUITE("rt_integrator",
                                                 TEST_CASE(light_path_without_emitters_yields_no_virtual_light),
                                                 TEST_CASE(light_path_deposits_virtual_light_on_enclosing_diffuse_surface),
                                                 TEST_CASE(light_path_beyond_first_diffuse_hit_adds_indirect_light),
                                                 TEST_CASE(light_pass_keeps_virtual_lights_of_every_emitter),
                                                 TEST_CASE(light_pass_balances_emitters_with_an_uneven_path_budget),
                                                 TEST_CASE(area_light_estimate_matches_analytic_irradiance),
                                                 TEST_CASE(area_light_is_blocked_by_occluder_and_ignored_below_horizon),
                                                 TEST_CASE(virtual_light_contribution_uses_both_cosines),
                                                 TEST_CASE(camera_path_sees_emitter_directly),
                                                 TEST_CASE(camera_path_sees_emitter_through_mirror),
                                                 TEST_CASE(rectangular_area_light_has_the_expected_irradiance_and_winding),
                                                 TEST_CASE(light_path_leaves_the_emitting_side_of_a_panel),
                                                 TEST_CASE(rough_metal_direct_lighting_depends_on_view_even_when_the_continuation_is_rejected));

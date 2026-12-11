#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "camera.h"
#include "geometry.h"
#include "vector_math.h"

// Define types/externs expected by geometry_functions.h BEFORE including it
#include "vector_types_compat.h"
Camera camera, phantom;
uchar4* pixels = NULL;
unsigned int* counter = NULL;
Vec* colors = NULL;
int width = 0;
int height = 0;
float invWidth = 0.f;
float invHeight = 0.f;
char caption_buffer[256];
int is_smallpt_cpu = 1;
int flag = 1;
int all_flag = 0;

#include "geometry_functions.h"
#include "scene.h"
#include "simple_random.h"

// Quick preview renderer: cast primary rays per-pixel and fill `pixels` buffer.
void fill_pixels_preview(int samples) {
    if (!pixels) return;

    const Sphere* spheres_ptr = CornellSpheres;
    unsigned int sphere_count = sizeof(CornellSpheres) / sizeof(Sphere);

    unsigned int seed0 = (unsigned int)time(NULL) | 1;
    unsigned int seed1 = seed0 ^ 0x9e3779b9u;

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            // build primary ray for pixel (x,y)
            float px = ((x + 0.5f) - width * 0.5f) * invWidth;
            float py = ((y + 0.5f) - height * 0.5f) * invHeight;

            Ray r;
            // camera basis: assume camera.x and camera.y already set by caller
            vsmul(r.d, px, camera.x);
            Vec tmp;
            vsmul(tmp, py, camera.y);
            vadd(r.d, r.d, tmp);
            vadd(r.d, r.d, camera.dir);
            vnorm(r.d);
            vassign(r.o, camera.orig);

            Vec result;
            RadiancePathTracing(spheres_ptr, sphere_count, &r, &seed0, &seed1, &result);

            int idx = y * width + x;
            pixels[idx].x = toInt(result.x);
            pixels[idx].y = toInt(result.y);
            pixels[idx].z = toInt(result.z);
            pixels[idx].w = 255;
        }
    }
}

static void save_ppm_host(uchar4* pixels_local, int w, int h, int current_sample, float total_time,
                          int max_vlp) {
    char name[128];
    sprintf(name, "max%d_seconds%.3f_exe%d.ppm", max_vlp, total_time, current_sample);
    FILE* f = fopen(name, "w");
    if (!f) {
        fprintf(stderr, "Failed to open image file: %s\n", name);
        return;
    }
    fprintf(f, "P3\n%d %d\n%d\n", w, h, 255);
    for (int y = h - 1; y >= 0; --y) {
        unsigned char* p = (unsigned char*)(&pixels_local[y * w]);
        for (int x = 0; x < w; ++x, p += 4) fprintf(f, "%d %d %d ", p[0], p[1], p[2]);
    }
    fclose(f);
    fprintf(stderr, "Saved image to %s\n", name);
}

// --- Qt/host-facing API --------------------------------------------------
void allocate_buffers() {
    const int pixel_cnt = width * height;
    pixels = (uchar4*)malloc(sizeof(uchar4) * pixel_cnt);
    counter = (unsigned int*)calloc(pixel_cnt, sizeof(unsigned int));
    colors = (Vec*)calloc(pixel_cnt, sizeof(Vec));
    if (pixels) memset(pixels, 0, sizeof(uchar4) * pixel_cnt);
}

void save_ppm(int unused) {
    double total_time = 0.0;
    save_ppm_host(pixels, width, height, 0, (float)total_time, MAX_VLP);
}

void reinit(const int realloc_buffers) {
    if (realloc_buffers) {
        if (pixels) free(pixels);
        if (counter) free(counter);
        if (colors) free(colors);
        allocate_buffers();
    }
    if (counter) memset(counter, 0, sizeof(unsigned int) * width * height);
}

void update_rendering() {
    // Placeholder for progressive path-tracing passes.
}

void update_rendering_light() {
    unsigned int seed0 = (unsigned int)time(NULL) | 1;
    unsigned int seed1 = seed0 ^ 0x9e3779b9u;
    const int rays_per_light = 2000;  // reduced default for interactivity

    vsub(camera.dir, camera.target, camera.orig);
    vnorm(camera.dir);
    Vec upv = {0.f, 1.f, 0.f};
    float fov = (M_PI / 180.f) * 45.f;
    vxcross(camera.x, camera.dir, upv);
    vnorm(camera.x);
    vsmul(camera.x, width * fov / height, camera.x);
    vxcross(camera.y, camera.x, camera.dir);
    vnorm(camera.y);
    vsmul(camera.y, fov, camera.y);

    Sphere* spheres_ptr = CornellSpheres;
    unsigned int sphere_count = sizeof(CornellSpheres) / sizeof(Sphere);

    for (unsigned int i = 0; i < sphere_count; ++i) {
        Sphere* light = &spheres_ptr[i];
        if (!viszero(light->e)) {
            for (int r = 0; r < rays_per_light; ++r) {
                Vec unit_sphere_point;
                UniformSampleSphere(GetRandom(&seed0, &seed1), GetRandom(&seed0, &seed1),
                                    &unit_sphere_point);
                Vec sphere_point;
                vsmul(sphere_point, light->rad, unit_sphere_point);
                vadd(sphere_point, sphere_point, light->p);

                Vec normal;
                vsub(normal, sphere_point, light->p);
                vnorm(normal);

                float r1 = 2.f * FLOAT_PI * GetRandom(&seed0, &seed1);
                float r2 = GetRandom(&seed0, &seed1);
                float r2s = sqrt(r2);

                Vec a;
                if (fabs(normal.x) > .1f) {
                    vinit(a, 0.f, 1.f, 0.f);
                } else {
                    vinit(a, 1.f, 0.f, 0.f);
                }
                Vec u;
                vxcross(u, a, normal);
                vnorm(u);
                Vec v;
                vxcross(v, normal, u);

                Vec ndir;
                Vec tu, tv, tn;
                vsmul(tu, cos(r1) * r2s, u);
                vsmul(tv, sin(r1) * r2s, v);
                vadd(ndir, tu, tv);
                vsmul(tn, sqrt(1 - r2), normal);
                vadd(ndir, ndir, tn);

                Ray startRay;
                startRay.o = sphere_point;
                startRay.d = ndir;

                RadianceLightTracing(spheres_ptr, sphere_count, &startRay, &seed0, &seed1, light);
            }
        }
    }

    flag = 2;
}

static void read_scene_cpu(const char* fname, Sphere** out_spheres, unsigned int* out_count,
                           Camera* out_camera) {
    FILE* f = fopen(fname, "r");
    if (!f) {
        fprintf(stderr, "Failed to open scene file: %s\n", fname);
        exit(-1);
    }
    if (fscanf(f, "camera %f %f %f  %f %f %f\n", &out_camera->orig.x, &out_camera->orig.y,
               &out_camera->orig.z, &out_camera->target.x, &out_camera->target.y,
               &out_camera->target.z) != 6) {
        fprintf(stderr, "Failed to read camera parameters\n");
        fclose(f);
        exit(-1);
    }
    if (fscanf(f, "size %u\n", out_count) != 1) {
        fprintf(stderr, "Failed to read sphere count\n");
        fclose(f);
        exit(-1);
    }
    *out_spheres = (Sphere*)malloc(sizeof(Sphere) * (*out_count));
    for (unsigned int i = 0; i < *out_count; ++i) {
        Sphere* s = &(*out_spheres)[i];
        int mat;
        if (fscanf(f, "sphere %f  %f %f %f  %f %f %f  %f %f %f  %d\n", &s->rad, &s->p.x, &s->p.y,
                   &s->p.z, &s->e.x, &s->e.y, &s->e.z, &s->c.x, &s->c.y, &s->c.z, &mat) != 11) {
            fprintf(stderr, "Failed to read sphere #%u\n", i);
            fclose(f);
            exit(-1);
        }
        switch (mat) {
            case 0:
                s->refl = DIFF;
                break;
            case 1:
                s->refl = SPEC;
                break;
            case 2:
                s->refl = REFR;
                break;
            case 3:
                s->refl = LITE;
                break;
            default:
                fprintf(stderr, "Unknown material type: %d\n", mat);
                exit(-1);
        }
    }
    fclose(f);
}

int main(int argc, char* argv[]) {
    // If called with scene args, run headless CPU CLI path; otherwise run Qt app
    if (argc == 4) {
        int rays_per_light = 20000;  // default; can be adjusted
        int samples = 1;
        Sphere* spheres = NULL;
        unsigned int sphere_count = 0;

        width = atoi(argv[1]);
        height = atoi(argv[2]);
        read_scene_cpu(argv[3], &spheres, &sphere_count, &camera);

        // Slightly adjust sizes like GPU version
        height += 1;
        width += 1;

        invWidth = 14.f / (float)width;
        invHeight = 10.5f / (float)height;

        // Compute camera basis
        vsub(camera.dir, camera.target, camera.orig);
        vnorm(camera.dir);
        Vec up = {0.f, 1.f, 0.f};
        float fov = (M_PI / 180.f) * 45.f;
        vxcross(camera.x, camera.dir, up);
        vnorm(camera.x);
        vsmul(camera.x, width * fov / height, camera.x);
        vxcross(camera.y, camera.x, camera.dir);
        vnorm(camera.y);
        vsmul(camera.y, fov, camera.y);

        // Allocate and run CPU light tracing (headless)
        allocate_buffers();

        fill_pixels_preview(samples);  // Call the new function to fill pixels
        unsigned int seed0 = (unsigned int)time(NULL) | 1;
        unsigned int seed1 = seed0 ^ 0x9e3779b9u;

        double start_time = (double)time(NULL);
        for (int s = 0; s < samples; ++s) {
            for (unsigned int i = 0; i < sphere_count; ++i) {
                Sphere* light = &spheres[i];
                if (!viszero(light->e)) {
                    for (int r = 0; r < rays_per_light; ++r) {
                        Vec unit_sphere_point;
                        UniformSampleSphere(GetRandom(&seed0, &seed1), GetRandom(&seed0, &seed1),
                                            &unit_sphere_point);
                        Vec sphere_point;
                        vsmul(sphere_point, light->rad, unit_sphere_point);
                        vadd(sphere_point, sphere_point, light->p);

                        Vec normal;
                        vsub(normal, sphere_point, light->p);
                        vnorm(normal);

                        float r1 = 2.f * FLOAT_PI * GetRandom(&seed0, &seed1);
                        float r2 = GetRandom(&seed0, &seed1);
                        float r2s = sqrt(r2);

                        Vec a;
                        if (fabs(normal.x) > .1f) {
                            vinit(a, 0.f, 1.f, 0.f);
                        } else {
                            vinit(a, 1.f, 0.f, 0.f);
                        }
                        Vec u;
                        vxcross(u, a, normal);
                        vnorm(u);
                        Vec v;
                        vxcross(v, normal, u);

                        Vec ndir;
                        Vec tu, tv, tn;
                        vsmul(tu, cos(r1) * r2s, u);
                        vsmul(tv, sin(r1) * r2s, v);
                        vadd(ndir, tu, tv);
                        vsmul(tn, sqrt(1 - r2), normal);
                        vadd(ndir, ndir, tn);

                        Ray startRay;
                        startRay.o = sphere_point;
                        startRay.d = ndir;

                        RadianceLightTracing(spheres, sphere_count, &startRay, &seed0, &seed1,
                                             light);
                    }
                }
            }
        }

        double total_time = difftime((time_t)time(NULL), (time_t)start_time);
        save_ppm_host(pixels, width, height, samples, (float)total_time, MAX_VLP);

        free(pixels);
        free(counter);
        free(colors);
        if (spheres) free(spheres);

        return 0;
    } else if (argc == 1) {
        // Run Qt app with CPU rendering
        // Set defaults
        width = 800;
        height = 600;
        height += 1;
        width += 1;
        invWidth = 14.f / (float)width;
        invHeight = 10.5f / (float)height;

        vinit(camera.orig, 50.f, 44.f, 176.f);
        vinit(camera.target, 50.f, 44.f - 0.042612f, 175.f);

        // Compute camera basis so preview rendering has correct orientation
        vsub(camera.dir, camera.target, camera.orig);
        vnorm(camera.dir);
        Vec upv = {0.f, 1.f, 0.f};
        float fov = (M_PI / 180.f) * 45.f;
        vxcross(camera.x, camera.dir, upv);
        vnorm(camera.x);
        vsmul(camera.x, width * fov / height, camera.x);
        vxcross(camera.y, camera.x, camera.dir);
        vnorm(camera.y);
        vsmul(camera.y, fov, camera.y);

        allocate_buffers();

        extern int run_qt_app(int argc, char* argv[]);
        return run_qt_app(argc, argv);
    } else {
        fprintf(stderr, "Usage: %s <width> <height> <scene file>\n", argv[0]);
        return -1;
    }
}

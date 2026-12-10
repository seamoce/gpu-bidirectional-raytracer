/*
 * test_framework.h - minimal dependency-free unit test harness.
 *
 *   TEST(name) { EXPECT_TRUE(...); EXPECT_NEAR(a, b, eps); }
 *   const TestSuite my_suite = TEST_SUITE("my suite", name, ...);
 *
 * Register suites in test_main.c.
 */
#ifndef TEST_FRAMEWORK_H
#define TEST_FRAMEWORK_H

#include <math.h>
#include <stdio.h>

typedef struct TestContext
{
	int failures;
	const char* test_name;
} TestContext;

typedef void (*TestFunction)(TestContext* ctx);

typedef struct TestCase
{
	const char* name;
	TestFunction run;
} TestCase;

typedef struct TestSuite
{
	const char* name;
	const TestCase* cases;
	int case_count;
} TestSuite;

#define TEST(name) static void name(TestContext* ctx)

#define TEST_CASE(fn) {#fn, fn}
#define TEST_SUITE(suite_name, ...)                                                   \
	{                                                                                 \
		suite_name, (const TestCase[]){__VA_ARGS__},                                  \
		    (int)(sizeof((const TestCase[]){__VA_ARGS__}) / sizeof(TestCase))         \
	}

static inline void test_report_failure(TestContext* ctx, const char* file, int line, const char* message)
{
	if (++ctx->failures <= 5) /* keep output readable when an assertion sits in a loop */
		fprintf(stderr, "    FAIL %s (%s:%d): %s\n", ctx->test_name, file, line, message);
}

#define EXPECT_TRUE(cond)                                                    \
	do                                                                       \
	{                                                                        \
		if (!(cond))                                                         \
			test_report_failure(ctx, __FILE__, __LINE__, "expected " #cond); \
	} while (0)

#define EXPECT_FALSE(cond) EXPECT_TRUE(!(cond))

#define EXPECT_EQ_INT(expected, actual)                                                              \
	do                                                                                               \
	{                                                                                                \
		long long e_ = (long long)(expected), a_ = (long long)(actual);                              \
		if (e_ != a_)                                                                                \
		{                                                                                            \
			char m_[256];                                                                            \
			snprintf(m_, sizeof(m_), "%s == %s: expected %lld, got %lld", #expected, #actual, e_, a_); \
			test_report_failure(ctx, __FILE__, __LINE__, m_);                                        \
		}                                                                                            \
	} while (0)

#define EXPECT_NEAR(expected, actual, tolerance)                                                          \
	do                                                                                                    \
	{                                                                                                     \
		double e_ = (double)(expected), a_ = (double)(actual);                                            \
		if (!(fabs(e_ - a_) <= (double)(tolerance)))                                                      \
		{                                                                                                 \
			char m_[256];                                                                                 \
			snprintf(m_, sizeof(m_), "%s ~= %s: expected %.6g, got %.6g (tol %g)", #expected, #actual, e_, \
			         a_, (double)(tolerance));                                                            \
			test_report_failure(ctx, __FILE__, __LINE__, m_);                                             \
		}                                                                                                 \
	} while (0)

#define EXPECT_VEC3_NEAR(expected, actual, tolerance)            \
	do                                                           \
	{                                                            \
		RtVec3 ev_ = (expected), av_ = (actual);                 \
		EXPECT_NEAR(ev_.x, av_.x, tolerance);                    \
		EXPECT_NEAR(ev_.y, av_.y, tolerance);                    \
		EXPECT_NEAR(ev_.z, av_.z, tolerance);                    \
	} while (0)

#endif /* TEST_FRAMEWORK_H */

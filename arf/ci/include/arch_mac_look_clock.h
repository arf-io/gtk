/* The hue clock of Arf! Arch! (docs/look-settings.md, section 5.2): C11, header only, no library.
 * The same numbers as arch_mac_look.py and clock.js.
 *
 * The clock is integers of 64 bits only, so that a kernel module can use it: define AM_LOOK_NO_DOUBLE
 * there, which leaves out the one helper that reads a setting's number. (64-bit division: a 32-bit
 * kernel would need div64; ours are 64-bit.)
 *
 * Use: fill a struct am_look, then am_look_hue(&look, monotonic_microseconds, this_boot_id) gives
 * thousandths of a degree, 0..359999. */
#ifndef ARCH_MAC_LOOK_CLOCK_H
#define ARCH_MAC_LOOK_CLOCK_H

#ifdef __KERNEL__
#include <linux/types.h>
#else
#include <stdint.h>
#endif

/* Times and anchors from here on do not count: JavaScript holds whole numbers exactly only below it. */
#define AM_LOOK_LIMIT ((int64_t)1 << 53)
/* A thousand turns, in millionths: after it every rate in thousandths is at a whole turn again. */
#define AM_LOOK_WRAP ((int64_t)1000000000)

/* Written when the speed or the direction changes: at time t0 the clock stood at g0. */
struct am_look_anchor {
	const char *boot;	/* may be null */
	int64_t t0;		/* monotonic microseconds */
	int64_t g0;		/* millionths of a turn */
};

struct am_look {
	int64_t turn_seconds;	/* 0: the hue stands still */
	int64_t backward;	/* 1 when the direction is "backward" */
	struct am_look_anchor anchor;
	int64_t rate;		/* the part's, in thousandths */
	int64_t start;		/* millidegrees */
	int64_t offset;		/* the part's, millidegrees */
	int64_t pointer;	/* 1 for the pointer, which has no start hue */
};

static inline int64_t am_look_clamp(int64_t v, int64_t low, int64_t high)
{
	return v < low ? low : v > high ? high : v;
}

/* Never negative, and the quotient rounds down: b is above 0. */
static inline int64_t am_look_mod(int64_t a, int64_t b)
{
	return a % b < 0 ? a % b + b : a % b;
}

static inline int64_t am_look_floor_div(int64_t a, int64_t b)
{
	return a % b < 0 ? a / b - 1 : a / b;
}

/* An empty or missing boot id is no boot. */
static inline int am_look_same_boot(const char *a, const char *b)
{
	if (!a || !b || !*a)
		return 0;
	while (*a && *a == *b) {
		a++;
		b++;
	}
	return *a == *b;
}

/* G: millionths of a turn at time t, reduced to a thousand turns. */
static inline int64_t am_look_turns(const struct am_look *look, int64_t t, const char *boot)
{
	const struct am_look_anchor *a = &look->anchor;
	int64_t t0 = 0, g0 = 0, turn, turned;

	if (look->turn_seconds <= 0)
		return 0;
	turn = am_look_clamp(look->turn_seconds, 20, 1800);
	t = am_look_clamp(t, 0, AM_LOOK_LIMIT - 1);
	if (am_look_same_boot(a->boot, boot) && a->t0 >= 0 && a->t0 < AM_LOOK_LIMIT &&
	    a->g0 > -AM_LOOK_LIMIT && a->g0 < AM_LOOK_LIMIT) {
		t0 = a->t0;
		g0 = a->g0;
	}
	turned = am_look_mod(am_look_floor_div(t - t0, turn), AM_LOOK_WRAP);
	return am_look_mod(am_look_mod(g0, AM_LOOK_WRAP) + (look->backward ? -turned : turned), AM_LOOK_WRAP);
}

/* The part's hue at time t, millidegrees. */
static inline int64_t am_look_hue(const struct am_look *look, int64_t t, const char *boot)
{
	int64_t rate = am_look_clamp(look->rate, 0, 40000);
	int64_t start = look->pointer ? 0 : am_look_clamp(look->start, 0, 360000);
	int64_t offset = am_look_clamp(look->offset, -360000, 360000);
	int64_t part = rate * am_look_turns(look, t, boot) / 1000 % 1000000;

	return am_look_mod(start + offset + part * 360 / 1000, 360000);
}

#ifndef AM_LOOK_NO_DOUBLE
/* A setting's number in thousandths: clamped to low..high (not a number counts as 0), times 1000,
 * to the nearest whole, halves up. Not for the kernel. */
static inline int64_t am_look_milli(double value, int64_t low, int64_t high)
{
	double v = value != value ? 0 : value < low ? low : value > high ? high : value;
	double p = v * 1000;
	int64_t f = (int64_t)p;

	if ((double)f > p)
		f--;
	return p - (double)f >= 0.5 ? f + 1 : f;
}
#endif /* AM_LOOK_NO_DOUBLE */

#ifndef AM_LOOK_NO_DOUBLE
/* The turning highlight (section 6), the same as accent.js. Link with -lm. */
#include <math.h>

/* The instant the step began that t is in: monotonic microseconds, a multiple of the step. */
static inline int64_t am_look_step_start(int64_t t, int64_t step_ms)
{
	return t - am_look_mod(t, step_ms * 1000);
}

/* A setting times its scales, held inside low..high; not a number counts as low. */
static inline double am_look_scaled(double value, double global_scale, double part_scale,
				    double low, double high)
{
	double v = value * global_scale * part_scale;

	return v >= low ? (v > high ? high : v) : low;
}

static inline void am_look_linear(double lightness, double chroma, double hue, double *rgb)
{
	double h = hue * 3.14159265358979323846 / 180;
	double a = chroma * cos(h), b = chroma * sin(h);
	double l = pow(lightness + 0.3963377774 * a + 0.2158037573 * b, 3);
	double m = pow(lightness - 0.1055613458 * a - 0.0638541728 * b, 3);
	double s = pow(lightness - 0.0894841775 * a - 1.2914855480 * b, 3);

	rgb[0] = 4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s;
	rgb[1] = -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s;
	rgb[2] = -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s;
}

/* 0xrrggbb of oklch(lightness chroma hue), hue in degrees; chroma goes down by 5 % until sRGB
 * can show it. */
static inline uint32_t am_look_rgb(double lightness, double chroma, double hue)
{
	double rgb[3];
	uint32_t out = 0;
	int i;

	am_look_linear(lightness, chroma, hue, rgb);
	for (i = 0; i < 200; i++) {
		if (rgb[0] >= -1e-6 && rgb[0] <= 1.000001 && rgb[1] >= -1e-6 && rgb[1] <= 1.000001 &&
		    rgb[2] >= -1e-6 && rgb[2] <= 1.000001)
			break;
		chroma *= 0.95;
		am_look_linear(lightness, chroma, hue, rgb);
	}
	for (i = 0; i < 3; i++) {
		double c = rgb[i] < 0 ? 0 : rgb[i] > 1 ? 1 : rgb[i];
		double v = c <= 0.0031308 ? 12.92 * c : 1.055 * pow(c, 1 / 2.4) - 0.055;

		out = out << 8 | (uint32_t)(v * 255 + 0.5);
	}
	return out;
}
#endif

#endif

#include "shauna/fbt/simulation/core/floor_finder.h"

#include <cstdio>

using namespace shauna::fbt::simulation;
using outcome = floor_finder::outcome;

static int failures = 0;
#define CHECK(cond)                                                 \
	do                                                          \
	{                                                           \
		if (not(cond))                                      \
		{                                                   \
			++failures;                                 \
			printf("FALLO línea %d: %s\n", __LINE__, #cond); \
		}                                                   \
	} while (0)

constexpr float H = 1.78;
constexpr float eyes = 0.936f * H;
constexpr float low = 3.37f - eyes;

struct session
{
	floor_finder f;
	int64_t now = 1'000'000'000'000;

	outcome tpose(float head)
	{
		now += 5'000'000'000;
		return f.calibrate(head, H, now);
	}
	bool stay(float head, float seconds, float forward = 0, float height = H)
	{
		bool changed = false;
		for (float t = 0; t < seconds; t += 1 / 90.f)
		{
			now += 11'111'111;
			changed |= f.watch(head, forward, 0, height, now).has_value();
		}
		return changed;
	}
	bool floor_is(float expected)
	{
		if (std::abs(f.floor() - expected) < 0.02)
			return true;
		printf("suelo a %.2f, tenía que ser %.2f\n", f.floor(), expected);
		return false;
	}
};

int main()
{
	{
		session s;
		CHECK(s.tpose(3.37) == outcome::moved and s.floor_is(low));
		CHECK(s.tpose(2.48) == outcome::kept and s.floor_is(low));
		CHECK(not s.stay(3.37, 10) and s.floor_is(low));
	}
	{
		session s;
		CHECK(not s.stay(3.37, 1.5));
		CHECK(s.stay(3.37, 1) and s.floor_is(low));
		CHECK(not s.stay(3.37, 10) and not s.stay(low + 0.8, 10) and not s.stay(low + 0.2, 10, 0.95));
	}
	{
		session s;
		s.stay(low + 1.2, 5);
		CHECK(s.stay(3.37, 3) and s.floor_is(low));
	}
	{
		session s;
		s.f.set(0.81);
		CHECK(s.stay(3.37, 3) and s.floor_is(low));
	}
	{
		session s;
		CHECK(s.tpose(1.22) == outcome::moved and s.floor_is(1.22f - eyes));
		CHECK(not s.stay(1.22, 10));
		CHECK(s.stay(eyes, 3) and s.floor_is(0));
	}
	{
		session s;
		s.tpose(3.37);
		CHECK(s.tpose(low + 1.2f) == outcome::kept);
		CHECK(s.tpose(low + 1.2f) == outcome::moved and s.floor_is(low + 1.2f - eyes));
	}
	{
		session s;
		s.tpose(3.37);
		CHECK(s.tpose(low + 1.2f) == outcome::kept);
		s.stay(low + 1.2f, 30);
		CHECK(s.tpose(low + 1.2f) == outcome::kept and s.floor_is(low));
	}
	{
		session s;
		s.f.set(-1);
		s.f.set_by_hand();
		CHECK(not s.stay(eyes, 20) and s.floor_is(-1));
		CHECK(s.tpose(eyes) == outcome::moved and s.floor_is(0));
	}
	{
		session s;
		s.tpose(3.37);
		s.f.forget();
		CHECK(s.stay(eyes, 3) and s.floor_is(0));
	}
	{
		session s;
		s.tpose(eyes);
		CHECK(not s.stay(eyes + 0.4, 0.8) and not s.stay(eyes + 0.12, 20) and not s.stay(0.15, 20, 0.95));
		session u;
		for (int i = 0; i < 20; ++i)
			CHECK(not u.stay(eyes + 0.3 + (i % 2) * 0.2, 0.5));
	}
	{
		session s;
		CHECK(s.f.calibrate(3.37, 0, s.now) == outcome::unknown_height and not s.stay(3.37, 10, 0, 0) and s.floor_is(0));
	}
	printf(failures ? "suelo: %d fallos\n" : "suelo: todo correcto\n", failures);
	return failures != 0;
}

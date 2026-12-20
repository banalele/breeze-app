#include <ramen.hpp>
#include <ramenx/time.hpp>
#include <zephyr/kernel.h>
#include <zephyr/ztest.h>

namespace
{

atomic_t count{};
atomic_t delta_count{};
atomic_t positive_delta{};
atomic_t dedicated_thread{};
k_thread* test_thread{};
ramen::Pushable<k_ticks_t> delta_sink = [](const k_ticks_t& delta) {
	if (delta > 0)
	{
		atomic_set(&positive_delta, 1);
	}
	atomic_inc(&delta_count);
};
ramen::Pushable<> frame_sink = [] {
	if (k_current_get() != test_thread)
	{
		atomic_set(&dedicated_thread, 1);
	}
	atomic_inc(&count);
};

} // namespace

ZTEST(ramenx_time, test_frame_provider)
{
	atomic_set(&count, 0);
	atomic_set(&delta_count, 0);
	atomic_set(&positive_delta, 0);
	atomic_set(&dedicated_thread, 0);
	test_thread = k_current_get();

	static ramen::FrameProvider<1024> provider({
	    .period = K_MSEC(10),
	    .priority = 2,
	    .name = "frame_provider",
	});
	provider.out_delta >> delta_sink;
	provider.out >> frame_sink;
	provider.start();
	k_sleep(K_MSEC(45));

	zassert_true(atomic_get(&count) >= 3, "periodic callback did not run enough times");
	zassert_true(atomic_get(&delta_count) >= 3, "delta output did not run enough times");
	zassert_true(atomic_get(&positive_delta) != 0, "delta output must be positive");
	zassert_equal(atomic_get(&dedicated_thread), 1, "frame must run on its workqueue thread");
}

ZTEST_SUITE(ramenx_time, NULL, NULL, NULL, NULL, NULL);

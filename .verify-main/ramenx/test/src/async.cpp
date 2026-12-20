#include "zephyr/sleep.h"
#include <ramen.hpp>
#include <ramenx/async.hpp>
#include <array>
#include <cstring>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/ztest.h>

LOG_MODULE_REGISTER(ASYNC_TEST);

namespace
{

struct TraceRecord
{
	int value;
	bool in_isr;
	k_thread* thread;
	const char* thread_name;
};

atomic_t trace_count{};
atomic_t timer_isr_count{};
std::array<TraceRecord, 32> trace_records{};

class Sensor
{
public:
	/**
	 * @brief 在中断上下文触发的"传感器"数据
	 *
	 */
	ramen::Pusher<int> out_isr{};

	Sensor()
	{
		k_timer_init(&timer_, tick, nullptr);
		timer_.user_data = this;
	}
	void start() { k_timer_start(&timer_, K_NO_WAIT, K_MSEC(10)); }
	Sensor(Sensor&&) = delete;
	Sensor& operator=(const Sensor&) = delete;
	Sensor& operator=(Sensor&&) = delete;

private:
	k_timer timer_{};
	atomic_t cnt_{};
	static void tick(k_timer* timer)
	{
		auto& self = *static_cast<Sensor*>(timer->user_data);
		if (k_is_in_isr())
		{
			atomic_inc(&timer_isr_count);
		}
		atomic_inc(&self.cnt_);
		// 中断直接输出数据
		auto value = static_cast<int>(self.cnt_);
		self.out_isr(value);
	}
};

class Tracer
{
public:
	ramen::Pushable<int> in = [](const int& v) { Tracer::trace(v); };

private:
	static void trace(int v)
	{
		const auto index = atomic_inc(&trace_count);
		if (index < static_cast<atomic_val_t>(trace_records.size()))
		{
			trace_records[index] = {
				.value = v,
				.in_isr = k_is_in_isr(),
				.thread = k_current_get(),
				.thread_name = k_thread_name_get(k_current_get()),
			};
		}
		if (k_is_in_isr())
		{
			LOG_INF("Context: ISR. Sensor Value is %d", v);
		}
		else
		{
			const auto* thread_name = k_thread_name_get(k_current_get());
			LOG_INF("Context: thread '%s', sensor value is %d", thread_name ? thread_name : "null", v);
		}
	}
};

Sensor sensor{};
Tracer tracer{};
ramen::QueueDispatcher<int, 2048, 4, ramen::OverflowPolicy::DropOldest> dispatcher(
    {.priority = 1, .name = "sensor_dispatcher"}
);

} // namespace

/*
 * 连接关系:
 * sensor >> dispatcher >> trace
 */
void test_async_dispatcher_impl(k_timeout_t time)
{
	LOG_INF("Async demo started.");

	sensor.out_isr >> dispatcher.in;
	dispatcher.out >> tracer.in;

	LOG_INF("Async actor connected.");
	dispatcher.start();
	sensor.start();

	LOG_INF("Async actor started.");

	dispatcher.in(11111);
	tracer.in(66);

	k_sleep(time);
}

ZTEST(ramenx_async, test_async_dispatcher)
{
	atomic_set(&trace_count, 0);
	atomic_set(&timer_isr_count, 0);
	const auto* test_thread = k_current_get();
	test_async_dispatcher_impl(K_MSEC(200));

	const auto trace_count_value = atomic_get(&trace_count);
	zassert_true(atomic_get(&timer_isr_count) >= 1, "sensor timer should run in ISR context");
	zassert_true(trace_count_value >= 3, "dispatcher should deliver direct and timer-generated values");

	bool found_direct = false;
	bool found_dispatched = false;
	for (int i = 0; i < trace_count_value && i < static_cast<int>(trace_records.size()); ++i)
	{
		const auto& record = trace_records[i];
		zassert_false(record.in_isr, "tracer must never execute in ISR context");
		if (record.value == 66)
		{
			found_direct = true;
			zassert_equal(record.thread, test_thread, "direct input should run on the test thread");
			zassert_true(record.thread_name != nullptr, "test thread should have a name");
			zassert_true(std::strcmp(record.thread_name, "test_async_dispatcher") == 0,
			             "direct input ran on an unexpected thread");
		}
		if (record.value == 11111 || record.value == 1)
		{
			found_dispatched = true;
			zassert_true(record.thread_name != nullptr, "dispatcher thread should have a name");
			zassert_true(std::strcmp(record.thread_name, "sensor_dispatcher") == 0,
			             "queued input ran outside the dispatcher thread");
		}
	}
	zassert_true(found_direct, "direct tracer invocation was not observed");
	zassert_true(found_dispatched, "queued tracer invocation was not observed");
}

ZTEST_SUITE(ramenx_async, NULL, NULL, NULL, NULL, NULL);

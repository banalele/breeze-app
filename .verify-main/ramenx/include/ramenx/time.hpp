/**
 * @file time.hpp
 * @brief 时间驱动的 Ramen actors.
 */
#pragma once

#include "zephyr/sys/__assert.h"
#include "zephyr/sys/atomic.h"
#include <cstddef>
#include <ramen.hpp>
#include <zephyr/kernel.h>

namespace ramen
{

struct FrameConfig
{
	k_timeout_t period;
	int priority;
	const char* name = nullptr;
};

/**
 * @brief 在专用 workqueue 上周期产生 frame 事件.
 *
 * @tparam StackSize 专用 workqueue 线程栈大小.
 */
template <std::size_t StackSize>
    requires(StackSize > 0)
class FrameProvider
{
public:
	Pusher<> out{};
	Pusher<k_ticks_t> out_delta{};

	explicit FrameProvider(FrameConfig conf) noexcept
	    : period_ticks_(conf.period.ticks)
	{
		ctx_.provider = this;
		k_work_queue_init(&work_queue_);
		k_work_init_delayable(&ctx_.work, work_handler);

		const k_work_queue_config config{
		    .name = conf.name,
		    .no_yield = false,
		    .essential = false,
		};
		k_work_queue_start(&work_queue_, stack_, K_KERNEL_STACK_SIZEOF(stack_), conf.priority, &config);
	}

	/**
	 * @brief 析构销毁句柄. 务必手动stop.
	 *
	 */
	~FrameProvider() noexcept
	{
		if (atomic_get(&started_) != 0)
		{
			(void)k_work_queue_drain(&work_queue_, true);
			(void)k_work_queue_stop(&work_queue_, K_FOREVER);
		}
	}

	FrameProvider(const FrameProvider&) = delete;
	FrameProvider& operator=(const FrameProvider&) = delete;
	FrameProvider(FrameProvider&&) = delete;
	FrameProvider& operator=(FrameProvider&&) = delete;

	void start() noexcept
	{
		if (atomic_cas(&started_, 0, 1))
		{
			const auto now = k_uptime_ticks();
			last_tick_ = now;
			deadline_ = now + period_ticks_;
			(void)k_work_reschedule_for_queue(&work_queue_, &ctx_.work, K_TIMEOUT_ABS_TICKS(deadline_));
		}
		else
		{
			__ASSERT_NO_MSG(false);
		}
	}

private:
	/**
	 * @brief work 上下文. 需保持 standard-layout, 才能对 work 安全使用 CONTAINER_OF.
	 */
	struct WorkContext
	{
		k_work_delayable work{};
		FrameProvider* provider{};
	};

	const k_ticks_t period_ticks_;
	k_work_q work_queue_{};
	K_KERNEL_STACK_MEMBER(stack_, StackSize);
	WorkContext ctx_{};
	k_ticks_t deadline_{};
	k_ticks_t last_tick_{};
	atomic_t started_{};

	static void work_handler(k_work* work)
	{
		auto* delayable = k_work_delayable_from_work(work);
		auto* ctx = CONTAINER_OF(delayable, WorkContext, work);
		ctx->provider->on_tick();
	}

	void on_tick() noexcept
	{
		const auto now = k_uptime_ticks();
		const auto delta = now - last_tick_;
		last_tick_ = now;
		out_delta(delta);
		out();

		deadline_ += period_ticks_;
		if (deadline_ <= now)
		{
			deadline_ = now + period_ticks_;
		}
		(void)k_work_reschedule_for_queue(&work_queue_, &ctx_.work, K_TIMEOUT_ABS_TICKS(deadline_));
	}
};

} // namespace ramen

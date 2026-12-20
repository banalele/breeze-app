/**
 * @file chassis_omni.hpp
 * @author River-zzZ25 (silver250928@outlook.com)
 * @brief 全向轮底盘模块相关配置定义
 * @version 0.1
 * @date 2026-12-09
 *
 * @copyright Copyright (c) 2026 RobotPilots-SZU
 *
 */
#pragma once

#include "breeze/models/control.hpp"
#include "breeze/models/device.hpp"
#include "breeze/models/unit.hpp"
#include "config.hpp"
#include "ramen.hpp"
#include "robotpilots/algorithm/pid.hpp"
#include <cstdint>
#include <etl/array.h>
#include <ramenx/logic.hpp>

namespace breeze::chassis::omni
{
#pragma region config

/**
 * @brief 底盘电机配置
 *
 */
struct MotorConfig
{
	WheelConfig LeftFront;   // 左前
	WheelConfig LeftBehind;  // 左后
	WheelConfig RightFront;  // 右前
	WheelConfig RightBehind; // 右后
};

#pragma endregion

#pragma region control

/**
 * @brief 底盘控制
 * @note 通过外部 InTick 输入驱动, 不持有线程; Target 只保存最新目标,
 *       控制在推送 InTick 的上下文执行, 需由单一周期源串行推送.
 */
class Module
{
public:
	/**
	 * @brief Construct a new Module object
	 * @note 底盘初始化
	 *
	 * @param chassisConfig 底盘配置
	 * @param motorConfig 底盘电机配置
	 */
	Module(const Config& chassisConfig, const MotorConfig& motorConfig);

	/**
	 * @brief 重置底盘内部状态
	 *
	 */
	void Reset();

	/**
	 * @brief 周期更新入口
	 * @note 每推送一次执行一次控制更新, 控制间隔由内部用 k_uptime_delta() 计算
	 */
	ramen::Pushable<> InTick;

	/**
	 * @brief 底盘控制目标值接收接口
	 *
	 * @param ChassisCmd 底盘运动速度目标
	 */
	ramen::Pushable<models::ChassisCmd> Target;

	/**
	 * @brief 底盘电机反馈拉取接口
	 *
	 * @param MotorReport 电机的反馈
	 */
	ramen::Puller<models::MotorReport> LeftFrontReport;   // 左前
	ramen::Puller<models::MotorReport> LeftBehindReport;  // 左后
	ramen::Puller<models::MotorReport> RightFrontReport;  // 右前
	ramen::Puller<models::MotorReport> RightBehindReport; // 右后

	/**
	 * @brief 推送电机输出接口
	 * @note 全向轮底盘一般使用四个大疆电机，只支持力矩输出
	 *
	 * @param float 电机力矩输出(N·m)
	 */
	ramen::Pusher<float> LeftFrontTorque;   // 左前
	ramen::Pusher<float> LeftBehindTorque;  // 左后
	ramen::Pusher<float> RightFrontTorque;  // 右前
	ramen::Pusher<float> RightBehindTorque; // 右后

	/**
	 * @brief 推送底盘当前速度接口
	 * @note 坐标系为相对于底盘的坐标系，与云台坐标系不同
	 *
	 * @param ChassisCmd 底盘当前速度
	 *
	 */
	ramen::Pusher<models::ChassisCmd> CurrentSpeed;

private:
	Config _chassisConfig;         // 底盘配置
	MotorConfig _motorConfig;      // 底盘电机配置
	models::ChassisCmd _target{};  // 最近一次目标, 由 InTick 驱动更新
	std::int64_t _lastPidTime{-1}; // 上一次 pid 调用时间，-1 表示尚未建立计时基准

	struct Pid // 底盘电机pid控制器
	{
		robotpilots::algorithm::Pid<float> LeftFront;
		robotpilots::algorithm::Pid<float> LeftBehind;
		robotpilots::algorithm::Pid<float> RightFront;
		robotpilots::algorithm::Pid<float> RightBehind;

		void Reset()
		{
			LeftFront.Reset();
			LeftBehind.Reset();
			RightFront.Reset();
			RightBehind.Reset();
		}
	} _pid;

	struct WheelSpeed // 底盘轮子速度（以推动底盘前进为正）
	{
		models::Meter<float> LeftFront;
		models::Meter<float> LeftBehind;
		models::Meter<float> RightFront;
		models::Meter<float> RightBehind;
	};
	struct MotorRpmError // 底盘电机转速误差（rpm）
	{
		models::Rpm<float> LeftFront;
		models::Rpm<float> LeftBehind;
		models::Rpm<float> RightFront;
		models::Rpm<float> RightBehind;
	};

	struct MotorReport // 底盘电机反馈
	{
		models::MotorReport LeftFront;   // 左前
		models::MotorReport LeftBehind;  // 左后
		models::MotorReport RightFront;  // 右前
		models::MotorReport RightBehind; // 右后
	};
	struct MotorOutput // 底盘电机输出（N*m）
	{
		float LeftFront;   // 左前
		float LeftBehind;  // 左后
		float RightFront;  // 右前
		float RightBehind; // 右后
	};

	MotorOutput PidUpdate(const MotorRpmError& error); // 底盘pid解算

	WheelSpeed OmniSolve(const breeze::models::ChassisCmd& target) const; // 全向轮解算

	models::ChassisCmd CurrentSpeedSolve(const MotorReport& report) const; // 底盘当前速度解算

	void OutputUpdate(const models::ChassisCmd& target); // 底盘电机输出更新
};

#pragma endregion

} // namespace breeze::chassis::omni

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "conf_task.hpp"
#include "device.hpp"				// 设备
#include "module.h"

LOG_MODULE_REGISTER(all_task, LOG_LEVEL_INF);

extern "C" void StartSystemUpdateTask(void *arg1, void *arg2, void *arg3)
{
    LOG_INF("System Task started");
    LOG_INF("System Task started");
    while (true)
    {
        k_sleep(K_MSEC(1));
    }
}

/* Update Task 每次循环的实际周期, 单位: 毫秒(ms), 供调试/监视使用 */
uint32_t cycle_time = 0;

/* ==================== 3508 速度环测试 ==================== */
/* 时序: 正转 10rad/s 持续 15s -> 反转 10rad/s 持续 15s, 循环 3 次后一直正转 */

typedef enum
{
    SPEED_TEST_FORWARD = 0,
    SPEED_TEST_REVERSE,
    SPEED_TEST_FORWARD_FOREVER,
} speed_test_phase_e;

/* 每台底盘电机一个速度环 */
static pid_ctrl_t chassis_speed_pid[RMMOTOR_CNT];

static void Speed_Test_PID_Init(void)
{
    for (int i = 0; i < RMMOTOR_CNT; i++)
    {
        pid_ctrl_t *pid = &chassis_speed_pid[i];
        *pid = {};
        pid->kp = 0.5f;
        pid->ki = 0.0005f;      /* 积分项未乘周期, 1kHz 下需取很小 */
        pid->kd = 0.0f;
        pid->integral_max = 10000.0f;
        pid->out_max = 5.0f;    /* 输出力矩限幅, N*m */
    }
}

/* 换向前清掉历史量, 防止积分饱和造成的反向冲击 */
static void Speed_Test_PID_Reset(void)
{
    for (int i = 0; i < RMMOTOR_CNT; i++)
    {
        pid_ctrl_t *pid = &chassis_speed_pid[i];
        pid->integral = 0.0f;
        pid->last_err = 0.0f;
        pid->out = 0.0f;
        pid->last_dout = 0.0f;
    }
}

/* 返回当前阶段的目标转速(rad/s) */
static float Speed_Test_Get_Target(void)
{
    static speed_test_phase_e phase = SPEED_TEST_FORWARD;
    static uint32_t phase_start = 0;
    static uint8_t loop_done = 0;
    static bool started = false;

    if (!started)
    {
        started = true;
        phase_start = k_uptime_get_32();
    }

    if ((phase != SPEED_TEST_FORWARD_FOREVER) &&
        (k_uptime_get_32() - phase_start >= 15000u))    /* 每个方向 15s */
    {
        phase_start = k_uptime_get_32();
        if (phase == SPEED_TEST_FORWARD)
        {
            phase = SPEED_TEST_REVERSE;
        }
        else /* 一个反转阶段结束, 计一次完整循环 */
        {
            loop_done++;
            phase = (loop_done >= 3u) ? SPEED_TEST_FORWARD_FOREVER  /* 3 次后一直正转 */
                                      : SPEED_TEST_FORWARD;
        }
        Speed_Test_PID_Reset();
    }

    return (phase == SPEED_TEST_REVERSE) ? -10.0f : 20.0f;   /* rad/s */
}

extern "C" void StartUpdateTask(void *arg1, void *arg2, void *arg3)
{
    LOG_INF("Update Task started");
    Speed_Test_PID_Init();
    uint32_t cycle_last = k_cycle_get_32();
    while (true)
    {
        /* 等待 1ms 定时器节拍（中断里 k_sem_give 唤醒本线程） */
        k_sem_take(&infantry_down_test::update_timer_sem, K_FOREVER);

        /* 计算本次循环的实际周期(ms) */
        uint32_t cycle_now = k_cycle_get_32();
        cycle_time = k_cyc_to_ms_near32(cycle_now - cycle_last);
        cycle_last = cycle_now;

        breeze::Imu_Process();
        // for (int i = 0; i < GIMBAL_CNT; i++)
        // {
        //     gimbal_motor[i].single_set_torque(&gimbal_motor[i]);
        // }
        // dail_motor.single_set_torque(&dail_motor);

        /* 速度环测试: 给定的目标转速随阶段(正转/反转/一直正转)变化 */
        float speed_target = Speed_Test_Get_Target();
        for (int i = 0; i < RMMOTOR_CNT; i++)
        {
            pid_ctrl_t *pid = &chassis_speed_pid[i];
            pid->target = speed_target;
            pid->measure = chassis_motor[i].rx_info->speed;
            pid->err = pid->target - pid->measure;
            single_pid_ctrl(pid);

            chassis_motor[i].tx_info->torque = pid->out;
            chassis_motor[i].single_set_torque(&chassis_motor[i]);
        }
    }
}

extern "C" void StartHeartbeatTask(void *arg1, void *arg2, void *arg3)
{
    LOG_INF("Heartbeat Task started");
    while (true)
    {
        Motor_Heartbeat();

        /* 喂狗 */
        IWDG_Feed(iwdg_dev, IWDG_Channel_ID);
        
        k_sleep(K_MSEC(100));
    }
}

// VOFA+ JustFloat模式 帧尾
static const uint8_t vofa_tail[4] = {0x00, 0x00, 0x80, 0x7F};

extern "C" void StartMonitorTask(void *arg1, void *arg2, void *arg3)
{
    LOG_INF("Monitor Task started");
    while (true)
    {

        
		// 发送数据
        float vofa_data[] = {
            (float)k_uptime_get_32() / 1000.0f,
            (float)cycle_time,
            (float)chassis_motor[0].rx_info->encoder_speed,
            (float)chassis_motor[1].rx_info->encoder_speed,
        };
        SEGGER_RTT_Write(RTT_CH_VOFA_1, vofa_data, sizeof(vofa_data));
        SEGGER_RTT_Write(RTT_CH_VOFA_1, vofa_tail, sizeof(vofa_tail));

        k_sleep(K_MSEC(10));
    }
}

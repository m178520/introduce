#include "user_global.h"

#include "cmsis_os2.h"
#include "FreeRTOS.h"
#include "task.h"

#if LOG_USE_RTC
#include "rtc.h"
#endif

#define TASK_INFO_MAX   12   /* >= uxTaskGetNumberOfTasks()，留点余量 */

extern osMutexId_t PrintMutexHandle;
extern osMutexAttr_t PrintMutex_attributes;

#if LOG_USE_RTC

/* 用于星期的显示 */
static const char *ucWeekDay[7] =
{
	"Mon",
	"Tue",
	"Wed",
	"Thu",
	"Fri",
	"Sat",
	"Sun"
};
#endif

/*
*********************************************************************************************************
*	函 数 名: App_Printf
*	功能说明: 线程安全的printf方式		  			  
*	形    参: 同printf的参数。
*             在C中，当无法列出传递函数的所有实参的类型和数目时,可以用省略号指定参数表
*	返 回 值: 无
*********************************************************************************************************
*/

void  RTC_LOG_Printf(const char *fmt, ...)
{
    char  buf_str[200 + 1]; /* 特别注意，如果printf的变量较多，注意此局部变量的大小是否够用 */
    va_list   v_args;

		
    va_start(v_args, fmt);
   (void)vsnprintf((char       *)&buf_str[0],
                   (size_t      ) sizeof(buf_str),
                   (char const *) fmt,
                                  v_args);
    va_end(v_args);
#if LOG_USE_RTC
		char buf[64];
    if(g_tRTC.Enable == 1)
    {
        RTC_ReadClock(); // 填充 g_tRTC.Year/Mon/Day/Hour/Min/Sec/Week
        sprintf(buf, "%04d/%02d/%02d %02d:%02d:%02d %s ",
                g_tRTC.Year,
                g_tRTC.Mon,
                g_tRTC.Day,
                g_tRTC.Hour,
                g_tRTC.Min,
                g_tRTC.Sec,
                ucWeekDay[g_tRTC.Week - 1]);
    }
		else
    {
        buf[0] = '\0'; // RTC未就绪，前缀为空
    }
#endif

	/* 互斥操作 */
    osMutexAcquire(PrintMutexHandle, osWaitForever);
		
#if LOG_USE_RTC
    printf("%s%s", buf, buf_str);
#else
		printf("%s", buf_str);
#endif

    osMutexRelease(PrintMutexHandle);
}

static const char *TaskStateStr(eTaskState st)
{
    switch (st)
    {
        case eRunning:   return "RUN";   /* 正在跑 */
        case eReady:     return "RDY";   /* 就绪 */
        case eBlocked:   return "BLK";   /* 阻塞(等信号量/延时) */
        case eSuspended: return "SUS";   /* 挂起 */
        case eDeleted:   return "DEL";   /* 已删除(TCB 还没回收) */
        default:         return "INV";
    }
}

/*
*********************************************************************************************************
*	函 数 名: DispTaskInfo
*	功能说明: 将Freertos任务信息通过串口打印出来
*	形    参：无
*	返 回 值: 无
*********************************************************************************************************
*/
void DispTaskInfo(void)
{
		static TaskStatus_t buf[TASK_INFO_MAX];   /* 放 static，别放栈上 */
    UBaseType_t n, i;
    configRUN_TIME_COUNTER_TYPE total_rt = 0;

    if (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED)
    {
        RTC_LOG_Printf("scheduler not started\r\n");
        return;
    }

    /* 把全部 TCB 快照到 buf，total_rt 返回“自启动以来的总运行时间计数” */
    n = uxTaskGetSystemState(buf, TASK_INFO_MAX, &total_rt);
    if (n == 0)
    {
        RTC_LOG_Printf("uxTaskGetSystemState failed (TRACE_FACILITY off?)\r\n");
        return;
    }

    RTC_LOG_Printf("===============================================================\r\n");
    RTC_LOG_Printf(" Prio  State  FreeStack MaxUsedStack  CPU%   Name\r\n");
    RTC_LOG_Printf("  优先级 状态  剩余栈(字) 已用峰值(字)  占用  任务名\r\n");

    for (i = 0; i < n; i++)
    {
        double cpu = 0.0;

        if (total_rt > 0)
        {
            cpu = 100.0 * (double)buf[i].ulRunTimeCounter / (double)total_rt;
        }

        RTC_LOG_Printf("  %3u   %s   %6u     %6u      %5.2f  %s\r\n",
                       (unsigned)buf[i].uxCurrentPriority,
                       TaskStateStr(buf[i].eCurrentState),
                       (unsigned)buf[i].usStackHighWaterMark,   /* 单位：字 */
                       (unsigned)buf[i].usStackHighWaterMark,   /* 峰值用量需配合总深度，见下文 */
                       cpu,
                       buf[i].pcTaskName);
    }
}
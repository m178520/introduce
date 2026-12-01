# 调试lvgl遇到的坑

## LTDC 需要开启Register CallBack
>! cubemx Project Manager 界面中 最右侧Register CallBack栏中找到LTDC开启

## freertos 中硬件中断的优先级
freertos 中硬件中断的优先级必须大于8，不然会卡死，freertos做的保护，高于8的抢断任务freertos认为会有危险，
就主动卡死

```test
为什么是8呢
STM32 实际只实现高 4 位优先级（大部分芯片），低 4 位是无效保留位：
CubeMX 配置 `n` → 寄存器值 = `n << 4`
- CubeMX 优先级 0 → 寄存器值 = `0 << 4 = 0`  → 0 < 128 → 触发 ASSERT
- CubeMX 优先级 7 → 寄存器值 = `7 << 4 = 112` → 112 < 128 → 触发 ASSERT
- CubeMX 优先级 8 → 寄存器值 = `8 << 4 = 128` → 128 >=128 ✅ 合法
- CubeMX 优先级 10 → `10 <<4 = 160` → 160 >=128 ✅ 合法
```
## FreeRTOS不支持osMutexRobust
>在lv_cmsis_rtos2中不支持osMutexRobust,源码不支持，会mutex创建失败
```c
lv_result_t lv_mutex_init(lv_mutex_t * mutex)
{
    const osMutexAttr_t Thread_Mutex_attr = {
        "LVGLMutex",
        osMutexRecursive | osMutexPrioInherit | 不支持osMutexRobust,//不支持osMutexRobust
    };

    *mutex = osMutexNew(&Thread_Mutex_attr);
    if(*mutex == NULL)  {
        LV_LOG_WARN("Error: failed to create cmsis-rtos mutex");
        return LV_RESULT_INVALID;
    }

    return LV_RESULT_OK;

}
```

## lvgl中GPU STM32-DMA2D
>其中的DMA2D是将渲染好的数据传输至画布中，而不是guix中用DMA2D将画布数据传输至LTDC缓冲区中。
>在direct模式下是直接传输至LTDC的背景缓冲区。在partial模式下是搬运至定义的缓冲区，从缓冲区搬移至LTDC读缓冲区是cpu搬运，而且此过程不允许使用DMA2D

## 硬件中断配置
>LDTC与DMA2D的中断必须都打开，有一些同步的信号量需要在中断中触发

## I/O巨坑
>LTDC配置时一定需要将其I/O口配置为very HIGH的模式

## FMC巨坑
>fmc的突发必须使能，不然会白色条纹

## 内存安排
>这里是lvgl中申请内存使用的空间
```c
#if LV_USE_STDLIB_MALLOC == LV_STDLIB_BUILTIN
    /** Size of memory available for `lv_malloc()` in bytes (>= 2kB) */
    #define LV_MEM_SIZE (24 * 1024* 1024U)          /**< [bytes] */

    /** Size of the memory expand for `lv_malloc()` in bytes */
    #define LV_MEM_POOL_EXPAND_SIZE 0

    /** Set an address for the memory pool instead of allocating it as a normal array. Can be in external SRAM too. */
    #define LV_MEM_ADR 0xC0800000     /**< 0: unused*/
    /* Instead of an address give a memory allocator that will be called to get a memory pool for LVGL. E.g. my_malloc */
    #if LV_MEM_ADR == 0
        #undef LV_MEM_POOL_INCLUDE
        #undef LV_MEM_POOL_ALLOC
    #endif
#endif  /*LV_USE_STDLIB_MALLOC == LV_STDLIB_BUILTIN*/
```

>这里是LTDC读缓存需要的空间
```c
#define SDRAM_LCD_BUF_SIZE  1024 * 600 * 2
uint8_t SDRAM_LCD_BUF[SDRAM_LCD_BUF_SIZE] __attribute__((section(".bss.CANVAS1"),aligned(32),used));
```

>这里是direct模式下与LTDC的第二个缓冲区
```c
uint8_t buf_2_1[MY_DISP_HOR_RES * MY_DISP_VER_RES * BYTE_PER_PIXEL] __attribute__((section(".bss.CANVAS2"),aligned(32),used));
```

## fmc还需要将sdram芯片初始化序列
```c
#define SDRAM_TIMEOUT                    ((uint32_t)0xFFFF)

#define SDRAM_MODEREG_BURST_LENGTH_1             ((uint16_t)0x0000)
#define SDRAM_MODEREG_BURST_LENGTH_2             ((uint16_t)0x0001)
#define SDRAM_MODEREG_BURST_LENGTH_4             ((uint16_t)0x0002)
#define SDRAM_MODEREG_BURST_LENGTH_8             ((uint16_t)0x0004)
#define SDRAM_MODEREG_BURST_TYPE_SEQUENTIAL      ((uint16_t)0x0000)
#define SDRAM_MODEREG_BURST_TYPE_INTERLEAVED     ((uint16_t)0x0008)
#define SDRAM_MODEREG_CAS_LATENCY_2              ((uint16_t)0x0020)
#define SDRAM_MODEREG_CAS_LATENCY_3              ((uint16_t)0x0030)
#define SDRAM_MODEREG_OPERATING_MODE_STANDARD    ((uint16_t)0x0000)
#define SDRAM_MODEREG_WRITEBURST_MODE_PROGRAMMED ((uint16_t)0x0000)
#define SDRAM_MODEREG_WRITEBURST_MODE_SINGLE     ((uint16_t)0x0200)

/*
*********************************************************************************************************
*	函 数 名: SDRAM初始化序列
*	功能说明: 完成SDRAM序列初始化
*	形    参: hsdram: SDRAM句柄
*			  Command: 命令结构体指针
*	返 回 值: None
*********************************************************************************************************
*/
static void SDRAM_Initialization_Sequence(SDRAM_HandleTypeDef *hsdram, FMC_SDRAM_CommandTypeDef *Command)
{
	__IO uint32_t tmpmrd =0;
 
    /*##-1- 时钟使能命令 ##################################################*/
	Command->CommandMode = FMC_SDRAM_CMD_CLK_ENABLE;
	Command->CommandTarget = FMC_SDRAM_CMD_TARGET_BANK1;
	Command->AutoRefreshNumber = 1;
	Command->ModeRegisterDefinition = 0;

	/* 发送命令 */
	HAL_SDRAM_SendCommand(hsdram, Command, SDRAM_TIMEOUT);

    /*##-2- 插入延迟，至少100us ##################################################*/
	HAL_Delay(1);

    /*##-3- 整个SDRAM预充电命令，PALL(precharge all) #############################*/
	Command->CommandMode = FMC_SDRAM_CMD_PALL;
	Command->CommandTarget = FMC_SDRAM_CMD_TARGET_BANK1;
	Command->AutoRefreshNumber = 1;
	Command->ModeRegisterDefinition = 0;

	/* 发送命令 */
	HAL_SDRAM_SendCommand(hsdram, Command, SDRAM_TIMEOUT);

    /*##-4- 自动刷新命令 #######################################################*/
	Command->CommandMode = FMC_SDRAM_CMD_AUTOREFRESH_MODE;
	Command->CommandTarget = FMC_SDRAM_CMD_TARGET_BANK1;
	Command->AutoRefreshNumber = 8;
	Command->ModeRegisterDefinition = 0;

	/* 发送命令 */
	HAL_SDRAM_SendCommand(hsdram, Command, SDRAM_TIMEOUT);

    /*##-5- 配置SDRAM模式寄存器 ###############################################*/
	tmpmrd = (uint32_t)SDRAM_MODEREG_BURST_LENGTH_1          |
					 SDRAM_MODEREG_BURST_TYPE_SEQUENTIAL   |
					 SDRAM_MODEREG_CAS_LATENCY_2           |
					 SDRAM_MODEREG_OPERATING_MODE_STANDARD |
					 SDRAM_MODEREG_WRITEBURST_MODE_SINGLE;

	Command->CommandMode = FMC_SDRAM_CMD_LOAD_MODE;
	Command->CommandTarget = FMC_SDRAM_CMD_TARGET_BANK1;
	Command->AutoRefreshNumber = 1;
	Command->ModeRegisterDefinition = tmpmrd;

	/* 发送命令 */
	HAL_SDRAM_SendCommand(hsdram, Command, SDRAM_TIMEOUT);

    /*##-6- 设置自刷新率 ####################################################*/
    /*
        SDRAM refresh period / Number of rows）*SDRAM时钟速度 – 20
      = 64ms / 8192 *100MHz - 20
      = 1542.5 取值1543
    */
	HAL_SDRAM_ProgramRefreshRate(hsdram, 677); 
}
```
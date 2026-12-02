#include "user_global.h"
#include "cmsis_os2.h"

#include "lwip/api.h"

#define NTP_SERVER          "203.107.6.88"
#define NTP_PORT            123
#define NTP_DELTA           2208988800UL
#define UTC8_OFFSET      		(8UL * 3600UL)

osTimerId_t SNTP_TimerHandle;
const osTimerAttr_t SNTP_Timer_attributes = {
  .name = "SNTP_Timer"
};

osSemaphoreId_t SNTP_SempHandle;
const osSemaphoreAttr_t SNTP_Semp_attributes = {
  .name = "SNTP_Mutex"
};

void SNTP_Timer_Callback(void *argument);

static struct netconn *s_ntp;
static ip4_addr_t      s_srv;
static u32_t           s_last_ip = 0;   /* 缓存上次本地 IP,用于检测变化 */

static err_t ntp_conn_open(void);
static void unix_to_datetime(uint32_t unix_t, SNTP_DATE_TIME *tm);

/*===========HTTP/UDP/ICMP/SNTP==============*/
void lwip_SNTP_func()
{
	osStatus_t Status;
	u32_t cur_ip;
		/*判断是否获取IP成功*/
	if(dhcp_supplied_address(&gnetif))
	{
		/*服务器地址*/
		if (!ip4addr_aton(NTP_SERVER, &s_srv)) 
		{
			printf("[ntp] 服务器地址非法\r\n");
			Error_Handler();
		}
		SNTP_TimerHandle = osTimerNew(SNTP_Timer_Callback, osTimerPeriodic, NULL, &SNTP_Timer_attributes);
		SNTP_SempHandle = osSemaphoreNew(1, 0, &SNTP_Semp_attributes);
		while(1)
		{
			/* 本地 IP 变了(换网段/续租换址)→ 重建 pcb */
			cur_ip = netif_ip4_addr(&gnetif)->addr;
			if (cur_ip != s_last_ip) {
				s_last_ip = cur_ip;
				if(ntp_conn_open() == ERR_OK) 
				{
					SNTP_Timer_Callback(NULL);
					osTimerStart(SNTP_TimerHandle,60 * 60 *1000);
				}
			}
			Status = osSemaphoreAcquire(SNTP_SempHandle, 5000);
			if(osOK == Status) osTimerStop(SNTP_TimerHandle);
		}
	}
}

/* ---- 建连接(复用) ---- */
static err_t ntp_conn_open(void)
{
  if (s_ntp) { netconn_delete(s_ntp); s_ntp = NULL; }

  s_ntp = netconn_new(NETCONN_UDP);
  if (s_ntp == NULL) return ERR_MEM;

  netconn_set_recvtimeout(s_ntp, 3000);
  return netconn_connect(s_ntp, (ip_addr_t *)&s_srv, NTP_PORT);
}

SNTP_DATE_TIME tm;
void SNTP_Timer_Callback(void *argument)
{
	
	struct netbuf *tx = NULL, *rx = NULL;
  u8_t  req[48];
  void *data; u16_t len;
  err_t err;

	if (s_ntp == NULL) {
	if ((ntp_conn_open()) != ERR_OK) {osSemaphoreRelease(SNTP_SempHandle); return;}
  }

  memset(req, 0, sizeof(req));
  req[0] = 0x23;                       /* LI=0 VN=4 Mode=3 */

  tx = netbuf_new();
  if (!tx) {osSemaphoreRelease(SNTP_SempHandle); return;}
  data = netbuf_alloc(tx, sizeof(req));      /* 必须 alloc,不能 ref */
  if (!data) { netbuf_delete(tx); osSemaphoreRelease(SNTP_SempHandle); return; }
  memcpy(data, req, sizeof(req));

  err = netconn_send(s_ntp, tx);
  netbuf_delete(tx);
  if (err != ERR_OK) {osSemaphoreRelease(SNTP_SempHandle); return;}

  err = netconn_recv(s_ntp, &rx);
  if (err != ERR_OK) {osSemaphoreRelease(SNTP_SempHandle); return;}

  netbuf_data(rx, &data, &len);
  if (len >= 48) {
    const u8_t *b = (const u8_t *)data;
    u32_t t = ((u32_t)b[40] << 24) | ((u32_t)b[41] << 16) |
              ((u32_t)b[42] << 8)  |  (u32_t)b[43];
    if (t > NTP_DELTA) 
		{ 
			uint32_t ntp_bj = t + 8UL * 3600;
			uint32_t unix_bj= ntp_bj- NTP_DELTA; 
			
			unix_to_datetime(unix_bj,&tm);
		}
    else               
		{ osSemaphoreRelease(SNTP_SempHandle); return; }
  } 
	else {
    osSemaphoreRelease(SNTP_SempHandle); return;
  }

  netbuf_delete(rx);
}

/**
 * @brief 把Unix时间戳（UTC+8，北京时间，1970-01-01起算秒）转成年月日时分秒
 * @param unix_t  输入：Unix时间戳（已经加好东8区偏移）
 * @param tm      输出：年月日时分秒结构体
 */
static void unix_to_datetime(uint32_t unix_t, SNTP_DATE_TIME *tm)
{
    // 每个月天数，平年
    const uint32_t month_days[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    uint32_t days;
    uint32_t sec;
    uint32_t year, mon;
    uint32_t is_leap;

    // 1. 拆分：总天数 + 当天剩余秒数
    days = unix_t / 86400UL;
    sec  = unix_t % 86400UL;

    // 时分秒
    tm->hour = sec / 3600UL;
    sec = sec % 3600UL;
    tm->minute  = sec / 60UL;
    tm->second  = sec % 60UL;

    // 2. 从1970年开始逐年找年份
    year = 1970;
    while(1)
    {
        // 判断闰年
        is_leap = ((year % 4 == 0) && (year % 100 != 0)) || (year % 400 == 0);
        uint32_t y_days = is_leap ? 366UL : 365UL;
        if(days < y_days)
        {
            break;
        }
        days -= y_days;
        year++;
    }
    tm->year = year;

    // 3. 逐月找月份
    for(mon = 0; mon < 12; mon++)
    {
        uint32_t m_days = month_days[mon];
        if(mon == 1 && is_leap)
        {
            m_days = 29UL;
        }
        if(days < m_days)
        {
            break;
        }
        days -= m_days;
    }
    tm->month = mon + 1;    // 数组从0开始，月份从1开始
    tm->day = days + 1;   // 天数从1开始
}

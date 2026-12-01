#include "lwip/dhcp.h"
#include "lwip/api.h"

#include "user_global.h"

#define TCP_SRV_PORT    8080
#define TCP_SRV_STACK   4096          /* 单位:字节(CMSIS-RTOS2) */

/*===========HTTP/UDP/ICMP/SNTP==============*/
void lwip_TCP_Service_func()
{
	struct netconn *srv = NULL, *cli = NULL;
  struct netbuf  *buf = NULL;
  err_t err;
	/*判断是否获取IP成功*/
	if(dhcp_supplied_address(&gnetif))
	{
		RTC_LOG_Printf("[srv] IP=%d.%d.%d.%d\r\n",
       ip4_addr1(netif_ip4_addr(&gnetif)), ip4_addr2(netif_ip4_addr(&gnetif)),
       ip4_addr3(netif_ip4_addr(&gnetif)), ip4_addr4(netif_ip4_addr(&gnetif)));
		
		srv = netconn_new(NETCONN_TCP);
		if (srv == NULL) { printf("[srv] netconn_new 失败\r\n"); goto out; }
		if ((err = netconn_bind(srv, IP_ADDR_ANY, TCP_SRV_PORT)) != ERR_OK) 
		{
			printf("[srv] bind err=%d\r\n", err); goto out;
		}
		if ((err = netconn_listen(srv)) != ERR_OK) {
    printf("[srv] listen err=%d\r\n", err); goto out;
		}
		printf("[srv] listening %u, ip=%s\r\n",
					 TCP_SRV_PORT, ip4addr_ntoa(netif_ip4_addr(netif_default)));
		for (;;) 
		{
			if (netconn_accept(srv, &cli) != ERR_OK) {
				osDelay(20);
				continue;
			}
			printf("[srv] client in\r\n");
			netconn_set_recvtimeout(cli, 3000);

			for (;;) {
				err = netconn_recv(cli, &buf);
				if (err == ERR_TIMEOUT) continue;      /* 没数据,连接还活 */
				if (err != ERR_OK) break;              /* 才算断开 */

				do {
					void *data; u16_t len;
					netbuf_data(buf, &data, &len);
					printf("[srv] rx %u B\r\n", len);
					while (netconn_write(cli, data, len, NETCONN_COPY) == ERR_MEM) {
						osDelay(5);
					}
				} while (netbuf_next(buf) >= 0);

//				netbuf_delete(buf);
				buf = NULL;
			}
			printf("[srv] client out err=%d\r\n", err);
			netconn_close(cli);
			netconn_delete(cli);
			cli = NULL;
		}

out:
  if (buf) netbuf_delete(buf);
  if (cli) { netconn_close(cli); netconn_delete(cli); }
  if (srv) netconn_delete(srv);
	
	}
}


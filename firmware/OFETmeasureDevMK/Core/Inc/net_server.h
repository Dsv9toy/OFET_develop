/* Сеть платы OFET: TCP-сервер команд (порт 5000) и ответ на поиск платы (UDP 5001).
 * LwIP без RTOS: всё вызывается из главного цикла. */
#ifndef NET_SERVER_H
#define NET_SERVER_H

#include <stdbool.h>

#define NET_TCP_PORT       5000
#define NET_DISCOVER_PORT  5001

void net_server_init(void);     /* после MX_LWIP_Init() */
void net_server_poll(void);     /* в главном цикле: досылка очереди, печать смены адреса */
bool net_client_connected(void);

#endif

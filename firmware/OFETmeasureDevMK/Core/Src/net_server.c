/* Сеть платы OFET на LwIP (raw API, без RTOS).
 *
 * TCP, порт 5000: одна программа ПК за раз. Принятые байты собираются в строки по LF и
 * передаются в app_on_line(). Ответы платы (hw_send_line) копируются в кольцевую очередь
 * и отправляются, когда в буфере TCP есть место.
 * UDP, порт 5001: на строку DISCOVER плата отвечает OFET;<IP>;5000 отправителю.
 * Протокол: CLAUDE.md, п. 5. */
#include "net_server.h"

#include <stdio.h>
#include <string.h>

#include "app.h"
#include "lwip/ip4_addr.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/tcp.h"
#include "lwip/udp.h"
#include "ofet_config.h"
#include "ofet_hw.h"
#include "ofet_hw_stm32.h"
#include "stm32f4xx_hal.h"

extern struct netif gnetif;
extern ETH_HandleTypeDef heth;

static struct tcp_pcb *s_listen;
static struct tcp_pcb *s_client;
static struct udp_pcb *s_udp;

static char s_rx[OFET_LINE_MAX];
static size_t s_rxn;

#define TXQ_SIZE 4096u
static char s_txq[TXQ_SIZE];
static size_t s_txh, s_txn;            /* начало и длина данных в кольцевой очереди */
static uint32_t s_tx_dropped;

static ip4_addr_t s_last_ip;
static int s_last_link = -1;            /* -1 = ещё не печатали */
static uint32_t s_t_phy;
static uint32_t s_phy_addr;

/* Диагностика PHY в отладочный UART: ID (у LAN8710A 0007:C0Fx) и регистр состояния BSR.
 * BSR бит 2 = связь есть, бит 5 = автосогласование завершено. ID FFFF:FFFF или 0000:0000
 * значит, что PHY не отвечает по MDIO (нет питания, сброс PA3, нет 50 МГц, адрес). */
static void phy_report(void)
{
    uint32_t id1 = 0, id2 = 0, bsr = 0;
    HAL_ETH_ReadPHYRegister(&heth, s_phy_addr, 2, &id1);
    HAL_ETH_ReadPHYRegister(&heth, s_phy_addr, 3, &id2);
    HAL_ETH_ReadPHYRegister(&heth, s_phy_addr, 1, &bsr);
    HAL_ETH_ReadPHYRegister(&heth, s_phy_addr, 1, &bsr);   /* бит связи защёлкивается: читаем дважды */
    dbg_printf("PHY addr %lu: ID %04lX:%04lX BSR %04lX link=%d\r\n", (unsigned long)s_phy_addr,
               (unsigned long)id1, (unsigned long)id2, (unsigned long)bsr, (int)((bsr >> 2) & 1));
}

bool net_client_connected(void)
{
    return s_client != NULL;
}

/* ------------------------------------------------------------ отправка */

static void tx_flush(void)
{
    if (!s_client)
        return;
    bool wrote = false;
    while (s_txn > 0) {
        u16_t room = tcp_sndbuf(s_client);
        if (room == 0 || tcp_sndqueuelen(s_client) >= TCP_SND_QUEUELEN - 1)
            break;
        size_t chunk = TXQ_SIZE - s_txh;           /* до конца кольца */
        if (chunk > s_txn) chunk = s_txn;
        if (chunk > room) chunk = room;
        if (tcp_write(s_client, &s_txq[s_txh], (u16_t)chunk, TCP_WRITE_FLAG_COPY) != ERR_OK)
            break;
        s_txh = (s_txh + chunk) % TXQ_SIZE;
        s_txn -= chunk;
        wrote = true;
    }
    if (wrote)
        tcp_output(s_client);
}

static void tx_put(const char *s, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        s_txq[(s_txh + s_txn) % TXQ_SIZE] = s[i];
        s_txn++;
    }
}

/* Отправить строку на ПК (ofet_hw.h). Без подключения ничего не делает. */
void hw_send_line(const char *line)
{
    if (!s_client)
        return;
    size_t n = strlen(line);
    if (s_txn + n + 1 > TXQ_SIZE) {
        s_tx_dropped++;                 /* ПК не успевает забирать данные: строку теряем */
        return;
    }
    tx_put(line, n);
    tx_put("\n", 1);
    tx_flush();
}

/* ------------------------------------------------------------ TCP */

static void client_close(bool notify)
{
    if (!s_client)
        return;
    struct tcp_pcb *pcb = s_client;
    s_client = NULL;
    tcp_arg(pcb, NULL);
    tcp_recv(pcb, NULL);
    tcp_sent(pcb, NULL);
    tcp_err(pcb, NULL);
    if (tcp_close(pcb) != ERR_OK)
        tcp_abort(pcb);
    s_rxn = 0;
    s_txn = 0;
    if (notify)
        app_on_disconnect();            /* напряжения снимаются */
    dbg_printf("TCP: client closed\r\n");
}

static err_t on_sent(void *arg, struct tcp_pcb *pcb, u16_t len)
{
    (void)arg; (void)pcb; (void)len;
    tx_flush();
    return ERR_OK;
}

static void on_err(void *arg, err_t err)
{
    (void)arg;
    /* pcb уже освобождён LwIP */
    if (s_client) {
        s_client = NULL;
        s_rxn = 0;
        s_txn = 0;
        app_on_disconnect();
        dbg_printf("TCP: error %d, connection lost\r\n", (int)err);
    }
}

static err_t on_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
    (void)arg;
    if (p == NULL) {                    /* ПК закрыл соединение */
        client_close(true);
        return ERR_OK;
    }
    if (err != ERR_OK) {
        pbuf_free(p);
        return err;
    }
    for (struct pbuf *q = p; q; q = q->next) {
        const char *d = (const char *)q->payload;
        for (u16_t i = 0; i < q->len; ++i) {
            char c = d[i];
            if (c == '\n') {
                s_rx[s_rxn] = '\0';
                app_on_line(s_rx);
                s_rxn = 0;
            } else if (s_rxn < sizeof s_rx - 1) {
                s_rx[s_rxn++] = c;
            }
            /* слишком длинная строка: лишнее отбрасываем, app ответит ошибкой формата */
        }
    }
    tcp_recved(pcb, p->tot_len);
    pbuf_free(p);
    return ERR_OK;
}

static err_t on_accept(void *arg, struct tcp_pcb *pcb, err_t err)
{
    (void)arg;
    if (err != ERR_OK || pcb == NULL)
        return ERR_VAL;
    if (s_client)                       /* новое подключение вытесняет старое (ПК переподключился) */
        client_close(true);
    s_client = pcb;
    s_rxn = 0;
    s_txh = s_txn = 0;
    tcp_nagle_disable(pcb);             /* короткие строки отправлять сразу */
    tcp_arg(pcb, NULL);
    tcp_recv(pcb, on_recv);
    tcp_sent(pcb, on_sent);
    tcp_err(pcb, on_err);
    app_on_connect();
    dbg_printf("TCP: client %s connected\r\n", ipaddr_ntoa(&pcb->remote_ip));
    return ERR_OK;
}

/* ------------------------------------------------------------ UDP: поиск платы */

static void on_udp(void *arg, struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *addr, u16_t port)
{
    (void)arg;
    char req[16] = { 0 };
    pbuf_copy_partial(p, req, sizeof req - 1, 0);
    pbuf_free(p);
    if (strncmp(req, "DISCOVER", 8) != 0)
        return;
    char ans[48];
    int n = snprintf(ans, sizeof ans, "OFET;%s;%d\n", ip4addr_ntoa(netif_ip4_addr(&gnetif)), NET_TCP_PORT);
    struct pbuf *r = pbuf_alloc(PBUF_TRANSPORT, (u16_t)n, PBUF_RAM);
    if (!r)
        return;
    memcpy(r->payload, ans, (size_t)n);
    udp_sendto(pcb, r, addr, port);
    pbuf_free(r);
}

/* ------------------------------------------------------------ запуск и цикл */

void net_server_init(void)
{
    struct tcp_pcb *pcb = tcp_new();
    if (pcb && tcp_bind(pcb, IP_ADDR_ANY, NET_TCP_PORT) == ERR_OK) {
        s_listen = tcp_listen(pcb);
        tcp_accept(s_listen, on_accept);
    } else {
        dbg_printf("TCP: cannot listen on port %d\r\n", NET_TCP_PORT);
    }

    s_udp = udp_new();
    if (s_udp && udp_bind(s_udp, IP_ADDR_ANY, NET_DISCOVER_PORT) == ERR_OK)
        udp_recv(s_udp, on_udp, NULL);
    else
        dbg_printf("UDP: cannot bind port %d\r\n", NET_DISCOVER_PORT);

    ip4_addr_set_zero(&s_last_ip);

    /* Найти адрес PHY (по схеме 0) и напечатать его состояние */
    for (uint32_t a = 0; a < 32; ++a) {
        uint32_t id1 = 0xFFFF;
        if (HAL_ETH_ReadPHYRegister(&heth, a, 2, &id1) == HAL_OK && id1 != 0xFFFF && id1 != 0) {
            s_phy_addr = a;
            break;
        }
    }
    phy_report();
    s_t_phy = HAL_GetTick();
}

void net_server_poll(void)
{
    tx_flush();

    /* Печать адреса платы в отладочный UART при каждом его изменении */
    const ip4_addr_t *ip = netif_ip4_addr(&gnetif);
    if (!ip4_addr_cmp(ip, &s_last_ip)) {
        ip4_addr_copy(s_last_ip, *ip);
        dbg_printf("NET: IP %s, TCP port %d\r\n", ip4addr_ntoa(ip), NET_TCP_PORT);
    }
    /* Изменение связи по кабелю; пока связи нет, раз в 5 с печатать состояние PHY */
    int link = netif_is_link_up(&gnetif) ? 1 : 0;
    if (link != s_last_link) {
        s_last_link = link;
        dbg_printf("NET: link %s\r\n", link ? "UP" : "DOWN (cable, partner or PHY)");
        s_t_phy = HAL_GetTick();
    }
    if (!link && HAL_GetTick() - s_t_phy >= 5000) {
        s_t_phy = HAL_GetTick();
        phy_report();
    }
    if (s_tx_dropped) {
        dbg_printf("NET: %lu lines dropped (PC too slow)\r\n", (unsigned long)s_tx_dropped);
        s_tx_dropped = 0;
    }
}

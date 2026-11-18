#include "sys_config.h"
#include "basic_include.h"
#include "hal/adc.h"
#include "lib/rpc/cpurpc.h"
#include "lib/atcmd/libatcmd.h"
#include "lib/common/atcmd.h"
#include "lib/umac/ieee80211.h"
#include "lib/lmac/lmac.h"
#include "lib/bluetooth/uble/ble_demo.h"

#include "lwip/err.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include "lwip/sys.h"
#include "lwip/ip_addr.h"
#include "lwip/tcpip.h"
#include "lwip/dhcp.h"
#include "netif/ethernetif.h"
#if GMAC_EN
#include "lib/net/ethphy/eth_phy.h"
extern struct ethernet_phy_device ethernet_phy0;   /* device.c 中定义, 用于读取当前链路状态 */
void sys_network_eth_link_changed(uint8_t up);
extern volatile uint8_t g_ipc_online;    /* demo.c: 已上云(STATUS_LOGON)标记 */
extern volatile uint8_t g_ipc_starting;  /* demo.c: 已开始 TciStart 流程标记 */
extern void TcnIpChanged(void);          /* 探鸽 SDK: 通知设备 IP/网口变化, 更新长连接 */
extern void SetNetworkState(int state);  /* demo.c: 2 = lan ok, 放行 IpcStep2 */
static uint8_t g_pending_ip_notify = 0;  /* 启动期间有线就绪, 上云后补发 TcnIpChanged */
#endif

#include "lib/net/dhcpd/dhcpd.h"
#include "lib/net/utils.h"
#include "lib/net/skmonitor/skmonitor.h"
#include "syscfg.h"
#include "app/user_app.h"

__init static void sys_network_add_netif(uint8 devid, char *name, uint8 dhcpc, uint8 setip)
{
    ip_addr_t ipaddr, netmask, gw;
    struct netdev *ndev = (struct netdev *)dev_get(devid);
    if (ndev) {
        ipaddr.addr  = sys_cfgs.ipaddr;
        netmask.addr = sys_cfgs.netmask;
        gw.addr      = sys_cfgs.gw_ip;
        if (setip) {
            os_printf(KERN_INFO"netif %s setttings: "IPSTR"/"IPSTR"/"IPSTR"!\r\n", name, IP2STR_N(ipaddr.addr), IP2STR_N(netmask.addr), IP2STR_N(gw.addr));
        } else {
            os_printf(KERN_INFO"netif %s: no static ip (dhcp only)\r\n", name);
        }
        lwip_netif_add(ndev, name, (setip ? &ipaddr : NULL), (setip ? &netmask : NULL), (setip ? &gw : NULL));
        if (dhcpc) {
            sys_status.dhcpc_done = 0;
            lwip_netif_set_dhcp(ndev, 1);
            os_printf(KERN_INFO"netif %s start dhcp client!\r\n", name);
        }
    } else {
        os_printf(KERN_ERR"No Netdev: %d\r\n", devid);
    }
}

__init void sys_network_init(void)
{
    tcpip_init(NULL, NULL);
    sock_monitor_init();

    sys_network_add_netif(HG_WIFI0_DEVID, "w0", sys_cfgs.dhcpc_en, 1);
    lwip_netif_set_default2("w0");
#if GMAC_EN
    {
        struct netdev *eth_ndev = (struct netdev *)dev_get(HG_GMAC_DEVID);
        struct netif  *eth_nif  = NULL;
        uint8_t        mac[6];

        sysctrl_efuse_mac_addr_calc(mac);
        mac[5] |= 3;
        netdev_set_macaddr(eth_ndev, mac);

        /* 有线口不配静态 IP: sys_cfgs.ipaddr 是 AP 配网地址(192.168.169.1),
         * 若 e0 也配成同网段, 由于 netif_add 后加的口在 netif_list 头部,
         * ip4_route() 会把回给 AP 客户端(手机)的包误投到没插网线的 e0,
         * 导致 AP 配网时手机收不到设备回复. 有线只走 DHCP. */
        sys_network_add_netif(HG_GMAC_DEVID, "e0", 0 /* DHCP 由链路事件启动 */, 0 /* 不设静态 IP */);

        /* lwip_netif_add() 内部无条件 netif_set_link_up(), 没插网线时也要先置 down,
         * 由 PHY 状态机的 SYSEVT_GMAC_LINK_UP/DOWN 事件动态维护. */
        eth_nif = netif_find("e0");
        if (eth_nif) {
            netif_set_link_down(eth_nif);
        }

        /* 默认网口保持 w0: 探鸽 SDK 用默认网口建云端连接, 没插网线时不能把
         * e0 当默认网口. 有线链路就绪(link up + 拿到 DHCP 地址)后由事件切到 e0. */

        /* 启动时网线已插的情况: PHY 的 link up 事件可能早于 sys_event 注册,
         * 这里主动同步一次当前链路状态, 避免有线口一直不可用. */
        if (ethernet_phy0.link) {
            sys_network_eth_link_changed(1);
        }
    }
#endif

    sys_status.dhcpc_result.ipaddr  = sys_cfgs.ipaddr;
    sys_status.dhcpc_result.netmask = sys_cfgs.netmask;
    sys_status.dhcpc_result.router  = sys_cfgs.gw_ip;
}

#if GMAC_EN
static void _eth_link_up_cb(void *ctx)
{
    struct netif *nif = (struct netif *)ctx;
    if (nif) {
        netif_set_link_up(nif);
    }
}

static void _eth_link_down_cb(void *ctx)
{
    struct netif *nif = (struct netif *)ctx;
    if (nif) {
        netif_set_link_down(nif);
    }
}

static void _eth_dhcpc_start_cb(void *ctx)
{
    struct netif *nif = (struct netif *)ctx;
    if (nif) {
        dhcp_start(nif);
    }
}

static void _eth_dhcpc_stop_cb(void *ctx)
{
    struct netif *nif = (struct netif *)ctx;
    if (nif) {
        dhcp_stop(nif);
    }
}

/* 有线口是否可用: 链路 up 且已拿到 DHCP 地址.
 * AP 配网模式下不作为联网网口(配网全程只走 Wi-Fi). */
uint8_t sys_eth_netif_ready(void)
{
    struct netif *nif = netif_find("e0");
    if (!nif) {
        return 0;
    }
    if (sys_cfgs.wifi_mode == WIFI_MODE_AP) {
        return 0;
    }
    if (!netif_is_up(nif) || !netif_is_link_up(nif)) {
        return 0;
    }
    if (nif->ip_addr.addr == 0) {
        return 0;
    }
    return 1;
}

/* 有线 PHY 链路变化, 由 events.c 在 sys_event 任务里调用.
 * lwip 操作统一投递到 tcpip 线程, 避免阻塞调用卡住事件任务. */
void sys_network_eth_link_changed(uint8_t up)
{
    struct netif *nif = netif_find("e0");
    if (!nif) {
        return;
    }

    if (up) {
        os_printf(KERN_NOTICE"net: eth link up\r\n");
        tcpip_try_callback(_eth_link_up_cb, nif);
        /* 无论当前是 STA 还是会话配网(AP)模式, 网线插入后都要启动 e0 的 DHCP:
         * - STA 模式: 拿到地址后由 DHCP done 事件切换默认网口(有线优先);
         * - AP 配网模式: 也需要给 e0 一个局域网地址, 这样手机连着家里的路由器时
         *   能通过局域网(SEARCH/HTTP)发现并配置设备, 即"有线/局域网配网".
         *   此时默认网口仍保持 w0, 不抢 AP 的本地流量. */
        tcpip_try_callback(_eth_dhcpc_start_cb, nif);
    } else {
        os_printf(KERN_NOTICE"net: eth link down\r\n");
        tcpip_try_callback(_eth_dhcpc_stop_cb, nif);
        tcpip_try_callback(_eth_link_down_cb, nif);
        /* 有线掉线: 默认网口切回 Wi-Fi, 并通知 SDK 更新长连接 */
        lwip_netif_set_default2("w0");
        if (g_ipc_online) {
            TcnIpChanged();
            os_printf(KERN_NOTICE"net: switch back to wifi, notify sdk\r\n");
        }
    }
}

/* 有线 PHY 当前是否在位(载波 up). 启动时用于判断要不要等有线就绪再上云. */
uint8_t sys_network_eth_link_up(void)
{
    return ethernet_phy0.link ? 1 : 0;
}

/* e0 是否已拿到 DHCP 地址 (不受 AP 配网模式限制, 供启动流程判断用) */
uint8_t sys_eth_netif_ready_now(void)
{
    struct netif *nif = netif_find("e0");
    return (nif && netif_is_up(nif) && netif_is_link_up(nif) && nif->ip_addr.addr) ? 1 : 0;
}

/* 把默认网口切到有线, 并按需通知探鸽 SDK 更新长连接:
 * - 已经上云(g_ipc_online): 立即 TcnIpChanged(), SDK 立刻用有线重连长连接;
 * - 正在启动(TciStart 之后、STATUS_LOGON 之前): 先挂起, 上云后补发通知,
 *   避免 SDK 启动阶段拿到的是 WiFi 地址、之后一直挂着 WiFi 链路;
 * - 启动前就绪: 不用通知, 云端启动时会自己选有线. */
void sys_network_switch_to_eth(void)
{
    struct netif *nif = netif_find("e0");
    if (!nif || !netif_is_up(nif) || !netif_is_link_up(nif) || nif->ip_addr.addr == 0) {
        return;
    }
    lwip_netif_set_default2("e0");
    SetNetworkState(2);

    if (g_ipc_online) {
        TcnIpChanged();
        os_printf(KERN_NOTICE"net: switch to eth, notify sdk\r\n");
    } else if (g_ipc_starting) {
        g_pending_ip_notify = 1;
        os_printf(KERN_NOTICE"net: eth ready during startup, notify sdk after logon\r\n");
    }
}

/* demo.c on_status(STATUS_LOGON) 调用: 上云成功, 补发启动期间积压的 IP 变化通知 */
void sys_network_cloud_online(void)
{
    if (!g_pending_ip_notify) {
        return;
    }
    g_pending_ip_notify = 0;
    TcnIpChanged();
    os_printf(KERN_NOTICE"net: cloud online, notify sdk ip change\r\n");
}

/* 兜底检查(main.c 每秒调用): 有线已就绪且已上云, 但默认网口还不是 e0,
 * 说明某次 e0 DHCP 事件丢了或者切换失败, 这里补上切换 + 通知 SDK. */
void sys_network_default_check(void)
{
    struct netif *nif = netif_find("e0");
    if (!nif || !g_ipc_online) {
        return;
    }
    if (netif_default != nif && sys_eth_netif_ready_now()) {
        sys_network_switch_to_eth();
    }
}
#endif

//启动DHCP服务器
void sys_dhcpd_start()
{
    struct dhcpd_param param;

    if (sys_cfgs.dhcpd_en && sys_cfgs.wifi_mode == WIFI_MODE_AP) {
        os_memset(&param, 0, sizeof(param));
        param.start_ip   = sys_cfgs.dhcpd_startip;
        param.end_ip     = sys_cfgs.dhcpd_endip;
        param.netmask    = sys_cfgs.netmask;
        param.lease_time = sys_cfgs.dhcpd_lease_time;
        param.dns1       = sys_cfgs.dhcpd_dns1;
        param.dns2       = sys_cfgs.dhcpd_dns2;
        param.router     = sys_cfgs.dhcpd_router;
        if (dhcpd_start("w0", &param)) {
            os_printf("dhcpd start error\r\n");
        }else{
            os_printf("dhcpd start successful\r\n");
        }
    }
}

/* tcpip_thread 上下文执行: 真正启动 dhcp. 非阻塞回调, 不在调用方等待 */
static void _dhcpc_restart_cb(void *ctx)
{
    struct netif *nif = (struct netif *)ctx;
    if (nif) {
        dhcp_start(nif);
    }
}

void sys_dhcpc_check(void)
{
    static uint8 __loop;
    if (sys_cfgs.dhcpc_en && !sys_status.dhcpc_done) {
        if (__loop++ > 6) {
//            lwip_netif_set_dhcp2("w0", 1);
            /* 原 lwip_netif_set_dhcp2 -> netifapi_dhcp_start 是阻塞调用 (投消息给
             * tcpip_thread 并等返回). 本函数跑在 main_wk 的 sys_main_loop 里,
             * 而 sys_main_loop 还负责喂狗 —— 配网完成后探鸽建大量 socket, tcpip_thread
             * 繁忙时阻塞调用会卡住 main_wk, sys_main_loop 不返回 -> 停止喂狗 -> 看门狗
             * 复位 (BLE 配网时稳定复现). 改用 tcpip_try_callback 异步投递 dhcp_start,
             * 立即返回不阻塞, mbox 满也直接返回, 永不卡住 main_wk。 */
            struct netif *nif = netif_find("w0");
            if (nif) {
                tcpip_try_callback(_dhcpc_restart_cb, nif);
            }

            __loop = 0;
        }
    }
}

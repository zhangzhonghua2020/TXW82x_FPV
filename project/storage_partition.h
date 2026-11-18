#ifndef __STORAGE_PARTITION_H__
#define __STORAGE_PARTITION_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "project_config.h"
#include "typesdef.h"

#ifdef USE_RAW_PARAM_STORAGE
/* ================================================================
 * raw_storage 分区布局。配置集/语言包统一走 flash_raw_storage 的两个实例
 * (g_cfg_store / g_voice_store), 不再用 dedicated 分区, 也不用 HOME: FAT。
 * 布局按 flash 大小分叉:
 *   - BOARD_TYPE_XT215 : 826 内置 2M, 单 firmware + 64K AppLoader
 *   - FLASH_SIZE_4M    : 4M 外置, 双 bank A/B 固件(沿用 libota), 无独立 loader
 * ================================================================ */
#ifdef BOARD_TYPE_XT215

/*
 * Flash 存储分区布局 (模型 B) — 2MB (0x200000), 4K 扇区
 *
 * 0x000000 - 0x00FFFF : loader     (64KB,  AppLoader)
 * 0x010000 - 0x1C4FFF : firmware   (1748KB, 应用代码)
 * 0x1C5000 - 0x1D1FFF : alarm_rw   (52KB,  alarm_custom.wav 自定义报警音, 独立)
 * 0x1D2000 - 0x1F1FFF : voice      (128KB, 语言包, raw_storage 实例 g_voice_store)
 * 0x1F2000 - 0x1F9FFF : config     (32KB,  配置集, raw_storage 实例 g_cfg_store)
 *                        ├ 0x1F2000-0x1F3FFF 索引 A/B (双 bank)
 *                        ├ 0x1F4000-0x1F7FFF 主数据区 16KB (devParam/ptzPos 等, 写前镜像)
 *                        └ 0x1F8000-0x1F9FFF 镜像备份区 8KB (擦写前扇区备份, 掉电恢复)
 * 0x1FA000 - 0x1FFFFF : syscfg/bt/recorder (24KB, device.c 按 flash 末尾算, 固定)
 *
 * 配置集/语言包不再用 dedicated 分区，统一走 flash_raw_storage 的两个实例。
 */

#define PART_FLASH_SIZE                 0x200000

/* loader: 64KB */
#define PART_LOADER_ADDR                0x000000
#define PART_LOADER_SIZE                0x10000

/* firmware: 1748KB (0x1B5000), 出厂 firmware.bin 须 <= 此值 */
#define PART_FIRMWARE_ADDR              0x010000
#define PART_FIRMWARE_SIZE              0x1B5000

/* alarm_rw: 52KB, alarm_custom.wav (≤50KB) 运行态可写, 独立分区 */
#define PART_ALARM_RW_ADDR              0x1C5000
#define PART_ALARM_RW_SIZE              0xD000

/* voice: 128KB, raw_storage 实例 g_voice_store */
#define PART_VOICE_ADDR                 0x1D2000
#define PART_VOICE_SIZE                 0x20000

/* config: 32KB, raw_storage 实例 g_cfg_store */
#define PART_CONFIG_ADDR                0x1F2000
#define PART_CONFIG_SIZE                0x8000

/* syscfg/bt/recorder: 24KB, 由 device.c syscfg_info_get 按 flash 末尾计算, 这里仅占位 */
#define PART_SYSCFG_BT_ADDR             0x1FA000
#define PART_SYSCFG_BT_SIZE             0x6000

#elif defined(FLASH_SIZE_4M)

/*
 * Flash 存储分区布局 — 4MB (0x400000), 4K 扇区。
 * 固件沿用现有 libota 双 bank A/B(bank 地址来自固件头 fw_addr[0]/[1], 运行期由
 * ota_fwinfo_get 读取; 此处 PART_FIRMWARE_* 仅用于 OTA 大小守卫与文档)。
 * bank0 自 0x0 直接 XIP, 无独立 64K loader。
 *
 * 0x000000 - 0x1BFFFF : firmware bank0 主  (1792KB, 0x1C0000)  出厂 firmware.bin 须 <= 此值
 * 0x1C0000 - 0x37FFFF : firmware bank1 备  (1792KB, 0x1C0000)  OTA 在线/SD 写入区
 * 0x380000 - 0x3BFFFF : 预留扩展区         (256KB, 0x40000)  参数/音频包/后续功能
 * 0x3C0000 - 0x3CCFFF : alarm_rw          (52KB,  0xD000)  alarm_custom.wav, 独立可写
 * 0x3CD000 - 0x3ECFFF : voice             (128KB, 0x20000) 语言包, g_voice_store
 * 0x3ED000 - 0x3F4FFF : config            (32KB,  0x8000)  配置集, g_cfg_store
 * 0x3F5000 - 0x3F9FFF : 预留              (20KB)
 * 0x3FA000 - 0x3FFFFF : syscfg/bt/recorder(24KB,  0x6000)  device.c 按 flash 末尾算, 固定
 *
 * 空间账: 2*1792 + 256(预留) + 52 + 128 + 32 + 24(+20预留) = 4096KB 占满。
 */

#define PART_FLASH_SIZE                 0x400000

/* firmware: 双 bank, 各 1792KB(0x1C0000), 256KB 对齐。PART_FIRMWARE_SIZE = 单 bank, 用作 OTA 大小封顶 */
#define PART_FIRMWARE_ADDR              0x000000     /* bank0 主 */
#define PART_FIRMWARE_SIZE              0x1C0000     /* 单 bank 1792KB; OTA 固件 <= 此值 */
#define PART_FIRMWARE_BANK1_ADDR        0x1C0000     /* bank1 备, 256KB 对齐(libota 写入, 仅文档/断言) */

/* alarm_rw: 52KB */
#define PART_ALARM_RW_ADDR              0x3C0000
#define PART_ALARM_RW_SIZE              0xD000

/* voice: 128KB, raw_storage 实例 g_voice_store */
#define PART_VOICE_ADDR                 0x3CD000
#define PART_VOICE_SIZE                 0x20000

/* config: 32KB, raw_storage 实例 g_cfg_store */
#define PART_CONFIG_ADDR                0x3ED000
#define PART_CONFIG_SIZE                0x8000

/* syscfg/bt/recorder: 24KB, device.c 按 flash 末尾计算, 这里仅占位 */
#define PART_SYSCFG_BT_ADDR             0x3FA000
#define PART_SYSCFG_BT_SIZE             0x6000
#endif
/* 编译期断言: 相邻不重叠, 占满 flash */
#define PART_BUILD_ASSERT(cond) extern int PART_BUILD_ASSERT_[(cond) ? 1 : -1]

#ifdef BOARD_TYPE_XT215
PART_BUILD_ASSERT(PART_LOADER_ADDR + PART_LOADER_SIZE <= PART_FIRMWARE_ADDR);
PART_BUILD_ASSERT(PART_FIRMWARE_ADDR + PART_FIRMWARE_SIZE <= PART_ALARM_RW_ADDR);
#elif defined(FLASH_SIZE_4M)
/* 双 bank: bank0 + bank1(=2*单bank) 之后才是 alarm_rw */
PART_BUILD_ASSERT(PART_FIRMWARE_BANK1_ADDR == PART_FIRMWARE_ADDR + PART_FIRMWARE_SIZE);
PART_BUILD_ASSERT(PART_FIRMWARE_BANK1_ADDR + PART_FIRMWARE_SIZE <= PART_ALARM_RW_ADDR);
#endif
PART_BUILD_ASSERT(PART_ALARM_RW_ADDR + PART_ALARM_RW_SIZE <= PART_VOICE_ADDR);
PART_BUILD_ASSERT(PART_VOICE_ADDR + PART_VOICE_SIZE <= PART_CONFIG_ADDR);
PART_BUILD_ASSERT(PART_CONFIG_ADDR + PART_CONFIG_SIZE <= PART_SYSCFG_BT_ADDR);
PART_BUILD_ASSERT(PART_SYSCFG_BT_ADDR + PART_SYSCFG_BT_SIZE <= PART_FLASH_SIZE);

#ifdef BOARD_TYPE_XT215
/* loader 分区 (仅 XT215) */
int loader_read(uint32_t offset, uint8_t *buf, uint32_t len);
int loader_write(uint32_t offset, const uint8_t *buf, uint32_t len);
int loader_erase(void);
#endif

/* firmware 分区裸操作原语 (备用; 实际刷写由 uboot/libota 负责) */
int firmware_read(uint32_t offset, uint8_t *buf, uint32_t len);
int firmware_write(uint32_t offset, const uint8_t *buf, uint32_t len);
int firmware_erase(void);

/* alarm_rw 分区 (alarm_custom.wav 自定义报警音, 运行态可写) */
int alarm_rw_read(uint32_t offset, uint8_t *buf, uint32_t len);
int alarm_rw_write(uint32_t offset, const uint8_t *buf, uint32_t len);
int alarm_rw_erase(void);

#endif /* USE_RAW_PARAM_STORAGE */

#ifdef __cplusplus
}
#endif

#endif /* __STORAGE_PARTITION_H__ */

# 合并 bootloader / partitions / boot_app0 / app 为单个 0x0 起始的整包固件，
# 供 M5Burner 或 esptool 一键烧录：
#   esptool.py --chip esp32   write_flash 0x0 RoverC_Master_merged.bin
#   esptool.py --chip esp32s3 write_flash 0x0 RoverC_Remote_CardputerADV_merged.bin
#   esptool.py --chip esp32s3 write_flash 0x0 RoverC_Remote_StickS3_merged.bin
#
# boot_app0 是 OTA 数据分区 (0xe000)。分区表 default_8MB.csv 里有它,
# 不补的话 M5Burner 烧完 OTA 分区是空的 (0xFF)。
import os
import subprocess

Import("env")

# 各目标的芯片 / bootloader 偏移 / 输出名
#   esp32   的 bootloader 在 0x1000 (ROM 从 0x1000 读)
#   esp32s3 的 bootloader 在 0x0    (ROM 从 0x0 读)
CHIP = "esp32"
BOOT_OFFSET = "0x1000"
OUT_NAME = "RoverC_Master_merged.bin"
FLASH_MODE = "dio"
FLASH_FREQ = "80m"
FLASH_SIZE = "8MB"


def merge_bin(source, target, env):
    build_dir = env.subst("$BUILD_DIR")
    prog = env.subst("$PROGNAME")
    project = env.subst("$PROJECT_DIR")
    py = env.subst("$PYTHONEXE")

    boot = os.path.join(build_dir, "bootloader.bin")
    part = os.path.join(build_dir, "partitions.bin")
    app = os.path.join(build_dir, prog + ".bin")
    out = os.path.join(project, OUT_NAME)

    if not all(os.path.exists(p) for p in (boot, part, app)):
        print("[merge] 缺少 bin，跳过")
        return

    # 找 esptool 和官方 boot_app0.bin
    home = os.path.expanduser("~")
    esptool = None
    for cand in (
        os.path.join(home, ".platformio", "packages", "tool-esptoolpy", "esptool.py"),
    ):
        if os.path.exists(cand):
            esptool = cand
            break
    if not esptool:
        print("[merge] 未找到 esptool.py，跳过")
        return

    boot_app0 = None
    for cand in (
        os.path.join(home, ".platformio", "packages", "framework-arduinoespressif32",
                     "tools", "partitions", "boot_app0.bin"),
    ):
        if os.path.exists(cand):
            boot_app0 = cand
            break
    if not boot_app0:
        print("[merge] 未找到 boot_app0.bin，跳过（OTA 分区会缺失）")
        return

    cmd = [
        py, esptool, "--chip", CHIP, "merge_bin",
        "-o", out,
        "--flash_mode", FLASH_MODE, "--flash_freq", FLASH_FREQ,
        "--flash_size", FLASH_SIZE,
        BOOT_OFFSET, boot,
        "0x8000", part,
        "0xe000", boot_app0,
        "0x10000", app,
    ]
    print("[merge] " + " ".join(cmd))
    subprocess.check_call(cmd)
    print("[merge] 输出: %s (%d bytes)" % (out, os.path.getsize(out)))


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", merge_bin)

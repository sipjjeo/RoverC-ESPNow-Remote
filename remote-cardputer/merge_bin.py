# 合并 bootloader/partitions/app 为单个 0x0 起始的固件，供 M5Burner 或
# esptool 一键烧录：  esptool.py --chip esp32s3 write_flash 0x0 RoverC_Remote_merged.bin
import os
import subprocess

Import("env")


def merge_bin(source, target, env):
    build_dir = env.subst("$BUILD_DIR")
    prog = env.subst("$PROGNAME")
    project = env.subst("$PROJECT_DIR")
    py = env.subst("$PYTHONEXE")

    boot = os.path.join(build_dir, "bootloader.bin")
    part = os.path.join(build_dir, "partitions.bin")
    app = os.path.join(build_dir, prog + ".bin")
    out = os.path.join(project, "RoverC_Remote_merged.bin")

    if not all(os.path.exists(p) for p in (boot, part, app)):
        print("[merge] 缺少 bin，跳过")
        return

    # 找 esptool
    esptool = None
    home = os.path.expanduser("~")
    for cand in (
        os.path.join(home, ".platformio", "packages", "tool-esptoolpy", "esptool.py"),
    ):
        if os.path.exists(cand):
            esptool = cand
            break
    if not esptool:
        print("[merge] 未找到 esptool.py，跳过")
        return

    cmd = [
        py, esptool, "--chip", "esp32s3", "merge_bin",
        "-o", out,
        "--flash_mode", "qio", "--flash_freq", "80m", "--flash_size", "8MB",
        "0x0", boot,
        "0x8000", part,
        "0x10000", app,
    ]
    print("[merge] " + " ".join(cmd))
    subprocess.check_call(cmd)
    print("[merge] 输出: %s (%d bytes)" % (out, os.path.getsize(out)))


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", merge_bin)

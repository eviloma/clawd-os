# LVGL's software renderer is the device's hot path (a full frame was ~150 ms
# at -Os). Its draw and blend code is built with -O2; everything else stays -Os
# so the image keeps fitting the 1.875 MB OTA slot (D-48).
Import("env")


def o2(env, node):
    path = node.get_path().replace("\\", "/")
    if "/lvgl/draw/" in path or "/lvgl/misc/lv_area" in path or "/lvgl/core/lv_refr" in path:
        return env.Object(node, CCFLAGS=[f for f in env["CCFLAGS"] if f != "-Os"] + ["-O2"])
    return node


env.AddBuildMiddleware(o2)

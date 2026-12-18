"""
青崖谷 · 武侠山水开放区域 —— 地形与布局生成器
=================================================

一次性生成 UE5 Landscape 可直接导入的全部"图纸"：
  - Heightmap_2017.png / .r16  : 16 位高度图（2017 x 2017，1 像素 = 1 米，约 2.0 km x 2.0 km）
  - Weight_*.png               : 5 张地表材质权重图（草地 / 林地 / 岩石 / 河滩卵石 / 土路），逐像素和 = 255
  - Density_*.png              : 6 张 PCG 植被/散布密度图（1009 x 1009），已扣除道路、水域和村落
  - zones.json                 : 区域、河流样条、湖泊、道路样条、桥梁、玩法刷新点（UE 世界坐标，单位 cm）
  - Preview.png                : 俯视预览图（山体阴影 + 区域标注）

坐标约定（与 zones.json 的 landscape 参数一致）：
  Landscape Location = (-100800, -100800, 0) cm，Scale = (100, 100, 100)
  图像列 i -> 世界 X = -100800 + i*100 cm；图像行 j -> 世界 Y = -100800 + j*100 cm
  高度：Z_cm = LocationZ + (value - 32768) * ZScale / 128   （ZScale = 100 时 1 米 = 128 个单位）

用法：python generate_qingya_valley.py        （约 30~90 秒，输出到同目录 Output/）
"""

import json
import math
import os
import time

import numpy as np
from PIL import Image, ImageDraw, ImageFont

# ---------------------------------------------------------------- 全局参数
SIZE = 2017                      # UE 推荐尺寸：63 quads/section, 2x2 sections, 16x16 components
HALF = (SIZE - 1) / 2.0          # 1008 m
SEED = 20261218
Z_SCALE = 100.0
LANDSCAPE_LOCATION_CM = (-100800.0, -100800.0, 0.0)
H_MIN, H_MAX = -30.0, 250.0      # ZScale=100 时可表示约 ±256 m

OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "Output")
rng = np.random.default_rng(SEED)

_coords = np.arange(SIZE, dtype=np.float32) - np.float32(HALF)
X, Y = np.meshgrid(_coords, _coords)  # X[j, i] = i - HALF（米）, Y[j, i] = j - HALF（米）


# ---------------------------------------------------------------- 基础工具
def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def _fade(t):
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0)


def perlin(x, y, period=512):
    """向量化 Perlin 梯度噪声，输出约 [-0.7, 0.7]。"""
    angles = rng.uniform(0.0, 2.0 * np.pi, (period, period)).astype(np.float32)
    gx, gy = np.cos(angles), np.sin(angles)
    xi = np.floor(x).astype(np.int64)
    yi = np.floor(y).astype(np.int64)
    xf = (x - xi).astype(np.float32)
    yf = (y - yi).astype(np.float32)
    x0, y0 = xi % period, yi % period
    x1, y1 = (x0 + 1) % period, (y0 + 1) % period

    def dot(ix, iy, dx, dy):
        return gx[iy, ix] * dx + gy[iy, ix] * dy

    n00 = dot(x0, y0, xf, yf)
    n10 = dot(x1, y0, xf - 1.0, yf)
    n01 = dot(x0, y1, xf, yf - 1.0)
    n11 = dot(x1, y1, xf - 1.0, yf - 1.0)
    u, v = _fade(xf), _fade(yf)
    nx0 = n00 + u * (n10 - n00)
    nx1 = n01 + u * (n11 - n01)
    return (nx0 + v * (nx1 - nx0)).astype(np.float32)


def fbm(scale_m, octaves, lacunarity=2.0, gain=0.5, ridged=False):
    total = np.zeros_like(X)
    amp, freq, norm = 1.0, 1.0 / scale_m, 0.0
    offsets = rng.uniform(0.0, 4000.0, size=(octaves, 2))
    for o in range(octaves):
        n = perlin(X * freq + offsets[o, 0], Y * freq + offsets[o, 1])
        if ridged:
            n = np.clip(1.0 - np.abs(n) * 1.6, 0.0, 1.0) ** 2
        total += n * amp
        norm += amp
        amp *= gain
        freq *= lacunarity
    return (total / norm).astype(np.float32)


def box_blur(a, r):
    """可分离盒式模糊（积分图实现），r 为像素半径。"""
    if r <= 0:
        return a
    p = np.pad(a, r, mode="edge").astype(np.float64)
    c = np.vstack([np.zeros((1, p.shape[1])), np.cumsum(p, axis=0)])
    a1 = (c[2 * r + 1:] - c[:-2 * r - 1]) / (2 * r + 1)
    c = np.hstack([np.zeros((a1.shape[0], 1)), np.cumsum(a1, axis=1)])
    a2 = (c[:, 2 * r + 1:] - c[:, :-2 * r - 1]) / (2 * r + 1)
    return a2.astype(np.float32)


def thermal_erosion(h, iterations=35, talus=0.9, rate=0.5):
    """热侵蚀：坡度超过休止角（talus，米/米）的部分向低处滑落，让山体更自然。"""
    for _ in range(iterations):
        p = np.pad(h, 1, mode="edge")
        center = p[1:-1, 1:-1]
        moved = np.zeros_like(h)
        for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            nb = p[1 + dy:p.shape[0] - 1 + dy, 1 + dx:p.shape[1] - 1 + dx]
            diff = center - nb
            m = np.where(diff > talus, (diff - talus) * rate * 0.25, 0.0).astype(np.float32)
            moved -= m
            recv = np.roll(m, shift=(dy, dx), axis=(0, 1))
            if dy == -1:
                recv[-1, :] = 0
            if dy == 1:
                recv[0, :] = 0
            if dx == -1:
                recv[:, -1] = 0
            if dx == 1:
                recv[:, 0] = 0
            moved += recv
        h = h + moved
    return h


def chaikin(points, iterations=3):
    pts = np.asarray(points, np.float64)
    for _ in range(iterations):
        q = 0.75 * pts[:-1] + 0.25 * pts[1:]
        r = 0.25 * pts[:-1] + 0.75 * pts[1:]
        mid = np.empty((len(q) * 2, 2))
        mid[0::2], mid[1::2] = q, r
        pts = np.vstack([pts[:1], mid, pts[-1:]])
    return pts


def resample(pts, spacing):
    pts = np.asarray(pts, np.float64)
    seg = np.linalg.norm(np.diff(pts, axis=0), axis=1)
    cum = np.concatenate([[0.0], np.cumsum(seg)])
    n = max(2, int(cum[-1] // spacing) + 1)
    s = np.linspace(0.0, cum[-1], n)
    return np.stack([np.interp(s, cum, pts[:, 0]), np.interp(s, cum, pts[:, 1])], axis=1)


def meander(pts, amp, wavelength):
    d = np.gradient(pts, axis=0)
    d /= np.linalg.norm(d, axis=1, keepdims=True)
    nrm = np.stack([-d[:, 1], d[:, 0]], axis=1)
    s = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
    ph = rng.uniform(0.0, 2.0 * np.pi)
    off = amp * np.sin(2 * np.pi * s / wavelength + ph) + 0.4 * amp * np.sin(2 * np.pi * s / (wavelength * 0.37) + 1.7 * ph)
    taper = np.clip(np.minimum(s, s[-1] - s) / 150.0, 0.0, 1.0)
    return pts + nrm * (off * taper)[:, None]


def polyline_field(pts):
    """返回每个像素到折线的距离（米）以及最近点的归一化弧长参数 t∈[0,1]。"""
    pts = np.asarray(pts, np.float32)
    seg_len = np.linalg.norm(pts[1:] - pts[:-1], axis=1)
    cum = np.concatenate([[0.0], np.cumsum(seg_len)]).astype(np.float32)
    total = float(cum[-1])
    best_d = np.full(X.shape, np.inf, np.float32)
    best_t = np.zeros(X.shape, np.float32)
    for k in range(len(pts) - 1):
        ax, ay = pts[k]
        bx, by = pts[k + 1]
        dx, dy = bx - ax, by - ay
        l2 = dx * dx + dy * dy
        if l2 < 1e-6:
            continue
        t = np.clip(((X - ax) * dx + (Y - ay) * dy) / l2, 0.0, 1.0)
        d = np.hypot(X - (ax + t * dx), Y - (ay + t * dy))
        m = d < best_d
        best_d = np.where(m, d, best_d)
        best_t = np.where(m, (cum[k] + t * seg_len[k]) / total, best_t)
    return best_d, best_t


def point_to_polyline(p, pts):
    """单点到折线：返回（距离, 最近点, 归一化弧长 t）。"""
    pts = np.asarray(pts, np.float64)
    seg = pts[1:] - pts[:-1]
    seg_len = np.linalg.norm(seg, axis=1)
    cum = np.concatenate([[0.0], np.cumsum(seg_len)])
    best = (1e18, None, 0.0)
    for k in range(len(seg)):
        l2 = float(seg[k] @ seg[k])
        if l2 < 1e-9:
            continue
        t = float(np.clip((np.asarray(p) - pts[k]) @ seg[k] / l2, 0.0, 1.0))
        q = pts[k] + t * seg[k]
        d = float(np.linalg.norm(np.asarray(p) - q))
        if d < best[0]:
            best = (d, q, (cum[k] + t * seg_len[k]) / cum[-1])
    return best


def radial(cx, cy):
    return np.hypot(X - cx, Y - cy)


def flatten(h, cx, cy, target, r_in, r_out):
    w = smoothstep(r_out, r_in, radial(cx, cy))
    return h * (1.0 - w) + target * w


def sample(h, x_m, y_m):
    i = int(round(np.clip(x_m + HALF, 0, SIZE - 1)))
    j = int(round(np.clip(y_m + HALF, 0, SIZE - 1)))
    return float(h[j, i])


def to_cm(x_m, y_m, z_m):
    return [round(x_m * 100.0, 1), round(y_m * 100.0, 1), round(z_m * 100.0 + LANDSCAPE_LOCATION_CM[2], 1)]


# ---------------------------------------------------------------- 布局设计（单位：米，原点为地图中心）
ZONES = {
    "Camp":    dict(name="青崖山寨", center=(-450.0, -350.0), r_in=105.0, r_out=185.0,
                    desc="高台山寨营地：出生点、工作台、山寨长老、训练木桩"),
    "Village": dict(name="渡口村", center=(290.0, -60.0), r_in=110.0, r_out=190.0,
                    desc="河谷渡口村落：临河台地、渡口码头、民居与集市"),
    "Temple":  dict(name="云台古寺", center=(-600.0, 600.0), r_in=55.0, r_out=115.0,
                    desc="西北山巅古寺与观景台：俯瞰全谷，野生玉皮蛊出没"),
    "Tea":     dict(name="茶山梯田", center=(500.0, 380.0), r_in=0.0, r_out=240.0,
                    desc="东北茶山层层梯田：药草采集区"),
    "Bamboo":  dict(name="竹海", center=(-250.0, 120.0), r_in=0.0, r_out=260.0,
                    desc="河畔竹海与竹林山道：野生月光蛊栖息地"),
    "Gorge":   dict(name="断崖峡谷", center=(600.0, -600.0), r_in=135.0, r_out=165.0,
                    desc="东南环形断崖峡谷：山林妖兽 Boss 战场，北侧单一入口"),
    "Lake":    dict(name="镜湖", center=(-120.0, 560.0), r_in=85.0, r_out=130.0,
                    desc="山间镜湖：湖畔栈道与芦苇，可放置湖心亭"),
}

RIVER_CTRL = [(-1010, 260), (-760, 300), (-520, 330), (-330, 300), (-170, 180),
              (40, -10), (180, -220), (420, -330), (760, -300), (1010, -190)]
RIVER_HALF_WIDTH = 13.0          # 水面半宽（米），channel 再外扩 3 米
RIVER_DEPTH = 3.0

ROADS = {
    "R1": dict(name="山寨官道（营地→古桥→渡口村）",
               pts=[(-450, -350), (-300, -310), (-130, -230), (40, -160), (130, -120), (210, -90), (290, -60)]),
    "R2": dict(name="峡谷险道（渡口村→石桥→断崖峡谷）",
               pts=[(290, -60), (400, -170), (500, -260), (545, -330), (575, -430), (590, -470)]),
    "R3": dict(name="茶马小径（渡口村→茶山梯田）",
               pts=[(290, -60), (330, 80), (420, 220), (480, 330)]),
    "R4": dict(name="竹林山道（营地→竹海→镜湖→云台古寺）",
               pts=[(-450, -350), (-430, -150), (-330, 50), (-250, 150), (-200, 330), (-230, 470),
                    (-260, 560), (-420, 610), (-600, 600)]),
}
ROAD_HALF_WIDTH = 3.5

GORGE_ENTRANCE = (585.0, -450.0)


# ---------------------------------------------------------------- 地形生成
def build():
    t_start = time.time()
    log = lambda msg: print(f"[{time.time() - t_start:6.1f}s] {msg}", flush=True)

    # 1) 河流样条（先算，后续村落高度依赖河面高度）
    river_pts = resample(chaikin(RIVER_CTRL, 3), 20.0)
    river_pts = meander(river_pts, amp=22.0, wavelength=260.0)
    river_surface = lambda t: 24.0 - 20.0 * t          # 上游 24 m -> 下游 4 m
    d_river, t_river = polyline_field(river_pts)
    ws = river_surface(t_river)
    log("河流样条与距离场完成")

    # 2) 自然地形：丘陵 + 四周山脉 + 地标山体
    base = fbm(700.0, 6) * 55.0 + 32.0
    detail = fbm(90.0, 4) * 6.0
    ridges = fbm(420.0, 6, ridged=True)
    d_edge = np.float32(HALF) - np.maximum(np.abs(X), np.abs(Y))
    edge_mask = smoothstep(300.0, 30.0, d_edge)
    h = base + detail + edge_mask * (ridges * 170.0 + 40.0)

    cx, cy = ZONES["Temple"]["center"]
    h += 130.0 * np.exp(-radial(cx, cy) ** 2 / (2 * 230.0 ** 2)) * (0.75 + 0.5 * ridges)
    cx, cy = ZONES["Camp"]["center"]
    h += 40.0 * np.exp(-radial(cx, cy) ** 2 / (2 * 200.0 ** 2))
    cx, cy = ZONES["Tea"]["center"]
    h += 45.0 * np.exp(-radial(cx, cy) ** 2 / (2 * 190.0 ** 2))

    # 断崖峡谷：环形峭壁 + 北侧缺口入口
    gx, gy = ZONES["Gorge"]["center"]
    rg = radial(gx, gy)
    ring = smoothstep(120.0, 175.0, rg) * smoothstep(330.0, 230.0, rg)
    ex, ey = GORGE_ENTRANCE[0] - gx, GORGE_ENTRANCE[1] - gy
    el = math.hypot(ex, ey)
    cos_ang = ((X - gx) * ex / el + (Y - gy) * ey / el) / np.maximum(rg, 1.0)
    gap = smoothstep(0.90, 0.97, cos_ang)
    h += ring * (1.0 - gap) * (85.0 + ridges * 30.0)
    log("自然地形与地标山体完成")

    h = thermal_erosion(h, iterations=35)
    log("热侵蚀完成")

    # 3) 人工地形：台地、梯田、峡谷盆地
    zone_targets = {}
    for key in ("Camp", "Temple"):
        z = ZONES[key]
        cx, cy = z["center"]
        target = float(np.mean(h[radial(cx, cy) < z["r_in"]]))
        h = flatten(h, cx, cy, target, z["r_in"], z["r_out"])
        zone_targets[key] = target

    vx, vy = ZONES["Village"]["center"]
    _, _, tv = point_to_polyline((vx, vy), river_pts)
    zone_targets["Village"] = river_surface(tv) + 4.5
    h = flatten(h, vx, vy, zone_targets["Village"], ZONES["Village"]["r_in"], ZONES["Village"]["r_out"])

    zone_targets["Gorge"] = 26.0
    h = flatten(h, gx, gy, 26.0, ZONES["Gorge"]["r_in"], ZONES["Gorge"]["r_out"])

    tx, ty = ZONES["Tea"]["center"]
    tea_mask = smoothstep(240.0, 170.0, radial(tx, ty))
    step = 3.2
    q = np.floor(h / step) * step
    terraces = q + step * smoothstep(0.75, 1.0, (h - q) / step)
    h = h * (1.0 - tea_mask) + terraces * tea_mask
    log("台地 / 梯田 / 峡谷盆地完成")

    # 4) 河谷与河道
    valley = ws + 1.2 + np.maximum(0.0, d_river - 16.0) ** 1.25 * 0.12
    carved = np.where(d_river < 400.0, np.minimum(h, valley), h)
    protect = np.zeros_like(h)
    for key in ("Camp", "Temple"):
        cx, cy = ZONES[key]["center"]
        protect = np.maximum(protect, smoothstep(ZONES[key]["r_out"], ZONES[key]["r_in"], radial(cx, cy)))
    h = h * protect + carved * (1.0 - protect)
    channel = ws - RIVER_DEPTH * np.clip(1.0 - (d_river / (RIVER_HALF_WIDTH + 3.0)) ** 2, 0.0, 1.0)
    h = np.where(d_river < RIVER_HALF_WIDTH + 3.0, np.minimum(h, channel), h)

    # 5) 镜湖
    lx, ly = ZONES["Lake"]["center"]
    rl = radial(lx, ly)
    lake_surface = float(np.mean(h[rl < 85.0])) - 6.0
    h = h * (1 - smoothstep(130.0, 90.0, rl)) + (lake_surface + 0.8) * smoothstep(130.0, 90.0, rl)
    lake_bed = lake_surface - 5.0 * np.clip(1.0 - (rl / 85.0) ** 2, 0.0, 1.0)
    h = np.where(rl < 85.0, np.minimum(h, lake_bed), h)
    zone_targets["Lake"] = lake_surface
    log("河谷 / 镜湖完成")

    # 6) 道路：沿线向模糊地形靠拢，形成缓坡路基（桥位与水域不处理）
    road_lines = {k: resample(chaikin(v["pts"], 2), 15.0) for k, v in ROADS.items()}
    d_road = np.full(X.shape, np.inf, np.float32)
    for pts in road_lines.values():
        d, _ = polyline_field(pts)
        d_road = np.minimum(d_road, d)
    road_mask = smoothstep(ROAD_HALF_WIDTH + 3.0, ROAD_HALF_WIDTH, d_road)
    road_mask *= smoothstep(RIVER_HALF_WIDTH + 2.0, RIVER_HALF_WIDTH + 6.0, d_river) * smoothstep(80.0, 95.0, rl)
    for _ in range(2):
        h = h * (1.0 - road_mask * 0.9) + box_blur(h, 8) * road_mask * 0.9
    h = np.clip(h, H_MIN, H_MAX).astype(np.float32)
    log("道路路基完成")

    # 7) 地表材质权重
    gyy, gxx = np.gradient(h)
    slope_deg = np.degrees(np.arctan(np.hypot(gxx, gyy)))
    rock = np.maximum(smoothstep(27.0, 38.0, slope_deg), smoothstep(185.0, 225.0, h) * 0.6)
    pebble = np.maximum(smoothstep(24.0, 14.0, d_river) * smoothstep(ws + 3.5, ws + 1.0, h),
                        smoothstep(100.0, 86.0, rl))
    path = smoothstep(ROAD_HALF_WIDTH + 1.5, ROAD_HALF_WIDTH - 0.5, d_road) * smoothstep(80.0, 92.0, rl)
    for key, plaza_r, strength in (("Camp", 55.0, 0.7), ("Village", 70.0, 0.6), ("Temple", 35.0, 0.6)):
        cx, cy = ZONES[key]["center"]
        path = np.maximum(path, smoothstep(plaza_r, plaza_r * 0.6, radial(cx, cy)) * strength)

    bx, by = ZONES["Bamboo"]["center"]
    bamboo = smoothstep(260.0, 120.0, radial(bx, by)) * smoothstep(0.02, 0.22, fbm(110.0, 3) + 0.1)
    forest_noise = smoothstep(-0.02, 0.18, fbm(260.0, 4))
    forest = np.clip(np.maximum(forest_noise * smoothstep(ws + 3.0, ws + 8.0, h), bamboo), 0.0, 1.0)

    w_path = path
    w_peb = pebble * (1.0 - w_path)
    w_rock = np.clip(rock * (1.0 - w_path - w_peb), 0.0, 1.0)
    w_for = np.clip(forest * (1.0 - w_path - w_peb - w_rock), 0.0, 1.0)
    layers = {"Path": w_path, "RiverPebble": w_peb, "Rock": w_rock, "ForestFloor": w_for}
    layers_u8 = {k: np.round(np.clip(v, 0, 1) * 255.0).astype(np.int32) for k, v in layers.items()}
    over = sum(layers_u8.values())
    if over.max() > 255:
        scale = np.where(over > 255, 255.0 / np.maximum(over, 1), 1.0)
        layers_u8 = {k: np.floor(v * scale).astype(np.int32) for k, v in layers_u8.items()}
    layers_u8["Grass"] = 255 - sum(layers_u8.values())
    log("材质权重完成")

    # 8) PCG 密度图（扣除道路、水域、村落核心、Boss 战场）
    exclusion = np.zeros_like(h)
    exclusion = np.maximum(exclusion, smoothstep(9.0, 6.0, d_road))
    exclusion = np.maximum(exclusion, smoothstep(RIVER_HALF_WIDTH + 8.0, RIVER_HALF_WIDTH + 3.0, d_river))
    exclusion = np.maximum(exclusion, smoothstep(100.0, 88.0, rl))
    for key, r in (("Camp", 130.0), ("Village", 150.0), ("Temple", 70.0), ("Gorge", 140.0)):
        cx, cy = ZONES[key]["center"]
        exclusion = np.maximum(exclusion, smoothstep(r + 15.0, r, radial(cx, cy)))
    keep = 1.0 - exclusion
    lush = 1.0 - rock
    density = {
        "Bamboo": bamboo * lush * keep,
        "Pine": smoothstep(80.0, 130.0, h) * (1.0 - rock * 0.7) * smoothstep(-0.05, 0.2, fbm(180.0, 3)) * keep,
        "Broadleaf": forest_noise * smoothstep(ws + 6.0, ws + 12.0, h) * smoothstep(140.0, 90.0, h)
                     * lush * (1.0 - bamboo) * keep,
        "Grass": (layers_u8["Grass"] / 255.0) * keep,
        "Reeds": smoothstep(RIVER_HALF_WIDTH + 14.0, RIVER_HALF_WIDTH + 4.0, d_river)
                 * smoothstep(RIVER_HALF_WIDTH + 2.0, RIVER_HALF_WIDTH + 4.0, d_river)
                 + smoothstep(110.0, 95.0, rl) * smoothstep(86.0, 92.0, rl),
        "Rocks": np.clip(rock * 0.8 + smoothstep(170.0, 135.0, rg) * smoothstep(120.0, 150.0, rg) * 0.7, 0, 1)
                 * (1.0 - smoothstep(9.0, 6.0, d_road)),
    }
    log("PCG 密度图完成")

    return dict(h=h, ws=ws, d_river=d_river, rl=rl, river_pts=river_pts, road_lines=road_lines,
                river_surface=river_surface, lake_surface=lake_surface, zone_targets=zone_targets,
                layers_u8=layers_u8, density=density, slope_deg=slope_deg, log=log)


# ---------------------------------------------------------------- 导出
def place_safe(p, river_pts, lake_center, lake_r, min_river=30.0, min_lake=20.0):
    p = np.asarray(p, np.float64)
    d, q, _ = point_to_polyline(p, river_pts)
    if d < min_river:
        dirv = (p - q) / max(d, 1e-3)
        p = q + dirv * min_river
    lc = np.asarray(lake_center, np.float64)
    dl = np.linalg.norm(p - lc)
    if dl < lake_r + min_lake:
        p = lc + (p - lc) / max(dl, 1e-3) * (lake_r + min_lake)
    return p


def export(res):
    os.makedirs(OUT_DIR, exist_ok=True)
    h, log = res["h"], res["log"]

    # 高度图
    hv = np.clip(np.round(32768.0 + h * 128.0 * (100.0 / Z_SCALE)), 0, 65535).astype(np.uint16)
    Image.fromarray(hv).save(os.path.join(OUT_DIR, "Heightmap_2017.png"))
    hv.astype("<u2").tofile(os.path.join(OUT_DIR, "Heightmap_2017.r16"))

    for name, arr in res["layers_u8"].items():
        Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8)).save(os.path.join(OUT_DIR, f"Weight_{name}.png"))
    for name, arr in res["density"].items():
        small = np.clip(arr[::2, ::2], 0.0, 1.0)
        Image.fromarray(np.round(small * 255.0).astype(np.uint8)).save(os.path.join(OUT_DIR, f"Density_{name}.png"))
    log("PNG / R16 写出完成")

    river_pts, river_surface = res["river_pts"], res["river_surface"]
    lake_c = ZONES["Lake"]["center"]

    # 桥梁：道路与河流交汇处
    bridges = []
    for rid, pts in res["road_lines"].items():
        best = None
        for k in range(len(pts)):
            d, _, t = point_to_polyline(pts[k], river_pts)
            if best is None or d < best[0]:
                best = (d, k, t)
        if best and best[0] < RIVER_HALF_WIDTH + 4.0:
            k = best[1]
            a, b = pts[max(k - 1, 0)], pts[min(k + 1, len(pts) - 1)]
            yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
            x, y = pts[k]
            bridges.append(dict(road=rid, location_cm=to_cm(x, y, river_surface(best[2]) + 2.5),
                                yaw_deg=round(yaw, 1), span_cm=round((RIVER_HALF_WIDTH * 2 + 14.0) * 100.0)))

    zones_out = []
    for key, z in ZONES.items():
        cx, cy = z["center"]
        zones_out.append(dict(id=key, name=z["name"], desc=z["desc"],
                              center_cm=to_cm(cx, cy, sample(h, cx, cy)),
                              radius_cm=round(max(z["r_in"], z["r_out"]) * 100.0),
                              flat_height_cm=(round(res["zone_targets"][key] * 100.0, 1)
                                              if key in res["zone_targets"] else None)))

    def spawn(x, y, lift_m=0.0, safe=True):
        if safe:
            x, y = place_safe((x, y), river_pts, lake_c, ZONES["Lake"]["r_in"])
        return to_cm(float(x), float(y), sample(h, float(x), float(y)) + lift_m)

    camp = ZONES["Camp"]["center"]
    spawns = {
        "PlayerStart": [spawn(camp[0], camp[1] - 20, 1.0)],
        "RefiningWorkbench": [spawn(camp[0] + 30, camp[1] + 25)],
        "VillageElder": [spawn(camp[0] - 30, camp[1] + 25)],
        "TrainingDummy": [spawn(camp[0] + 45, camp[1] - 35)],
        "WildMoonlightGu": [spawn(-230, 80, 0.6), spawn(-215, 470, 0.6)],
        "WildJadeSkinGu": [spawn(-560, 570, 0.6), spawn(-470, 430, 0.6)],
        "Herb": [spawn(470, 330), spawn(530, 420), spawn(560, 350), spawn(440, 410),
                 spawn(330, 140), spawn(-380, -120)],
        "WildBeast": [spawn(-100, -240), spawn(420, -180), spawn(-330, 120), spawn(380, 250), spawn(560, -420)],
        "MountainBoss": [spawn(600, -620)],
    }

    river_spline = [to_cm(float(x), float(y), river_surface(i / (len(river_pts) - 1)))
                    for i, (x, y) in enumerate(river_pts)]
    roads_out = [dict(id=rid, name=ROADS[rid]["name"], width_cm=ROAD_HALF_WIDTH * 200.0,
                      points_cm=[to_cm(float(x), float(y), sample(h, float(x), float(y))) for x, y in pts])
                 for rid, pts in res["road_lines"].items()]

    h_stats = dict(min_m=round(float(h.min()), 2), max_m=round(float(h.max()), 2),
                   mean_m=round(float(h.mean()), 2),
                   steep_over_38deg_pct=round(float((res["slope_deg"] > 38).mean() * 100), 2))
    layer_pct = {k: round(float(v.mean() / 255.0 * 100.0), 2) for k, v in res["layers_u8"].items()}

    manifest = dict(
        map_name="Lvl_QingyaValley", display_name="青崖谷",
        generator=os.path.basename(__file__), seed=SEED,
        landscape=dict(resolution=SIZE, location_cm=list(LANDSCAPE_LOCATION_CM), scale=[100.0, 100.0, Z_SCALE],
                       quads_per_section=63, sections_per_component=2, components=[16, 16],
                       heightmap_png="Heightmap_2017.png", heightmap_r16="Heightmap_2017.r16",
                       height_formula="Z_cm = LocationZ + (value - 32768) * ZScale / 128",
                       world_size_km=round((SIZE - 1) / 1000.0, 3)),
        paint_layers=[dict(name=k, file=f"Weight_{k}.png") for k in ("Grass", "ForestFloor", "Rock", "RiverPebble", "Path")],
        pcg_density_maps=[dict(name=k, file=f"Density_{k}.png", resolution=1009,
                               covers_bounds_cm=[[-100800, -100800], [100800, 100800]]) for k in res["density"]],
        zones=zones_out,
        river=dict(spline_points_cm=river_spline, width_cm=RIVER_HALF_WIDTH * 200.0, depth_cm=RIVER_DEPTH * 100.0,
                   flow="west -> east", note="Z 为水面高度；地形已预先挖好河道"),
        lake=dict(center_cm=to_cm(lake_c[0], lake_c[1], res["lake_surface"]), radius_cm=ZONES["Lake"]["r_in"] * 100.0,
                  surface_z_cm=round(res["lake_surface"] * 100.0, 1), depth_cm=500.0),
        roads=roads_out, bridges=bridges, gameplay_spawns=spawns,
        stats=dict(height=h_stats, layer_coverage_pct=layer_pct),
    )
    with open(os.path.join(OUT_DIR, "zones.json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, ensure_ascii=False, indent=2)
    log("zones.json 写出完成")
    return manifest, bridges, spawns


def render_preview(res, bridges, spawns):
    h = res["h"][::2, ::2]
    gyy, gxx = np.gradient(h, 2.0)
    slope = np.arctan(np.hypot(gxx, gyy))
    aspect = np.arctan2(-gxx, gyy)
    az, alt = math.radians(315.0), math.radians(45.0)
    shade = np.clip(math.sin(alt) * np.cos(slope) + math.cos(alt) * np.sin(slope) * np.cos(az - aspect), 0, 1)

    colors = {"Grass": (96, 128, 64), "ForestFloor": (44, 82, 46), "Rock": (128, 122, 112),
              "RiverPebble": (176, 166, 136), "Path": (156, 126, 88)}
    rgb = np.zeros(h.shape + (3,), np.float32)
    for k, c in colors.items():
        rgb += (res["layers_u8"][k][::2, ::2, None] / 255.0) * np.asarray(c, np.float32)
    water = (res["h"] < res["ws"] - 0.2)[::2, ::2] | ((res["rl"] < 85.0) & (res["h"] < res["lake_surface"]))[::2, ::2]
    rgb[water] = (58, 104, 146)
    rgb *= (0.45 + 0.75 * shade)[..., None]
    img = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8))
    draw = ImageDraw.Draw(img)

    font = None
    for fp in ("C:/Windows/Fonts/msyh.ttc", "C:/Windows/Fonts/simhei.ttf", "C:/Windows/Fonts/simsun.ttc"):
        if os.path.exists(fp):
            font = ImageFont.truetype(fp, 20)
            break
    font = font or ImageFont.load_default()
    px = lambda xm, ym: ((xm + HALF) / 2.0, (ym + HALF) / 2.0)

    for key, z in ZONES.items():
        cx, cy = px(*z["center"])
        r = max(z["r_in"], z["r_out"]) / 2.0
        draw.ellipse([cx - r, cy - r, cx + r, cy + r], outline=(255, 236, 170), width=2)
        draw.text((cx - 30, cy - 12), z["name"], fill=(255, 255, 255), font=font, stroke_width=2, stroke_fill=(0, 0, 0))
    for b in bridges:
        bx, by = px(b["location_cm"][0] / 100.0, b["location_cm"][1] / 100.0)
        draw.rectangle([bx - 5, by - 5, bx + 5, by + 5], fill=(200, 60, 40))
    marks = {"PlayerStart": (255, 255, 0), "WildMoonlightGu": (190, 240, 255), "WildJadeSkinGu": (60, 220, 140),
             "Herb": (120, 255, 80), "WildBeast": (240, 120, 60), "MountainBoss": (255, 0, 0)}
    for k, c in marks.items():
        for p in spawns[k]:
            sx, sy = px(p[0] / 100.0, p[1] / 100.0)
            rr = 7 if k == "MountainBoss" else 4
            draw.ellipse([sx - rr, sy - rr, sx + rr, sy + rr], fill=c, outline=(0, 0, 0))
    draw.text((12, 10), "青崖谷 · 2.0 km x 2.0 km（图上方 = 世界 -Y，右方 = 世界 +X）", fill=(255, 255, 255),
              font=font, stroke_width=2, stroke_fill=(0, 0, 0))
    img.save(os.path.join(OUT_DIR, "Preview.png"))
    res["log"]("Preview.png 写出完成")


if __name__ == "__main__":
    result = build()
    manifest, bridges_out, spawns_out = export(result)
    render_preview(result, bridges_out, spawns_out)
    print(json.dumps(manifest["stats"], ensure_ascii=False, indent=2))
    print(f"桥梁 {len(bridges_out)} 座；输出目录：{OUT_DIR}")
